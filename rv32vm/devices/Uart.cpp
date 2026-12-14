#include "Uart.hpp"
#include "Machine.hpp"
#include <cerrno>
#include <poll.h>
#include <unistd.h>

// output is line buffered like a terminal
static const std::size_t UART_TX_BUFFER_LIMIT = 4096;
static const std::size_t UART_RX_FIFO_SIZE = 256;

Uart::Uart(Machine* cpu) : cpu(cpu)
{
}

Uart::~Uart()
{
    this->flush();
}

void Uart::flush()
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

void Uart::readHostInput(int timeoutMs)
{
    if (this->rxEof || this->rxFifo.size() >= UART_RX_FIFO_SIZE) return;

    // a prompt must be visible before the host waits for input
    if (timeoutMs != 0) this->flush();
    do
    {
        struct pollfd fd = {STDIN_FILENO, POLLIN, 0};
        int ready = ::poll(&fd, 1, timeoutMs);
        if (ready < 0)
        {
            if (errno != EINTR) this->rxEof = true;
        }
        else if (ready > 0)
        {
            if (fd.revents & POLLNVAL)
            {
                this->rxEof = true;
            }
            else
            {
                // POLLHUP / POLLERR end up here too: a pipe with leftover data returns it, then 0
                Byte buf[UART_RX_FIFO_SIZE];
                ssize_t n = ::read(STDIN_FILENO, buf, UART_RX_FIFO_SIZE - this->rxFifo.size());
                if (n > 0)
                    this->rxFifo.insert(this->rxFifo.end(), buf, buf + n);
                else if (n == 0)
                    this->rxEof = true;
                else if (errno != EINTR && errno != EAGAIN)
                    this->rxEof = true;
            }
        }
    } while (timeoutMs < 0 && this->rxFifo.empty() && !this->rxEof);
    this->updateInterrupt();
}

void Uart::pollInput()
{
    if (!(this->ier & UART_IER_ERBFI) || !this->rxFifo.empty() || this->rxEof) return;
    if (!this->txBuffer.empty()) this->flush();
    this->readHostInput(0);
}

bool Uart::canInterrupt() const
{
    return (this->ier & UART_IER_ERBFI) && !this->rxEof;
}

void Uart::updateInterrupt()
{
    this->cpu->setInterruptPending(MIP_MEIP, (this->ier & UART_IER_ERBFI) && (!this->rxFifo.empty() || this->rxEof));
}

Word Uart::load(Addr offset, std::size_t)
{
    switch (offset)
    {
    case UART_RBR:
    {
        if (this->rxFifo.empty()) this->readHostInput(0);
        if (this->rxFifo.empty()) return 0;
        Word value = this->rxFifo.front();
        this->rxFifo.pop_front();
        this->updateInterrupt();
        return value;
    }
    case UART_IER:
        return this->ier;
    case UART_LSR:
    {
        if (this->rxFifo.empty()) this->readHostInput(0);
        Word lsr = UART_LSR_THRE | UART_LSR_TEMT;
        if (!this->rxFifo.empty())
            lsr |= UART_LSR_DR;
        else if (this->rxEof)
            lsr |= UART_LSR_EOF;
        return lsr;
    }
    default:
        return 0;
    }
}

void Uart::store(Addr offset, std::size_t, Word value)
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
