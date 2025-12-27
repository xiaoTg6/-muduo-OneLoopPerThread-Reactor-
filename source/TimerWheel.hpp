#pragma once

#include <iostream>
#include <unordered_map>
#include <vector>
#include <functional>
#include <string>
#include <memory>
#include <sys/timerfd.h>
#include <unistd.h>

#include "Channel.hpp"
#include "log.hpp"

class EventLoop; // todo

using TaskFunc = std::function<void()>;
using ReleaseFunc = std::function<void()>;
class TimerTask
{
private:
    uint64_t _id;         // 定时器任务对象id
    uint32_t _timeout;    // 任务器超时时间
    bool _cancel;         // false正常执行，true任务取消
    TaskFunc _task_cb;    // 定时器对象要执行的定时任务
    ReleaseFunc _release; // 实际是释放任务类对象时要执行的操作，主要移除timerqueue中保存的weak_ptr<Timer>信息
public:
    TimerTask(uint64_t id, uint32_t timeout, const TaskFunc &task_cb)
        : _id(id), _timeout(timeout), _task_cb(task_cb), _cancel(false) {}
    ~TimerTask()
    {
        if (_cancel == false)
            _task_cb();
        if (_release)
            _release();
    }
    void Cancel() { _cancel = true; }
    void SetRelease(const ReleaseFunc &cb)
    {
        _release = cb;
    }
    uint32_t DelayTime()
    {
        return _timeout;
    }
};

class TimerWheel
{
private:
    using WeakTask = std::weak_ptr<TimerTask>;
    using PtrTask = std::shared_ptr<TimerTask>;
    int _tick;     // 当前的秒针，⾛到哪⾥释放哪⾥，释放哪⾥，就相当于执⾏哪⾥的任务
    int _capacity; // 表盘最⼤数量---其实就是最⼤延迟时间
    std::vector<std::vector<PtrTask>> _wheel;
    std::unordered_map<uint64_t, WeakTask> _timers;

    EventLoop *_loop;
    int _timerfd; // 定时器描述符--可读事件回调就是读取计数器，执⾏定时任务
    std::unique_ptr<Channel> _timer_channel;

private:
    void RemoveTimer(uint64_t id)
    {
        auto it = _timers.find(id);
        if (it != _timers.end())
        {
            _timers.erase(it);
        }
    }
    static int CreateTimerfd() // to ask?
    {
        int timerfd = timerfd_create(CLOCK_MONOTONIC, 0); // CLOCK_MONOTONIC是从系统启动开始计时，0表示阻塞模式
        if (timerfd < 0)
        {
            ERR_LOG("TIMERFD CREATE FAILED!");
            abort();
        }
        // int timerfd_settime(int fd, int flags, struct itimerspec *new,struct itimerspec *old);
        struct itimerspec itime;
        itime.it_value.tv_sec = 1; // 第一次超时时间为1s
        itime.it_value.tv_nsec = 0;
        itime.it_interval.tv_sec = 1; // 后续超时时间为1s
        itime.it_interval.tv_nsec = 0;
        // 这个定时器的作用是一秒后启动，之后每一秒触发一次
        timerfd_settime(timerfd, 0, &itime, NULL); // 第一个参数是timerfd_create创建的文件描述符，第二个是相对时间（相对开机时间），第三个是新的结构体指针，第四个是旧的结构体指针
        return timerfd;
    }
    int ReadTimefd()
    {
        uint64_t times;
        // 有可能因为其他描述符的事件处理花费事件⽐较⻓，然后在处理定时器描述符事件的时候，有可能就已经超时了很多次
        // read读取到的数据times:上一次read之后超时的次数
        int ret = read(_timerfd, &times, 8);
        if (ret < 0)
        {
            ERR_LOG("READ TIMEFD FAILED!");
        }
        return times;
    }
    // 这个函数应该每秒钟被执⾏⼀次，相当于秒针向后⾛了⼀步
    void RunTimerTask()
    {
        _tick = (_tick + 1) % _capacity;
        _wheel[_tick].clear();
        // 清空指定位置的数组，就会把数组中保存的所有管理定时器对象的shared_ptr释放掉
    }
    void OnTime()
    {
        // 根据实际超时次数，执行对应超时任务
        int times = ReadTimefd();
        for (int i = 0; i < times; i++)
        {
            RunTimerTask();
        }
    }
    void TimerAddInLoop(uint64_t id, uint32_t delay, const TaskFunc &cb)
    {
        PtrTask pt(new TimerTask(id, delay, cb));
        pt->SetRelease(std::bind(&TimerWheel::RemoveTimer, this, id));
        int pos = (_tick + delay) % _capacity;
        _wheel[pos].push_back(pt);
        _timers[id] = WeakTask(pt);
    }
    void TimerRefreshInLoop(uint64_t id)
    {
        // 通过保存的weakptr构造一个shared_ptr出来，添加到轮子中
        auto it = _timers.find(id);
        if (it == _timers.end())
        {
            DBG_LOG("未找到该任务!");
            return;
        }
        PtrTask pt = it->second.lock();
        if (pt)
        {
            int delay = pt->DelayTime();
            int pos = (_tick + delay) % _capacity;
            _wheel[pos].push_back(pt);
        }
    }
    void TimerCancelInLoop(uint64_t id)
    {
        auto it = _timers.find(id);
        if (it == _timers.end())
        {
            DBG_LOG("未找到该任务!");
            return;
        }
        PtrTask pt = it->second.lock();
        if (pt)
            pt->Cancel();
    }

public:
    TimerWheel(EventLoop *loop)
        : _loop(loop),
          _tick(0),
          _capacity(60),
          _wheel(_capacity),
          _timerfd(CreateTimerfd()),
          _timer_channel(new Channel(_loop, _timerfd))
    {
        // 设置timerfd的可读回调，即时间到了的处理函数
        _timer_channel->SetReadCallback(std::bind(&TimerWheel::OnTime, this));
        _timer_channel->EnableRead(); // 将timerfd的事件添加到epoll中
    }
    /*定时器中有个_timers成员，定时器信息的操作有可能在多线程中进⾏，因此需要考虑线程安全问题*/
    void TimerAdd(uint64_t id, uint32_t delay, const TaskFunc &cb);
    void TimerRefresh(uint64_t id);
    void TimerCancel(uint64_t id);
    /*这个接⼝存在线程安全问题--这个接⼝实际上不能被外界使⽤者调⽤，只能在模块内，在对应的EventLoop线程内执⾏*/
    bool HasTimer(uint64_t id)
    {
        auto it = _timers.find(id);
        if (it == _timers.end())
        {
            return false;
        }
        return true;
    }
};
