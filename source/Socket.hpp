#pragma once

#include <iostream>
#include <string>
#include <cstring>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <fcntl.h>
#include <signal.h>
#include <cerrno>

#include "log.hpp"

#define MAX_LISTEN 1024
class NetWork
{
public:
    NetWork()
    {
        DBG_LOG("SIGPIPE INIT");
        signal(SIGPIPE, SIG_IGN);
    }
};
/*避免服务器因为给断开连接的客⼾端进⾏send触发异常导致程序崩溃，因此忽略SIGPIPE信号*/
/*定义静态全局是为了保证构造函数中的信号忽略处理能够在程序启动阶段就被直接执⾏*/
static NetWork nw;

class Socket
{
private:
    int _sockfd; // 代表一个具体的网络连接，通常就是channel中的fd

public:
    Socket() : _sockfd(-1) {}
    Socket(int fd) : _sockfd(fd) {}
    ~Socket() { Close(); }
    // 新增：禁用拷贝构造和赋值（Socket 不应该被拷贝）
    Socket(const Socket &) = delete;
    Socket &operator=(const Socket &) = delete;
    int Fd() { return _sockfd; }
    // 创建套接字
    bool Create()
    {
        Close(); // 在创建前，先确保旧的描述符被关闭
        // int socket(int domain, int type, int protocol)
        _sockfd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (_sockfd < 0)
        {
            ERR_LOG("CREATE SOCKET FAILED!");
            return false;
        }
        return true;
    }
    // 绑定地址信息
    bool Bind(const std::string &ip, const uint16_t port)
    {
        struct sockaddr_in addr;
        addr.sin_family = AF_INET;
        addr.sin_port = htons(port);
        addr.sin_addr.s_addr = inet_addr(ip.c_str());
        socklen_t len = sizeof(struct sockaddr_in);
        if (bind(_sockfd, (struct sockaddr *)&addr, len) < 0)
        {
            ERR_LOG("BIND ADDRES FAILED!");
            return false;
        }
        return true;
    }
    // 开始监听
    bool Listen(int backlog = MAX_LISTEN)
    {
        if (listen(_sockfd, backlog) < 0)
        {
            ERR_LOG("SOCKET LISTEN FAILED!");
            return false;
        }
        return true;
    }
    // 向服务器发起连接
    bool Connect(const std::string &ip, const uint16_t port)
    {
        struct sockaddr_in addr;
        addr.sin_addr.s_addr = inet_addr(ip.c_str());
        addr.sin_port = htons(port);
        addr.sin_family = AF_INET;
        socklen_t len = sizeof(struct sockaddr_in);
        if (connect(_sockfd, (struct sockaddr *)&addr, len) < 0)
        {
            ERR_LOG("CONNECT SEVER FAILED!");
            return false;
        }
        return true;
    }
    // 获取新连接
    int Accept() // to ask?
    {
        int newfd = accept(_sockfd, NULL, NULL);
        if (newfd < 0)
        {
            ERR_LOG("SOCKET ACCEPT FAILED!");
            return -1;
        }
        return newfd;
    }
    // 接收数据
    ssize_t Recv(void *buf, size_t len, int flag = 0)
    {
        int ret = recv(_sockfd, buf, len, flag);
        if (ret < 0)
        {
            if (errno == EAGAIN || errno == EINTR)
                return 0;
            ERR_LOG("SOCKET RECV FAILED");
            return -1;
        }
        return ret;
    }
    ssize_t NoBlockRecv(void *buf, size_t len)
    {
        return Recv(buf, len, MSG_DONTWAIT); // MSG_DONTWAIT 表⽰当前接收为⾮阻塞
    }
    // 发送数据
    ssize_t Send(const void *buf, size_t len, int flag = 0)
    {
        int ret = send(_sockfd, buf, len, flag);
        if (ret < 0)
        {
            // EAGAIN 当前socket的接收缓冲区中没有数据了，在⾮阻塞的情况下才会有这个错误
            // EINTR表⽰当前socket的阻塞等待，被信号打断了
            if (errno == EAGAIN || errno == EINTR)
                return 0;
            ERR_LOG("SOCKET SEND FAILED");
            return -1;
        }
        return ret;
    }
    ssize_t NoBlockSend(const void *buf, size_t len)
    {
        return Send(buf, len, MSG_DONTWAIT);
    }
    // 关闭套接字
    void Close()
    {
        if (_sockfd != -1)
        {
            close(_sockfd);
            _sockfd = -1;
        }
    }
    // 创建服务器连接
    bool CreateServer(uint16_t port, const std::string &ip = "0.0.0.0", bool block_flag = false)
    {
        // 1. 创建套接字，2. 启动地址重⽤，3. 绑定地址，4. 开始监听，5. 设置⾮阻塞
        if (Create() == false)
            return false;
        ReuseAddress(); // 放在bind之前
        if (Bind(ip, port) == false)
            return false;
        if (Listen() == false)
            return false;
        if (block_flag) // to ask? 放在accept等需等待io的调用之前
            NonBlock();
        return true;
    }
    // 创建客户端连接
    bool CreateClient(uint16_t port, const std::string &ip)
    {
        // 1. 创建套接字，2.指向连接服务器
        if (Create() == false)
            return false;
        if (Connect(ip, port) == false)
            return false;
        return true;
    }
    // 设置套接字选项---开启地址端⼝重⽤
    void ReuseAddress() // to ask?
    {
        // int setsockopt(int fd, int leve, int optname, void *val, int vallen)
        int val = 1;
        setsockopt(_sockfd, SOL_SOCKET, SO_REUSEADDR, (void *)&val, sizeof(int));
        val = 1;
        setsockopt(_sockfd, SOL_SOCKET, SO_REUSEPORT, (void *)&val, sizeof(int));
    }
    // 设置套接字阻塞属性-- 设置为⾮阻塞
    void NonBlock()
    {
        // int fcntl(int fd, int cmd, ... /* arg */ );//to ask?
        int flag = fcntl(_sockfd, F_GETFL, 0);
        fcntl(_sockfd, F_SETFL, flag | O_NONBLOCK);
    }
};