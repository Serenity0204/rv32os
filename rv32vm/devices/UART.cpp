#include "UART.hpp"
#include "PLIC.hpp"
#include "MachineLog.hpp"
#include <cerrno>
#include <poll.h>
#include <unistd.h>

// output is line buffered like a terminal
static const std::size_t UART_TX_BUFFER_LIMIT = 4096;
static const std::size_t UART_RX_FIFO_SIZE = 256;

UART::UART(PLIC* plic) : plic(plic)
{
}

UART::~UART()
{
    this->flush();
}

void UART::flush()
{
    std::size_t done = 0;
    while (done < this->txBuffer.size())
    {
        ssize_t written = ::write(STDOUT_FILENO, this->txBuffer.data() + done, this->txBuffer.size() - done);
        if (written <= 0) break;
        done += static_cast<std::size_t>(written);
    }
    this->txBuffer.clear();
}

void UART::readHostInput(int timeoutMs)
{
    if (this->rxEOF || this->rxFIFO.size() >= UART_RX_FIFO_SIZE) return;

    // a prompt must be visible before the host waits for input
    if (timeoutMs != 0) this->flush();
    do
    {
        struct pollfd fd = {STDIN_FILENO, POLLIN, 0};
        int ready = ::poll(&fd, 1, timeoutMs);
        if (ready < 0)
        {
            if (errno != EINTR) this->rxEOF = true;
        }
        else if (ready > 0)
        {
            if (fd.revents & POLLNVAL)
            {
                this->rxEOF = true;
            }
            else
            {
                // POLLHUP / POLLERR end up here too: a pipe with leftover data returns it, then 0
                Byte buf[UART_RX_FIFO_SIZE];
                ssize_t n = ::read(STDIN_FILENO, buf, UART_RX_FIFO_SIZE - this->rxFIFO.size());
                if (n > 0)
                {
                    this->rxFIFO.insert(this->rxFIFO.end(), buf, buf + n);
                    HWLOG("UART", "%zd input bytes received", n);
                }
                else if (n == 0)
                    this->rxEOF = true;
                else if (errno != EINTR && errno != EAGAIN)
                    this->rxEOF = true;
            }
        }
    } while (timeoutMs < 0 && this->rxFIFO.empty() && !this->rxEOF);
    if (this->rxEOF) HWLOG("UART", "end of input");
    this->updateInterrupt();
}

void UART::pollInput()
{
    if (!(this->ier & UART_IER_ERBFI) || !this->rxFIFO.empty() || this->rxEOF) return;
    if (!this->txBuffer.empty()) this->flush();
    this->readHostInput(0);
}

bool UART::canInterrupt() const
{
    return (this->ier & UART_IER_ERBFI) && !this->rxEOF;
}

void UART::updateInterrupt()
{
    this->plic->setLine(IRQ_UART, (this->ier & UART_IER_ERBFI) && (!this->rxFIFO.empty() || this->rxEOF));
}

Word UART::load(Addr offset, std::size_t)
{
    switch (offset)
    {
    case UART_RBR:
    {
        if (this->rxFIFO.empty()) this->readHostInput(0);
        if (this->rxFIFO.empty()) return 0;
        Word value = this->rxFIFO.front();
        this->rxFIFO.pop_front();
        this->updateInterrupt();
        return value;
    }
    case UART_IER:
        return this->ier;
    case UART_LSR:
    {
        if (this->rxFIFO.empty()) this->readHostInput(0);
        Word lsr = UART_LSR_THRE | UART_LSR_TEMT;
        if (!this->rxFIFO.empty())
            lsr |= UART_LSR_DR;
        else if (this->rxEOF)
            lsr |= UART_LSR_EOF;
        return lsr;
    }
    default:
        return 0;
    }
}

void UART::store(Addr offset, std::size_t, Word value)
{
    if (offset == UART_IER)
    {
        this->ier = value & UART_IER_ERBFI;
        this->updateInterrupt();
        return;
    }
    if (offset != UART_THR) return;
    char c = static_cast<char>(value & 0xFF);
    this->txBuffer.push_back(c);
    if (c == '\n' || this->txBuffer.size() >= UART_TX_BUFFER_LIMIT) this->flush();
}
