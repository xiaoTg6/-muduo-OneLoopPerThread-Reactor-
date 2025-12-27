#pragma once

#include <iostream>
#include <sys/socket.h>
#include <sys/epoll.h>
#include <cstdint>
#include <functional>

/*Channel模块是对⼀个描述符需要进⾏的IO事件管理的模块，实现对描述符可读，可写，错误... 事件的管理操作，以及Poller模块对描述符进⾏IO事件监控就绪后，根据不同的事件，回调不同的处理函数功能*/

class Poller;
class EventLoop;

class Channel
{
private:
    int _fd;
    uint32_t _events;  // 当前需要监控的事件  to ask?
    uint32_t _revents; // 当前连接触发的事件
    EventLoop *_loop;
    using EventCallback = std::function<void()>;
    EventCallback _read_callback;  // 可读事件触发的回调函数
    EventCallback _write_callback; // 可写事件触发的回调函数
    EventCallback _error_callback; // 错误事件触发的回调函数
    EventCallback _close_callback; // 连接断开事件被触发的回调函数
    EventCallback _event_callback; // 任意事件被触发的回调函数

public:
    Channel(EventLoop *loop, int fd) : _loop(loop), _fd(fd), _events(0), _revents(0) {}
    int Fd() { return _fd; }
    void SetFd(int fd) { _fd = fd; }
    uint32_t Events() { return _events; }                   // 获取想要监控的事件
    void SetREvents(uint32_t events) { _revents = events; } // 设置实际就绪事件
    void SetReadCallback(const EventCallback &cb) { _read_callback = cb; }
    void SetWriteCallback(const EventCallback &cb) { _write_callback = cb; }
    void SetErrorCallback(const EventCallback &cb) { _error_callback = cb; }
    void SetCloseCallback(const EventCallback &cb) { _close_callback = cb; }
    void SetEventCallback(const EventCallback &cb) { _event_callback = cb; }
    // 当前是否监控了可读
    bool ReadAble() { return _events & EPOLLIN; }
    // 当前是否监控了可写
    bool WriteAble() { return _events & EPOLLOUT; }
    // 启动读事件监控
    void EnableRead()
    {
        _events |= EPOLLIN;
        Update();
    }
    // 启动写事件监控
    void EnableWrite()
    {
        _events |= EPOLLOUT;
        Update();
    }
    // 关闭读事件监控
    void DisableRead()
    {
        _events &= ~EPOLLIN;
        Update();
    }
    // 关闭写事件监控
    void DisableWrite()
    {
        _events &= ~EPOLLOUT;
        Update();
    }
    // 关闭所有事件监控
    void DisableAll()
    {
        _events = 0;
        Update();
    }
    // 移除监控
    void Remove();
    void Update();
    // 事件处理，一旦触发了事件，就调用下面函数，自己触发了什么事件如何处理自己决定
    void HandleEvent() // todo
    {
        if ((_revents & EPOLLIN) || (_revents & EPOLLPRI) || (_revents & EPOLLHUP))
        {
            // 不管任何事件都要处理的的事件
            if (_read_callback)
                _read_callback();
        }
        // 有可能释放连接的操作事件，一次只处理一个
        if (_revents & EPOLLOUT)
        {
            if (_write_callback)
                _write_callback();
            if (_fd < 0)
                return;
        }
        if (!(_revents & EPOLLOUT))
        {
            if (_revents & EPOLLERR)
            {
                if (_error_callback)
                    _error_callback();
            }
            else if (_revents & EPOLLHUP)
            {
                if (_close_callback)
                    _close_callback();
            }
        }

        if (_event_callback)
            _event_callback();
    }
};
