#include "HostIO.hpp"
#include <cerrno>
#include <deque>
#include <poll.h>
#include <sys/types.h>
#include <unistd.h>

// linked with -Wl,--wrap=poll,--wrap=read,--wrap=write; other fds go to the real calls
extern "C"
{
ssize_t __real_read(int fd, void* buf, size_t count);
ssize_t __real_write(int fd, const void* buf, size_t count);
int __real_poll(struct pollfd* fds, nfds_t nfds, int timeout);
}

static std::deque<uint8_t> inputQueue;
static bool inputClosed = false;
static std::string outputBuffer;

void HostIO::reset()
{
    inputQueue.clear();
    inputClosed = false;
    outputBuffer.clear();
}

void HostIO::pushInput(const uint8_t* data, std::size_t len)
{
    inputQueue.insert(inputQueue.end(), data, data + len);
}

void HostIO::closeInput()
{
    inputClosed = true;
}

std::string& HostIO::output()
{
    return outputBuffer;
}

extern "C" ssize_t __wrap_read(int fd, void* buf, size_t count)
{
    if (fd != STDIN_FILENO) return __real_read(fd, buf, count);
    if (inputQueue.empty())
    {
        if (inputClosed) return 0;
        errno = EAGAIN;
        return -1;
    }
    uint8_t* out = static_cast<uint8_t*>(buf);
    size_t n = 0;
    while (n < count && !inputQueue.empty())
    {
        out[n++] = inputQueue.front();
        inputQueue.pop_front();
    }
    return static_cast<ssize_t>(n);
}

extern "C" ssize_t __wrap_write(int fd, const void* buf, size_t count)
{
    if (fd != STDOUT_FILENO && fd != STDERR_FILENO) return __real_write(fd, buf, count);
    outputBuffer.append(static_cast<const char*>(buf), count);
    return static_cast<ssize_t>(count);
}

extern "C" int __wrap_poll(struct pollfd* fds, nfds_t nfds, int timeout)
{
    for (nfds_t i = 0; i < nfds; ++i)
    {
        if (fds[i].fd != STDIN_FILENO) return __real_poll(fds, nfds, timeout);
    }
    int ready = 0;
    for (nfds_t i = 0; i < nfds; ++i)
    {
        fds[i].revents = 0;
        if (!inputQueue.empty() || inputClosed)
        {
            fds[i].revents = fds[i].events & POLLIN;
            if (fds[i].revents) ++ready;
        }
    }
    // the throw leaves the machine untouched: wfi has not retired and runs again on the next slice
    if (ready == 0 && timeout < 0) throw HostIO::WouldBlock();
    // the alarm sleep, with stdin or with no fd at all
    if (ready == 0 && timeout > 0) throw HostIO::Sleep{timeout};
    return ready;
}
