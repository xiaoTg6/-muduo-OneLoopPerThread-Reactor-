#pragma once

#include <iostream>
#include <vector>
#include <mutex>
#include <memory>
#include <functional>
#include <thread>
#include <condition_variable>
#include <cassert>
#include <sys/eventfd.h>

#include "Channel.hpp"
#include "Poller.hpp"
#include "TimerWheel.hpp"

// EventLoop模块可以理解就是我们上边所说的Reactor模块，它是对Poller模块，TimerQueue模块，Socket模块的⼀个整体封装，进⾏所有描述符的事件监控。
// EventLoop模块必然是⼀个对象对应⼀个线程的模块，线程内部的⽬的就是运⾏EventLoop的启动函数。
// EventLoop模块为了保证整个服务器的线程安全问题，因此要求使⽤者对于Connection的所有操作⼀定要在其对应的EventLoop线程内完成，不能在其他线程中进⾏（⽐如组件使⽤者使⽤Connection发送数据，以及关闭连接这种操作）。
// EventLoop模块保证⾃⼰内部所监控的所有描述符，都要是活跃连接，⾮活跃连接就要及时释放避免资源浪费。

class EventLoop
{
private:
    using Functor = std::function<void()>;
    std::thread::id _thread_id; // 线程id
    int _event_fd;              // eventfd唤醒的io事件监控可能导致的阻塞 to ask?
    // 这个event_fd可以说是这个模块中最精髓的一个设置，巧妙的连接了用户空间和内核空间
    std::unique_ptr<Channel> _event_channel;
    Poller _poller;              // 进行所有描述符的事件监控
    std::vector<Functor> _tasks; // 任务池
    std::mutex _mutex;           // 实现任务池操作线程安全
    TimerWheel _timer_wheel;     // 定时器模块

public:
    // 执行任务池中所有任务
    void RunAllTask()
    {
        std::vector<Functor> functor;
        {
            std::unique_lock<std::mutex> lock(_mutex);
            _tasks.swap(functor);
        }
        for (auto &f : functor)
            f();
    }
    static int CreateEventFd()
    {
        int efd = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
        if (efd < 0)
        {
            ERR_LOG("CREATE EVENTFD FAIDED!");
            abort();
        }
        return efd;
    }
    void ReadEventfd() // 唤醒eventfd，使得task中的任务得以执行
    {
        uint64_t res = 0;
        int ret = read(_event_fd, &res, sizeof(uint64_t));
        if (ret < 0)
        {
            if (errno == EAGAIN || errno == EINTR)
                return;
            ERR_LOG("READ EVENTFD FAILED!");
            abort();
        }
    }
    void WakeupEventfd()
    {
        uint64_t val = 1;
        int ret = write(_event_fd, &val, sizeof(uint64_t));
        if (ret < 0)
        {
            if (errno == EINTR)
                return;
            ERR_LOG("WRITE EVENTFD FAILED!");
            abort();
        }
        return;
    }

public:
    EventLoop()
        : _thread_id(std::this_thread::get_id()),
          _event_fd(CreateEventFd()),
          _event_channel(new Channel(this, _event_fd)),
          _timer_wheel(this)
    {
        // 给eventfd添加可读事件回调函数，读取eventfd事件通知次数
        _event_channel->SetReadCallback(std::bind(&EventLoop::ReadEventfd, this));
        // 启动eventfd的读事件监控
        _event_channel->EnableRead(); // to ask?
    }
    ~EventLoop() {}
    // 三步⾛--事件监控-》就绪事件处理-》执⾏任务
    void Start()
    {
        while (1)
        {
            // 1. 事件监控，
            std::vector<Channel *> actives;
            _poller.Poll(&actives);
            // 2. 事件处理。
            for (auto &channel : actives)
            {
                channel->HandleEvent();
            }
            // 3. 执⾏任务
            RunAllTask();
        }
    }
    // ⽤于判断当前线程是否是EventLoop对应的线程
    bool IsInLoop()
    {
        return (_thread_id == std::this_thread::get_id());
    }
    void AssertInLoop()
    {
        assert(_thread_id == std::this_thread::get_id());
    }
    // 判断将要执⾏的任务是否处于当前线程中，如果是则执⾏，不是则压⼊队列。
    void RunInLoop(const Functor &cb)
    {
        if (IsInLoop())
            return cb();
        QueueInLoop(cb);
    }
    void QueueInLoop(const Functor &cb)
    {
        {
            std::unique_lock<std::mutex> lock(_mutex);
            _tasks.push_back(cb);
        }
        // 唤醒有可能因为没有事件就绪，⽽导致的epoll阻塞；
        // 其实就是给eventfd写⼊⼀个数据，eventfd就会触发可读事件
        WakeupEventfd();
    }
    void UpdataEvent(Channel *channel)
    {
        return _poller.UpdateEvent(channel);
    }
    // 移除描述符的监控
    void RemoveEvent(Channel *channel)
    {
        return _poller.RemoveEvent(channel);
    }
    void TimerAdd(uint64_t id, uint32_t delay, const TaskFunc &cb)
    {
        return _timer_wheel.TimerAdd(id, delay, cb);
    }
    void TimerRefresh(uint64_t id)
    {
        return _timer_wheel.TimerRefresh(id);
    }
    void TimerCancel(uint64_t id)
    {
        return _timer_wheel.TimerCancel(id);
    }
    bool HasTimer(uint64_t id)
    {
        return _timer_wheel.HasTimer(id);
    }
};

class LoopThread
{
private:
    /*⽤于实现_loop获取的同步关系，避免线程创建了，但是_loop还没有实例化之前去获取_loop*/
    std::mutex _mutex;             // 互斥锁
    std::condition_variable _cond; // 条件变量
    EventLoop *_loop;
    std::thread _thread; // loop对应的线程

private:
    /*实例化 EventLoop 对象，唤醒_cond上有可能阻塞的线程，并且开始运⾏EventLoop模块的功能*/
    void ThreadEntry()
    {
        EventLoop *loop = new EventLoop();
        {
            std::unique_lock<std::mutex> lock(_mutex);
            _loop = loop;
            _cond.notify_all();
        }
        loop->Start();
        // 循环结束，释放内存
        delete loop;
    }

public:
    LoopThread()
        : _loop(nullptr),
          _thread(std::bind(&LoopThread::ThreadEntry, this))
    {
    }

    /*返回当前线程关联的EventLoop对象指针*/
    EventLoop *GetLoop()
    {
        EventLoop *loop = nullptr;
        {
            std::unique_lock<std::mutex> lock(_mutex);
            _cond.wait(lock, [&]()
                       { return _loop != nullptr; }); // to ask?
            loop = _loop;
        }
        return loop;
    }
};

class LoopThreadPool
{
private:
    int _thread_count;
    int _next_idx;
    EventLoop *_baseloop; // 主reactor
    std::vector<std::unique_ptr<LoopThread>> _threads;
    std::vector<EventLoop *> _loops; // 存的都是从reactor

public:
    LoopThreadPool(EventLoop *baseloop)
        : _baseloop(baseloop),
          _thread_count(0),
          _next_idx(0) {}
    void SetThreadCount(int count) { _thread_count = count; }
    void Create()
    {
        if (_thread_count > 0)
        {
            _threads.resize(_thread_count);
            _loops.resize(_thread_count);
            for (int i = 0; i < _thread_count; i++)
            {
                _threads[i] = std::make_unique<LoopThread>();
                _loops[i] = _threads[i]->GetLoop();
            }
        }
    }
    EventLoop *NextLoop()
    {
        if (_thread_count == 0)
            return _baseloop;
        _next_idx = (_next_idx + 1) % _thread_count;
        return _loops[_next_idx];
    }
};

#include "Channel.inl"
#include "TimerWheel.inl"