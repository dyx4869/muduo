#pragma once

#include "noncopyable.h"
#include <memory>
#include <string>
#include <atomic>
#include <inetAddress.h>
#include "Callbacks.h"
#include "Buffer.h"
#include "Timestamp.h"
class Channel;
class EventLoop;
class Socket;
/*
    tcpserver -> acceptor  -> 新用户连接，通过accept得到connfd
    -> tcpconnection 设置回调->channel->poller->事件发生，触发回调
*/

class TcpConnection : noncopyable, public std::enable_shared_from_this<TcpConnection>
{
private:
    enum StateE {
        kDisconnected,
        kConnecting,
        kConnected,
        kDisconnecting,
    };
    EventLoop* loop_; // 这里绝对不是baseloop
    const std::string name_;
    std::atomic_int state_;
    bool reading_;
    std::unique_ptr<Socket> socket_;
    std::unique_ptr<Channel> channel_;
    const InetAddress localAddr_; // 要分配内存，需要知道InetAddress的大小，要包含头文件
    const InetAddress peerAddr_;

    ConnectionCallback connectionCallback_;       // 新连接建立和连接关闭时都会调用
    MessageCallback messageCallback_;             // 有读写事件的回调
    WriteCompleteCallback writeCompleteCallback_; // 消息发送完成以后的回调
    CloseCallback closeCallback_;
    HighWaterMarkCallback highWaterMarkCallback_;

    size_t highWaterMark_;

    Buffer inputBuffer_;  // 接收数据缓冲区
    Buffer outputBuffer_; // 发送数据缓冲区

private:
    void handleRead(Timestamp receiveTime);
    void handleWrite();
    void handleClose();
    void handleError();
    void sendInLoop(const void* message, size_t len);
    void shutdownInLoop();


public:
    TcpConnection(EventLoop* loop,
        const std::string name,
        int sockfd,
        const InetAddress localAddr,
        const InetAddress peerAddr);
    ~TcpConnection();
    // 发送数据
    void send(const void* message, int len);
    void send(const std ::string buf);
    // 断开连接
    void shutdown();
    // 连接建立
    void connectEstablished();
    // 连接销毁
    void connectDestoryed();


    EventLoop* getLoop() const { return loop_; }
    const InetAddress& localAddr() const { return localAddr_; }
    const InetAddress& peerAddr() const { return peerAddr_; }
    const std::string name() const { return name_; }
    bool connected() const { return state_ == kConnected; }
    bool disconnected() const { return state_ == kDisconnected; }
    void setState(StateE state) { state_ = state; }
    void setConnectionCallback(const ConnectionCallback& cb) { connectionCallback_ = cb; }
    void setMessageCallback(const MessageCallback& cb) { messageCallback_ = cb; }
    void setWriteCompleteCallback(const WriteCompleteCallback& cb) { writeCompleteCallback_ = cb; }
    void setCloseCallback(const CloseCallback& cb) { closeCallback_ = cb; }
    void setHighWaterMarkCallback(const HighWaterMarkCallback& cb) { highWaterMarkCallback_ = cb; }
};
