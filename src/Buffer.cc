#include "Buffer.h"
#include <errno.h>
#include <sys/uio.h>
#include <unistd.h>
const size_t Buffer::kCheapPrepend = 8;
const size_t Buffer::kInitialSize = 1024;

Buffer::Buffer(size_t initialSize)
    : buffer_(kCheapPrepend + kInitialSize)
    , readerIndex_(kCheapPrepend)
    , writerIndex_(kCheapPrepend)
{
}
// 0   kcheapindex(read)        write   end
size_t Buffer::readableBytes() const { return writerIndex_ - readerIndex_; }
size_t Buffer::writeableBytes() const { return buffer_.size() - writerIndex_; }
size_t Buffer::prePendableBytes() const { return readerIndex_; }

ssize_t Buffer::readFd(int fd, int* saveErrno)
{
    /*
    栈空间和堆空间结合
    ssize_t readv(int fd, const struct iovec *iov, int iovcnt);
    ssize_t writev(int fd, const struct iovec *iov, int iovcnt);
    函数可以将数据填入两块不连续的内存
   */
    char extrabuff[65536] = {0};

    struct iovec vec[2];
    const size_t writeable = writeableBytes();
    vec[0].iov_base = beginWrite();
    vec[0].iov_len = writeable;
    vec[1].iov_base = extrabuff;
    vec[1].iov_len = sizeof(extrabuff);

    const int iovcnt = (writeable < sizeof(extrabuff)) ? 2 : 1;
    const ssize_t n = ::readv(fd, vec, iovcnt);
    if (n < 0)
        *saveErrno = errno;
    else if (writeable >= n) {
        writerIndex_ += n;
    } else {
        writerIndex_ = buffer_.size();
        append(extrabuff, n - writeable);
    }
    return n;
}

ssize_t Buffer::writeFd(int fd, int* saveErrno)
{
    ssize_t n = write(fd, peek(), readableBytes());
    if (n < 0) {
        *saveErrno = errno;
    }
    return n;
}