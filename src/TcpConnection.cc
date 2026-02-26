#include <TcpConnection.h>
#include "Logger.h"
#include "Socket.h"
#include "Channel.h"
#include "EventLoop.h"
#include "functional"
#include <errno.h>
#include <arpa/inet.h>
#include <netinet/tcp.h>

static EventLoop* CheckLoopNotNull(EventLoop* loop)
{
    if (loop == nullptr)
        LOG_FATAL("%s:%s:%d Tcpconnection subloop is nullptr!\n", __FILE__, __FUNCTION__, __LINE__);
    return loop;
}

// public:
TcpConnection::TcpConnection(EventLoop* loop,
    const std::string name,
    int sockfd,
    const InetAddress localAddr,
    const InetAddress peerAddr)
    : loop_(CheckLoopNotNull(loop))
    , name_(name)
    , state_(kConnecting)
    , reading_(true)
    , socket_(new Socket(sockfd))
    , channel_(new Channel(loop_, sockfd))
    , localAddr_(localAddr)
    , peerAddr_(peerAddr)
    , highWaterMark_(64 * 1024 * 1024)
{
    channel_->setReadCallback(std::bind(&TcpConnection::handleRead, this, std::placeholders::_1));
    channel_->setWriteCallback(std::bind(&TcpConnection::handleWrite, this));
    channel_->setCloseCallback(std::bind(&TcpConnection::handleClose, this));
    channel_->setErrorCallback(std::bind(&TcpConnection::handleError, this));
    LOG_INFO("TcpConnection::ctor[%s] at fd = %d\n", name_.c_str(), sockfd);
    socket_->setKeepAlive(true);
}
TcpConnection::~TcpConnection()
{
    LOG_INFO("TcpConnection::dtor[%s] at fd = %d state = %d\n", name_.c_str(), socket_->fd(), (int)state_);
}

void TcpConnection::send(const void* message, int len)
{
    if (state_ == kConnected) {
        if (loop_->isInLoopThread()) {
            sendInLoop((char*)message, len);

        } else {
            loop_->runInLoop(std ::bind(&TcpConnection::sendInLoop, this, (char*)message, len));
        }
    }
}

void TcpConnection::shutdown()
{
    if (state_ == kConnected) {
        setState(kDisconnecting);
        loop_->runInLoop(std::bind(&TcpConnection::shutdownInLoop, this));
    }
}

void TcpConnection::connectEstablished()
{
    setState(kConnected);
    channel_->tie(shared_from_this());
    channel_->enableReading(); // 注册进epoll
    connectionCallback_(shared_from_this());
}

void TcpConnection::connectDestoryed()
{
    if (state_ == kConnected) {
        setState(kDisconnected);
        channel_->disableAll();
        connectionCallback_(shared_from_this());
    }
    channel_->remove();
}
// private:
void TcpConnection::handleRead(Timestamp receiveTime)
{
    int saveErrno = 0;
    ssize_t n = inputBuffer_.readFd(channel_->fd(), &saveErrno); // writebytes
    if (n > 0) {
        messageCallback_(shared_from_this(), &inputBuffer_, receiveTime);
    } else if (n == 0)
        handleClose();
    else {
        errno = saveErrno;
        LOG_ERROR("TcpConnection::handleRead\n");
        handleError();
    }
}
void TcpConnection::handleWrite()
{
    if (channel_->isWriting()) {
        int saveErrno = 0;
        ssize_t n = outputBuffer_.writeFd(channel_->fd(), &saveErrno); // readbytes
        if (n > 0) {
            outputBuffer_.retrieve(n);
            if (outputBuffer_.readableBytes() == 0) {
                channel_->disableWriting();
                if (writeCompleteCallback_) {
                    loop_->queueInLoop(std::bind(writeCompleteCallback_, shared_from_this()));
                }
                if (state_ == kDisconnecting) {
                    shutdownInLoop();
                }
            }
        } else
            LOG_ERROR("TcpConnection::handleWrite\n");
    } else
        LOG_ERROR("TcpConnection fd = %d is down , no more writeing\n", channel_->fd());
}
void TcpConnection::handleClose()
{
    // 只有在已连接和正在断开的状态才能close
    LOG_INFO("TcpConnection::handleClose fd = %d , state = %d \n", channel_->fd(), (int)state_);
    setState(kDisconnected);
    channel_->disableAll();
    TcpConnectionPtr connPtr(shared_from_this());
    connectionCallback_(connPtr); // 执行连接关闭的回调
    closeCallback_(connPtr);      // 关闭连接的回调
}
void TcpConnection::handleError()
{
    int optval;
    socklen_t optlen = sizeof(optval);
    int err = 0;
    if (::getsockopt(channel_->fd(), SOL_SOCKET, SO_ERROR, &optval, &optlen) < 0) {
        err = errno;
    } else
        err = optval;
    LOG_ERROR("TcpConnection::handleError name: %s - so_error: %d \n", name_.c_str(), err);
}
// 发送数据  应用写的快，内核发的慢，需要将待发送数据写入缓冲区，而且设置了水位回调
void TcpConnection::sendInLoop(const void* data, size_t len)
{
    ssize_t nwrote = 0;
    ssize_t remaining = len;
    bool faultError = false;
    if (state_ == kDisconnected) {
        LOG_ERROR("disconnected ,give up send!\n");
        return;
    }
    // 对写事件不感兴趣且用户空间的写缓冲区没有数据
    if (!channel_->isWriting() && outputBuffer_.readableBytes() == 0) {
        nwrote = write(channel_->fd(), data, len);
        if (nwrote >= 0) {
            remaining = len - nwrote;
            if (remaining == 0 && writeCompleteCallback_) { // 数据发送完整，不需要给channel设置epollout事件了
                loop_->queueInLoop(std::bind(writeCompleteCallback_, shared_from_this()));
            }
        } else {
            nwrote = 0;
            if (errno != EWOULDBLOCK) {
                LOG_ERROR("TcpConnection::sendInLoop\n");
                if (errno == EPIPE || errno == ECONNRESET)
                    faultError = true;
            }
        }
    }

    if (!faultError && remaining > 0) // 没发完,需要给channel设置epollout事件了
    {
        size_t oldlen = outputBuffer_.readableBytes();
        if (oldlen + remaining > highWaterMark_ && oldlen < highWaterMark_ && highWaterMarkCallback_) {
            loop_->queueInLoop(std::bind(highWaterMarkCallback_, shared_from_this(), oldlen + remaining));
        }
        outputBuffer_.append((char*)data + nwrote, remaining);
        if (!channel_->isWriting()) {
            channel_->enableWriting();
        }
    }
}
void TcpConnection::shutdownInLoop()
{
    if (!channel_->isWriting()) // outbuffer 没写完
    {
        socket_->shutdownWrite(); // 关闭写端
    }
}
void TcpConnection::send(const std::string buf)
{
    if (state_ == kConnected) {
        if (loop_->isInLoopThread()) {
            sendInLoop(buf.c_str(), buf.size());

        } else {
            loop_->runInLoop(std ::bind(&TcpConnection::sendInLoop, this, buf.c_str(), buf.size()));
        }
    }
}