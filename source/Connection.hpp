#pragma once

#include <iostream>
#include <memory>
#include <vector>

#include "EventLoop.hpp"
#include "Socket.hpp"
#include "Buffer.hpp"
#include "Any.hpp"

class Connection;
// DISCONECTED -- 连接关闭状态； CONNECTING -- 连接建⽴成功-待处理状态
// CONNECTED -- 连接建⽴完成，各种设置已完成，可以通信的状态； DISCONNECTING -- 待关闭状态
typedef enum
{
    DISCONNECTED,
    CONNECTING,
    CONNECTED,
    DISCONNECTING
} ConnStus;
using PtrConnection = std::shared_ptr<Connection>;

class Connection : public std::enable_shared_from_this<Connection>
{
private:
    uint64_t _conn_id; // 连接唯一的id
    // uint64_t _timer_id;//定时器id，这里为了简便起见，使用_conn_id
    int _sockfd;                   // 与连接关联的文件描述符
    bool _enable_inactive_release; // 连接是否启动非活跃销毁的判断标志，默认为false
    EventLoop *_loop;              // 连接所关联的一个eventloop
    ConnStus _status;              // 连接状态
    Socket _socket;                // 套接字管理
    Channel _channel;              // 连接的事件管理
    Buffer _in_buffer;             // 输入缓冲区--存储从socket中读取的数据
    Buffer _out_buffer;            // 输出缓冲区--存放要发送给对端的数据
    Any _context;                  // 请求接收处理的上下文
    /*这四个回调函数，是让服务器模块来设置的（其实服务器模块的处理回调也是组件使⽤者设置的）*/
    /*换句话说，这⼏个回调都是组件使⽤者使⽤的*/
    using ConnectedCallback = std::function<void(const PtrConnection &)>;
    using MessageCallback = std::function<void(const PtrConnection &, Buffer *)>;
    using ClosedCallback = std::function<void(const PtrConnection &)>;
    using AnyEventCallback = std::function<void(const PtrConnection &)>;
    ConnectedCallback _connect_callback;
    MessageCallback _message_callback;
    ClosedCallback _close_callback;
    AnyEventCallback _event_callback;
    /*组件内的连接关闭回调--组件内设置的，因为服务器组件内会把所有的连接管理起来，⼀旦某个连接要关闭,就应该从管理的地⽅移除掉⾃⼰的信息*/
    ClosedCallback _server_close_callback;

private:
    /*五个channel的事件回调函数*/
    // 描述符可读事件触发后调⽤的函数，接收socket数据放到接收缓冲区中，然后调⽤_message_callback
    // 这是参考代码的read函数
    // void HandleRead()
    // {
    //     // 1. 接收socket的数据，放到缓冲区
    //     char buf[65536];
    //     ssize_t ret = _socket.NoBlockRecv(buf, 65535);
    //     if (ret < 0)
    //         // 出错了不能直接关闭连接

    //         return ShutdownInLoop();
    //     // 这⾥的等于0表⽰的是没有读取到数据，⽽并不是连接断开了，连接断开返回的是-1
    //     // 将数据放⼊输⼊缓冲区,写⼊之后顺便将写偏移向后移动
    //     _in_buffer.WriteAndPush(buf, ret);
    //     // 2. 调⽤message_callback进⾏业务处理
    //     if (_in_buffer.ReadAbleSize() > 0)
    //     {
    //         // shared_from_this-- 从当前对象⾃⾝获取⾃⾝的shared_ptr管理对象
    //         _message_callback(shared_from_this(), &_in_buffer);
    //     }
    // }
    // ai建议修改的版本
    void HandleRead()
    {
        // 1. 接收socket的数据，放到缓冲区
        char buf[65536];
        ssize_t ret = _socket.NoBlockRecv(buf, 65535);
        if (ret > 0)
        {
            // 成功读取数据
            _in_buffer.WriteAndPush(buf, ret); // 写入ret长的数据到buf
            if (_in_buffer.ReadAbleSize() > 0 && _message_callback)
            {
                _message_callback(shared_from_this(), &_in_buffer);
            }
        }
        else if (ret == 0)
        {
            // 对端关闭连接（发送了FIN）
            HandleClose();
        }
        else
        { // ret < 0
            if (errno == EAGAIN || errno == EWOULDBLOCK)
            {
                // 暂时无数据可读，正常情况
                return;
            }
            else
            {
                // 真正的网络错误
                HandleError();
            }
        }
    }
    // 描述符可写事件触发后调⽤的函数，将发送缓冲区中的数据进⾏发送
    void HandleWrite()
    {
        ssize_t ret = _socket.NoBlockSend(_out_buffer.ReadPosition(), _out_buffer.ReadAbleSize());
        if (ret < 0)
        {
            // 发送错误就该关闭连接了，
            if (_in_buffer.ReadAbleSize() > 0 && _message_callback)
            {
                _message_callback(shared_from_this(), &_in_buffer); // shared_from_this其实就是代替了this的功能
            }
            return Release(); // 这时候就是实际的关闭释放操作了
        }
        _out_buffer.MoveReadOffset(ret);
        if (_out_buffer.ReadAbleSize() == 0)
        {
            _channel.DisableWrite(); // 没有数据待发送了，关闭写事件监控
            // 如果当前是连接待关闭状态，则有数据，发送完数据释放连接，没有数据则直接释放
            if (_status == DISCONNECTING)
                return Release();
        }
        return;
    }
    // 描述符触发挂断事件
    void HandleClose()
    {
        if (_status == DISCONNECTED)
            return;
        /*⼀旦连接挂断了，套接字就什么都⼲不了了，因此有数据待处理就处理⼀下，完毕关闭连接*/
        if (_in_buffer.ReadAbleSize() > 0)
            _message_callback(shared_from_this(), &_in_buffer);
        return Release();
    }
    // 描述符触发出错事件
    void HandleError()
    {
        return HandleClose();
    }
    // 描述符触发任意事件: 1. 刷新连接的活跃度--延迟定时销毁任务； 2. 调⽤组件使⽤的任意事件回调
    void HandleEvent()
    {
        if (_enable_inactive_release == true)
        {
            _loop->TimerRefresh(_conn_id);
        }
        if (_event_callback)
            _event_callback(shared_from_this());
    }
    // 连接获取之后，所处的状态下要进⾏各种设置（启动读监控,调⽤回调函数）
    void EstablishedInLoop()
    {
        // 1. 修改连接状态； 2. 启动读事件监控； 3. 调⽤回调函数
        assert(_status == CONNECTING); // 当前状态必须是上层的半连接状态
        _status = CONNECTED;
        _channel.EnableRead(); // 将服务器状态有建立连接到准备接收，准备处理客户端请求
        if (_connect_callback)
            _connect_callback(shared_from_this());
    }
    // 这个接⼝才是实际的释放接⼝
    void ReleaseInLoop()
    {
        // 1.修改连接状态，将其置为disconnected
        _status = DISCONNECTED;
        // 2.移除连接的事件监控
        _channel.Remove(); // to ask?这个是一个很长的调用逻辑，先调用channel的remove，channel再调用eventloop的removeevent，eventloop再调用poller的removeevent，poller再操作其内部的存放了文件描述符和_channel的映射关系的哈希表，删除对应映射关系
        // 3.关闭描述符
        _socket.Close();
        // 4.如果当前定时器中还有定时销毁任务，则取消任务
        if (_loop->HasTimer(_conn_id))
            CancelInactiveReleaseInLoop();
        // 5.调用关闭回调函数，避免先移除服务器管理的连接信息导致connection被释放，再去处理会报错，因此先调用用户的回调函数
        if (_close_callback)
            _close_callback(shared_from_this());
        // 6.移除服务器内部管理的连接信息
        if (_server_close_callback)
            _server_close_callback(shared_from_this());
    }
    // 这个接⼝并不是实际的发送接⼝，⽽只是把数据放到了发送缓冲区，启动了可写事件监控
    void SendInLoop(Buffer buf)
    {
        if (_status == DISCONNECTED)
            return;
        _out_buffer.WriteBufferAndPush(buf); // 将buf写入输出缓冲区
        if (_channel.WriteAble() == false)
            _channel.EnableWrite();
    }
    // 这个关闭操作并⾮实际的连接释放操作，需要判断还有没有数据待处理，待发送
    void ShutdownInLoop()
    {
        _status = DISCONNECTING;
        if (_in_buffer.ReadAbleSize() > 0)
        {
            if (_message_callback)
            {
                _message_callback(shared_from_this(), &_in_buffer);
            }
        }
        // 要么就是写⼊数据的时候出错关闭，要么就是没有待发送数据，直接关闭
        if (_out_buffer.ReadAbleSize() > 0)
        {
            if (_channel.WriteAble() == false)
                _channel.EnableWrite();
        }
        if (_out_buffer.ReadAbleSize() == 0)
        {
            Release();
        }
    }
    //  启动⾮活跃连接超时释放规则
    void EnableInactiveReleaseInLoop(int sec)
    {
        // 1. 将判断标志 _enable_inactive_release 置为true
        _enable_inactive_release = true;
        // 2. 如果当前定时销毁任务已经存在，那就刷新延迟⼀下即可
        if (_loop->HasTimer(_conn_id))
            return _loop->TimerRefresh(_conn_id);
        // 3. 如果不存在定时销毁任务，则新增
        //_loop->TimerAdd(_conn_id, sec, std::bind(&Connection::Release, this)); // 其实就是设置在sec秒后对_conn_id号的定时器执行release操作

        auto self = shared_from_this();
        _loop->TimerAdd(_conn_id, sec, [self]()
                        { self->Release(); });
    }
    void CancelInactiveReleaseInLoop()
    {
        _enable_inactive_release = false;
        if (_loop->HasTimer(_conn_id))
            _loop->TimerCancel(_conn_id);
    }
    void UpgradeInLoop(const Any &context,
                       const ConnectedCallback &conn,
                       const MessageCallback &msg,
                       const ClosedCallback &closed,
                       const AnyEventCallback &event)
    {
        _context = context;
        _connect_callback = conn;
        _message_callback = msg;
        _close_callback = closed;
        _event_callback = event;
    }

public:
    Connection(EventLoop *loop, uint64_t conn_id, int sockfd)
        : _loop(loop),
          _conn_id(conn_id),
          _sockfd(sockfd),
          _socket(sockfd),
          _enable_inactive_release(false),
          _status(CONNECTING),
          _channel(_loop, _sockfd)
    {
        _channel.SetReadCallback(std::bind(&Connection::HandleRead, this));
        _channel.SetWriteCallback(std::bind(&Connection::HandleWrite, this));
        _channel.SetCloseCallback(std::bind(&Connection::HandleClose, this));
        _channel.SetErrorCallback(std::bind(&Connection::HandleError, this));
        _channel.SetEventCallback(std::bind(&Connection::HandleEvent, this));
    }
    ~Connection() { DBG_LOG("RELEASE CONNECTION:%p", this); }
    // 获取管理的⽂件描述符
    int Fd() { return _sockfd; }
    // 获取连接ID
    int Id() { return _conn_id; }
    // 是否处于CONNECTED状态
    bool Connected() { return (_status == CONNECTED); }
    // 设置上下⽂--连接建⽴完成时进⾏调⽤
    void SetContext(const Any &other) { _context = other; }
    Any *GetContext() { return &_context; }
    void SetConnectedCallback(const ConnectedCallback &cb) { _connect_callback = cb; }
    void SetMessageCallback(const MessageCallback &cb) { _message_callback = cb; }
    void SetClosedCallback(const ClosedCallback &cb) { _close_callback = cb; }
    void SetAnyEventCallback(const AnyEventCallback &cb) { _event_callback = cb; }
    void SetSvrClosedCallback(const ClosedCallback &cb) { _server_close_callback = cb; }
    // 连接建⽴就绪后，进⾏channel回调设置，启动读监控，调⽤_connected_callback
    void Established()
    {
        _loop->RunInLoop(std::bind(&Connection::EstablishedInLoop, this));
    }
    // 发送数据，将数据放到发送缓冲区，启动写事件监控
    void Send(const char *data, size_t len)
    {
        Buffer buf;
        buf.WriteAndPush(data, len);
        _loop->RunInLoop(std::bind(&Connection::SendInLoop, this, std::move(buf)));
    }
    // 提供给组件使⽤者的关闭接⼝--并不实际关闭，需要判断有没有数据待处理
    void Shutdown() { _loop->RunInLoop(std::bind(&Connection::ShutdownInLoop, this)); }
    void Release() { _loop->QueueInLoop(std::bind(&Connection::ReleaseInLoop, this)); }
    // 启动⾮活跃销毁，并定义多⻓时间⽆通信就是⾮活跃，添加定时任务
    void EnableInactiveRelease(int sec) { _loop->RunInLoop(std::bind(&Connection::EnableInactiveReleaseInLoop, this, sec)); }
    // 取消⾮活跃销毁
    void CancelInactiveRelease() { _loop->RunInLoop(std::bind(&Connection::CancelInactiveReleaseInLoop, this)); }
    void Upgrade(const Any &context, const ConnectedCallback &conn,
                 const MessageCallback &msg,
                 const ClosedCallback &closed,
                 const AnyEventCallback &event)
    {
        _loop->AssertInLoop();
        _loop->RunInLoop(std::bind(&Connection::UpgradeInLoop, this, context, conn, msg, closed, event));
    }
};
