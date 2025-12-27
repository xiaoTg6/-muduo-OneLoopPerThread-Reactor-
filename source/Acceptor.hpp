#pragma once

#include "Socket.hpp"
#include "EventLoop.hpp"

class Acceptor
{
private:
    Socket _socket;   // 用于创建监听套接字
    EventLoop *_loop; // 用于对套接监听字进行事件监控
    Channel _channel; // 用于对套接监听字进行事件管理
    using AcceptCallback = std::function<void(int)>;
    AcceptCallback _accept_callback;

private:
    /*监听套接字的读事件回调处理函数---获取新连接，调⽤_accept_callback函数进⾏新连接处理*/
    void HandleRead()
    {
        int newfd = _socket.Accept();
        if (newfd < 0)
        {
            return;
        }
        if (_accept_callback)
            _accept_callback(newfd); // 这个函数再tcpserver中设置，含义就是当新连接建立成功，将fd交给tcpserver处理，而不是自己处理
    }
    /*不能将启动读事件监控，放到构造函数中，必须在设置回调函数后，再去启动*/
    /*否则有可能造成启动监控后，⽴即有事件，处理的时候，回调函数还没设置：新连接得不到处理，且资源泄漏*/
public:
    Acceptor(EventLoop *loop, int port)
        : _loop(loop),
          _socket(),
          _channel(_loop, _socket.Fd())
    {
        bool ret = _socket.CreateServer(port);
        assert(ret == true);
        // 这个事件由baseloop的poller捕获
        _channel.SetFd(_socket.Fd());
        _channel.SetReadCallback(std::bind(&Acceptor::HandleRead, this));
    }
    void SetAcceptCallback(const AcceptCallback &cb)
    {
        _accept_callback = cb;
    }
    void Listen()
    {
        _channel.EnableRead(); // 将服务器的listenfd变成可读
    }
};