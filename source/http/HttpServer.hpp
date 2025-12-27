#pragma once
#include "../TcpServer.hpp"
#include "HttpContext.hpp"
#include "HttpResponse.hpp"

#define DEFAULT_TIMEOUT 10
class HttpServer
{
private:
    using Handler = std::function<void(const HttpRequest &, HttpResponse *)>;
    using Handlers = std::vector<std::pair<std::regex, Handler>>;
    Handlers _get_route;
    Handlers _post_route;
    Handlers _put_route;
    Handlers _delete_route;
    std::string _basedir; // 静态资源根目录
    TcpServer _server;

private:
    void ErrorHandler(const HttpRequest &req, HttpResponse *resp)
    {
        // 1.组织一个错误展示页面
        std::string body;
        body += "<html>";
        body += "<head>";
        body += "<meta http-equiv='Content-Type' content='text/html;charset=utf-8'>";
        body += "</head>";
        body += "<body>";
        body += "<h1>";
        body += std::to_string(resp->_status);
        body += " ";
        body += Util::StatuDesc(resp->_status);
        body += "</h1>";
        body += "</body>";
        body += "</html>";
        // 2. 将⻚⾯数据，当作响应正⽂，放⼊rsp中
        resp->SetContent(body);
    }
    // 将HttpResponse中的要素按照http协议格式进⾏组织，发送
    void WriteResponse(const PtrConnection &conn, const HttpRequest &req, HttpResponse &resp)
    {
        // 1.先完善头部
        if (req.Close() == true)
            resp.SetHeader("Connection", "close");
        else
            resp.SetHeader("Connection", "keep-alive");
        if (resp._body.empty() == false && resp.HasHeader("Content-Length") == false)
        {
            resp.SetHeader("Content-Length", std::to_string(resp._body.size()));
        }
        if (resp._body.empty() == false && resp.HasHeader("Content-Type") == false)
        {
            resp.SetHeader("Content-Type", "application/octet-stream");
        }
        if (resp._redirect_flag == true)
        {
            resp.SetHeader("Location", resp._redirect_url);
        }
        // 2.将resp中的要素按照http协议格式进行组织
        std::stringstream rsp_str;
        rsp_str << req._version << " " << std::to_string(resp._status) << " " << Util::StatuDesc(resp._status) << "\r\n";
        for (auto &head : resp._headers)
        {
            rsp_str << head.first << ": " << head.second << "\r\n";
        }
        rsp_str << "\r\n";
        // 根据HTTP/1.1规范 (RFC 2616)，对 HEAD 请求的响应绝不能包含消息体（Message Body）
        if (req._method != "HEAD")
            rsp_str << resp._body;
        // 3.发生数据
        conn->Send(rsp_str.str().c_str(), rsp_str.str().size());
    }
    bool IsFileHandler(const HttpRequest &req)
    {
        // 1.必须设置了静态资源根目录
        if (_basedir.empty())
        {
            return false;
        }
        // 2.请求方法，必须是GET|HEAD请求方法
        if (req._method != "GET" && req._method != "HEAD")
        {
            return false;
        }
        // 3.请求的资源路径必须是一个合法路径
        if (Util::ValidPath(req._path) == false)
        {
            return false;
        }
        // 4.请求的文件必须存在，且是一个普通文件
        //  有⼀种请求⽐较特殊 -- ⽬录：/, /image/， 这种情况给后边默认追加⼀个index.html
        // index.html /image/a.png
        // 不要忘了前缀的相对根⽬录,也就是将请求路径转换为实际存在的路径/image/a.png->./wwwroot/image/a.png
        std::string req_path = _basedir + req._path; // 为了避免修改请求的资源路径，创建一个临时变量
        if (req_path.back() == '/')
        {
            req_path += "index.html";
        }
        if (Util::IsRegular(req_path) == false)
        {
            return false;
        }
        return true;
    }
    // 静态资源的请求处理----将静态资源文件的数据读取出来，放到resp的_body中，并设置mime
    void FileHandler(const HttpRequest &req, HttpResponse *resp)
    {
        std::string req_path = _basedir + req._path;
        if (req_path.back() == '/')
        {
            req_path += "index.html";
        }
        bool ret = Util::ReadFile(req_path, &resp->_body);
        if (ret == false)
            return;
        std::string mime = Util::ExtMime(req._path);
        resp->SetHeader("Content-Type", mime);
    }
    // 功能性请求的分类处理
    void Dispatch(HttpRequest &req, HttpResponse *resp, Handlers &handlers)
    {
        // 在对应请求⽅法的路由表中，查找是否含有对应资源请求的处理函数，有则调⽤，没有则发回404
        // 思想：路由表存储的时键值对 -- 正则表达式 & 处理函数
        // 使⽤正则表达式，对请求的资源路径进⾏正则匹配，匹配成功就使⽤对应函数进⾏处理
        // /numbers/(\d+)     /numbers/12345
        DBG_LOG("开始路由匹配，请求路径: [%s], 方法: [%s], 路由表大小: %lu",
                req._path.c_str(), req._method.c_str(), handlers.size());

        for (auto &handler : handlers)
        {
            const std::regex &re = handler.first;
            const Handler &functor = handler.second;
            bool ret = std::regex_match(req._path, req._matches, re);

            if (ret == false)
                continue;
            DBG_LOG("找到匹配的路由，执行处理函数");
            return functor(req, resp); // 传入请求信息和空的resp，执行处理函数
        }
        resp->_status = 404;
    }
    void Route(HttpRequest &req, HttpResponse *resp)
    {
        // 1.对请求进行分析，是一个静态请求还是一个功能性请求
        // 静态资源请求，则进行静态资源处理
        // 功能性请求，则需要通过几个请求路由器来确定是否有处理函数
        // 如果都不是返回405
        if (IsFileHandler(req) == true)
        {
            return FileHandler(req, resp);
        }
        else if (req._method == "GET" || req._method == "HEAD")
        {
            return Dispatch(req, resp, _get_route);
        }
        else if (req._method == "POST")
        {
            return Dispatch(req, resp, _post_route);
        }
        else if (req._method == "PUT")
        {
            return Dispatch(req, resp, _put_route);
        }
        else if (req._method == "DELETE")
        {
            return Dispatch(req, resp, _delete_route);
        }
        resp->_status = 405;
    }
    // 设置上下文
    void OnConnected(const PtrConnection &conn)
    {
        conn->SetContext(HttpContext());
        DBG_LOG("NEW CONNECTION %p", conn.get());
    }
    // 缓冲区数据解析+处理
    void OnMessage(const PtrConnection &conn, Buffer *buf)
    {
        DBG_LOG("收到数据，大小: %lu", buf->ReadAbleSize());

        while (buf->ReadAbleSize() > 0)
        {
            // 1.获取上下文
            HttpContext *context = conn->GetContext()->get<HttpContext>(); // get返回的是HttpContext*
            // 2. 通过上下⽂对缓冲区数据进⾏解析，得到HttpRequest对象
            //(1)如果缓冲区数解析错误，直接回复出错响应
            //(2)如果解析正常，且请求已经获取完毕，才开始去处理
            context->RecvHttpRequest(buf);
            HttpRequest &req = context->Request(); // to ask?
            DBG_LOG("method:[%s],path:[%s],version:[%s],body:[%s]", req._method.c_str(), req._path.c_str(), req._version.c_str(), req._body.c_str());
            HttpResponse resp(context->RespStatus());
            if (context->RespStatus() >= 400)
            {
                // 进行错误响应，关闭连接
                ErrorHandler(req, &resp);       // 填充一个错误显示页面信息到resp中
                WriteResponse(conn, req, resp); // 组织响应发送给客户端
                context->Reset();
                buf->MoveReadOffset(buf->ReadAbleSize()); // 出错清空缓冲区
                conn->Shutdown();
                return;
            }
            if (context->RecvStatus() != RECV_HTTP_OVER)
            {
                // 当前请求还没接收完毕，则退出，等新数据到来再重新继续处理
                return;
            }
            // 3.请求路由+业务处理
            Route(req, &resp);
            // 4.对比HttpResponse进行组织发送
            WriteResponse(conn, req, resp);
            // 5.重置上下文
            context->Reset();
            // 6.根据长短连接判断是否关闭连接或继续处理
            if (resp.Close() == true)
            {
                conn->Shutdown(); // 短连接直接关闭
            }
        }
    }

public:
    HttpServer(int port, int timeout = DEFAULT_TIMEOUT)
        : _server(port)
    {
        _server.EnableInactiveRelease(timeout);
        _server.SetConnectedCallback(std::bind(&HttpServer::OnConnected, this, std::placeholders::_1));
        _server.SetMessageCallback(std::bind(&HttpServer::OnMessage, this, std::placeholders::_1, std::placeholders::_2));
    }
    void SetBaseDir(const std::string &path)
    {
        assert(Util::IsDirectory(path) == true);
        _basedir = path;
    }
    // 设置/添加请求(请求的正则表达)与处理函数的映射关系
    void Get(const std::string &pattern, const Handler &handler)
    {
        _get_route.push_back(std::make_pair(std::regex(pattern), handler));
    }
    void Post(const std::string &pattern, const Handler &handler)
    {
        _post_route.push_back(std::make_pair(std::regex(pattern), handler));
    }
    void Put(const std::string &pattern, const Handler &handler)
    {
        _put_route.push_back(std::make_pair(std::regex(pattern), handler));
    }
    void Delete(const std::string &pattern, const Handler &handler)
    {
        _delete_route.push_back(std::make_pair(std::regex(pattern), handler));
    }
    void SetThreadCount(size_t count)
    {
        _server.SetThreadCount(count);
    }
    void Listen()
    {
        _server.Start();
    }
};