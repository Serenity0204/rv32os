#include "Uart.hpp"
#include <unistd.h>

// output is line buffered like a terminal
static const std::size_t UART_TX_BUFFER_LIMIT = 4096;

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

bool Uart::fillRx()
{
    if (this->rxByte != -1) return true;
    if (this->rxEof) return false;

    // a prompt must be visible before the host blocks on input
    this->flush();
    unsigned char c = 0;
    if (::read(STDIN_FILENO, &c, 1) != 1)
    {
        this->rxEof = true;
        return false;
    }
    this->rxByte = c;
    return true;
}

Word Uart::load(Addr offset, std::size_t)
{
    switch (offset)
    {
    case UART_RBR:
    {
        if (!this->fillRx()) return 0;
        Word value = static_cast<Word>(this->rxByte);
        this->rxByte = -1;
        return value;
    }
    case UART_LSR:
    {
        Word lsr = UART_LSR_THRE | UART_LSR_TEMT;
        if (this->fillRx()) lsr |= UART_LSR_DR;
        return lsr;
    }
    default:
        return 0;
    }
}

void Uart::store(Addr offset, std::size_t, Word value)
{
    if (offset != UART_THR) return;
    char c = static_cast<char>(value & 0xFF);
    this->txBuffer.push_back(c);
    if (c == '\n' || this->txBuffer.size() >= UART_TX_BUFFER_LIMIT) this->flush();
}
