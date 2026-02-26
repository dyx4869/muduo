#pragma once
#include <vector>
#include <string>
#include <algorithm>
// 底层缓冲区类型
class Buffer
{
public:
    static const size_t kCheapPrepend;
    static const size_t kInitialSize;

private:
    std::vector<char> buffer_;
    size_t readerIndex_;
    size_t writerIndex_;

private:
    char* begin() { return &*buffer_.begin(); }
    const char* begin() const { return &*buffer_.begin(); }
    void makeSpace(size_t len)
    {
        if (writeableBytes() + prePendableBytes() < len + 8)
            buffer_.resize(writerIndex_ + len);
        else {
            size_t readable = readableBytes();
            std::copy(begin() + readerIndex_, begin() + writerIndex_, begin() + kCheapPrepend);
            readerIndex_ = kCheapPrepend;
            writerIndex_ = readerIndex_ + readable;
        }
    }
    char* beginWrite() { return begin() + writerIndex_; }
    const char* beginWrite() const { return begin() + writerIndex_; }

public:
    explicit Buffer(size_t initialSize = kInitialSize);
    ~Buffer() { }
    size_t readableBytes() const;
    size_t writeableBytes() const;
    size_t prePendableBytes() const;
    const char* peek() const { return begin() + readerIndex_; } // 读缓冲区的起始地址
    void retrieve(size_t len)
    {
        if (len < readableBytes()) {
            readerIndex_ += len;
        } else
            retrieveAll();
    }
    void retrieveAll() { readerIndex_ = writerIndex_ = kCheapPrepend; }
    // 将onmessage上报的buffer数据，转成string类型的数据返回
    std::string retrieveAllAsString() { return retrieveAsString(readableBytes()); }
    std::string retrieveAsString(size_t len)
    {
        std::string result(peek(), len);
        retrieve(len); // 缓冲区复位
        return result;
    }

    void ensureWriteableBytes(size_t len)
    {
        if (writeableBytes() < len)
            makeSpace(len);
    }
    void append(const char* data, size_t len)
    {
        ensureWriteableBytes(len);
        std::copy(data, data + len, beginWrite());
        writerIndex_ += len;
    }
    ssize_t readFd(int fd, int* saveErrno); // 从fd中读取数据
    ssize_t writeFd(int fd, int* saveErrno);
};