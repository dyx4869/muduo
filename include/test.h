#include "TcpServer.h"

class test
{
private:
    EventLoop* loop_;

    TcpServer server_;

    void onConnection(const TcpConnectionPtr& conn)
    {
        if (conn->connected()) {
            LOG_INFO("connection up : %s.\n", conn->peerAddr().toIpPort().c_str());
        } else {
            LOG_INFO("connection down : %s.\n", conn->peerAddr().toIpPort().c_str());
        }
    }
    void onMessage(const TcpConnectionPtr& conn, Buffer* buf, Timestamp time)
    {
        std::string msg = buf->retrieveAllAsString();
        std::cout << msg << std::endl;
        conn->send(msg);
        // conn->shutdown();
    }

public:
    test(EventLoop* loop, const InetAddress& addr, const std::string& name)
        : server_(loop, addr, name)
        , loop_(loop)
    {
        server_.setConnectionCallback(std::bind(&test::onConnection, this, std::placeholders::_1));
        server_.setMessageCallback(std::bind(
            &test::onMessage, this, std::placeholders::_1, std::placeholders::_2, std::placeholders::_3));
        server_.setThreadNum(3);
    }
    ~test() { }
    void start() { server_.start(); }
};
