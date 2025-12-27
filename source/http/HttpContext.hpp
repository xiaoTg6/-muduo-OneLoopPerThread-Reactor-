#pragma once

#include "HttpRequest.hpp"
#include "Util.hpp"
#include "../Buffer.hpp"

typedef enum
{
    RECV_HTTP_ERROR,
    RECV_HTTP_LINE,
    RECV_HTTP_HEAD,
    RECV_HTTP_BODY,
    RECV_HTTP_OVER
} HttpRecvStatu;

#define MAX_LINE 1024
#define MAX_BODY_SIZE (1024 * 1024 * 1024)
class HttpContext
{
private:
    int _resp_status;           // 响应状态码
    HttpRecvStatu _recv_status; // 当前接收及解析的阶段状态
    HttpRequest _request;       // 已经解析到的请求信息
private:
    std::string trim(const std::string &str)
    {
        size_t first = str.find_first_not_of(' ');
        if (first == std::string::npos)
            return "";
        size_t last = str.find_last_not_of(' ');
        return str.substr(first, (last - first + 1));
    }
    bool ParseHttpLine(const std::string &line)
    {
        std::smatch matches;
        std::regex e("(GET|HEAD|POST|PUT|DELETE) ([^?]*)(?:\\?(.*))?(HTTP/1\\.[01])(?:\n|\r\n)", std::regex::icase);

        DBG_LOG("解析HTTP请求行: [%s]", line.c_str()); // 打印调试信息

        bool ret = std::regex_match(line, matches, e);
        if (ret == false)
        {
            _recv_status = RECV_HTTP_ERROR;
            _resp_status = 400; // BAD REQUEST
            return false;
        }
        // 0:GET /bitejiuyeke/login?user=xiaoming&pass=123123 HTTP/1.1
        // 1:GET
        // 2:/bitejiuyeke/login
        // 3:user=xiaoming&pass=123123
        // 4:HTTP/1.1
        // 请求⽅法的获取
        _request._method = matches[1];
        std::transform(_request._method.begin(), _request._method.end(), _request._method.begin(), ::toupper);
        // 资源路径的获取，需要进⾏URL解码操作，但是不需要+转空格
        std::string raw_path = matches[2];
        // DBG_LOG("%s检验空格", raw_path.c_str());
        _request._path = trim(raw_path);
        // DBG_LOG("%s检验空格", _request._path.c_str());
        _request._path = Util::UrlDecode(_request._path, false);
        // DBG_LOG("%s检验空格", _request._path.c_str());
        //  协议版本获取
        _request._version = matches[4];
        // 查询字符串的获取与处理
        std::vector<std::string> query_string_arry;
        std::string query_string = matches[3];
        // std::cout << _request._method << std::endl;
        // std::cout << _request._path << std::endl;
        // std::cout << matches[3] << std::endl;
        // std::cout << _request._version << std::endl;
        // 查询字符串的格式 key=val&key=val....., 先以 & 符号进⾏分割，得到各个字串
        if (!query_string.empty())
        {
            Util::Split(query_string, "&", &query_string_arry);
            for (auto &e : query_string_arry)
            {
                size_t pos = e.find("=");
                if (pos == std::string::npos)
                {
                    _recv_status = RECV_HTTP_ERROR;
                    _resp_status = 400;
                    return false;
                }

                std::string key = Util::UrlDecode(e.substr(0, pos), true);
                std::string val = Util::UrlDecode(e.substr(pos + 1), true);
                _request.SetParam(key, val);
            }
        }
        return true;
    }
    bool RecvHttpLine(Buffer *buf)
    {
        if (_recv_status != RECV_HTTP_LINE)
            return false;
        // 1. 获取⼀⾏数据，带有末尾的换⾏
        std::string line = buf->GetLineAndPop();
        // 2. 需要考虑的⼀些要素：缓冲区中的数据不⾜⼀⾏， 获取的⼀⾏数据超⼤
        if (line.size() == 0)
        {
            // 缓冲区中的数据不⾜⼀⾏，则需要判断缓冲区的可读数据⻓度，如果很⻓了都不⾜⼀⾏，这是有问题的
            if (buf->ReadAbleSize() > MAX_LINE)
            {
                _recv_status = RECV_HTTP_ERROR;
                _resp_status = 414; // URL TOO LONG
                return false;
            }
            // 缓冲区中数据不⾜⼀⾏，但是也不多，就等等新数据的到来
            return true;
        }
        if (line.size() > MAX_LINE)
        {
            _recv_status = RECV_HTTP_ERROR;
            _resp_status = 414;
            return false;
        }
        bool ret = ParseHttpLine(line);
        if (ret == false)
            return false;
        // ⾸⾏处理完毕，进⼊头部获取阶段
        _recv_status = RECV_HTTP_HEAD;
        return true;
    }
    bool RecvHttpHead(Buffer *buf)
    {
        if (_recv_status != RECV_HTTP_HEAD)
            return false;
        // ⼀⾏⼀⾏取出数据，直到遇到空⾏为⽌， 头部的格式 key: val\r\nkey:val\r\n....
        while (1)
        {
            std::string line = buf->GetLineAndPop();
            // 2. 需要考虑的⼀些要素：缓冲区中的数据不⾜⼀⾏， 获取的⼀⾏数据超⼤
            if (line.size() == 0)
            // 缓冲区中的数据不⾜⼀⾏，则需要判断缓冲区的可读数据⻓度，如果很⻓了都不⾜⼀⾏，这是有问题的
            {
                if (buf->ReadAbleSize() > MAX_LINE)
                {
                    _recv_status = RECV_HTTP_ERROR;
                    _resp_status = 414;
                    return false;
                }
                return true;
            }
            if (line.size() > MAX_LINE)
            {
                _recv_status = RECV_HTTP_ERROR;
                _resp_status = 414;
                return false;
            }
            if (line == "\n" || line == "\r\n")
                break;
            bool ret = ParseHttpHead(line);
            if (ret == false)
                return false;
        }

        _recv_status = RECV_HTTP_BODY;
        return true;
    }
    bool ParseHttpHead(std::string &line)
    {
        // key : val\r\nkey : val\r\n....
        while (!line.empty() && (line.back() == '\n' || line.back() == '\r'))
            line.pop_back();

        size_t pos = line.find(":");
        if (pos == std::string::npos)
        {
            _recv_status = RECV_HTTP_ERROR;
            _resp_status = 400;
            return false;
        }
        std::string key = trim(line.substr(0, pos));
        std::string val = trim(line.substr(pos + 1));
        DBG_LOG("key:[%s],val:[%s]", key.c_str(), val.c_str());
        _request.SetHeader(key, val);
        return true;
    }
    bool RecvHttpBody(Buffer *buf)
    {
        if (_recv_status != RECV_HTTP_BODY)
            return false;
        // 1. 获取正⽂⻓度
        size_t content_length = _request.ContentLength();
        // std::cout << "正文长度：" << content_length << std::endl;
        if (content_length == 0)
        {
            // 没有正⽂，则请求接收解析完毕
            _recv_status = RECV_HTTP_OVER;
            return true;
        }
        if (content_length > MAX_BODY_SIZE)
        {
            _recv_status = RECV_HTTP_ERROR;
            _resp_status = 413; // payload too large
            return false;
        }
        // 2. 当前已经接收了多少正⽂,其实就是往 _request._body 中放了多少数据了
        size_t real_len = content_length - _request._body.size(); // 实际还需要接收的数据量
        // 3.接收正文放到body中，但也要考虑当前请求的所有正文，看看是否是全部正文
        // 3.1缓冲区中的数据，包含了当前请求的所有正文，则取出所有所需数据
        if (buf->ReadAbleSize() >= real_len)
        {
            _request._body.append(buf->ReadPosition(), real_len);
            buf->MoveReadOffset(real_len);
            _recv_status = RECV_HTTP_OVER;
            return true;
        }
        // 3.2 缓冲区中数据，⽆法满⾜当前正⽂的需要，数据不⾜，取出数据，然后等待新数据到来
        _request._body.append(buf->ReadPosition(), buf->ReadAbleSize());
        DBG_LOG("请求正文：[%s]", _request._body.c_str());
        buf->MoveReadOffset(buf->ReadAbleSize());
        return true;
    }

public:
    HttpContext() : _resp_status(200), _recv_status(RECV_HTTP_LINE) {}
    void Reset()
    {
        _resp_status = 200;
        _recv_status = RECV_HTTP_LINE;
        _request.ReSet();
    }
    int RespStatus()
    {
        return _resp_status;
    }
    HttpRecvStatu RecvStatus()
    {
        return _recv_status;
    }
    HttpRequest &Request()
    {
        return _request;
    }
    // 接收并解析HTTP请求
    void RecvHttpRequest(Buffer *buf)
    {
        // 不同的状态，做不同的事情，但是这⾥不要break， 因为处理完请求⾏后，应该⽴即处理头部，⽽不是退出等新数据
        switch (_recv_status)
        {
        case RECV_HTTP_LINE:
            RecvHttpLine(buf);
            if (_recv_status == RECV_HTTP_ERROR)
            {
                DBG_LOG("HTTP请求行处理出错，返回");
                return;
            }
        case RECV_HTTP_HEAD:
            RecvHttpHead(buf);
            if (_recv_status == RECV_HTTP_ERROR)
            {
                DBG_LOG("HTTP请求行处理出错，返回");
                return;
            }
        case RECV_HTTP_BODY:
            RecvHttpBody(buf);
            if (_recv_status == RECV_HTTP_ERROR)
            {
                DBG_LOG("HTTP请求行处理出错，返回");
                return;
            }
        default:
            break;
        }
        return;
    }
};