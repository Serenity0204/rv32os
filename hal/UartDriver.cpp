#include "UartDriver.hpp"
#include "Mmio.hpp"

UartDriver::UartDriver(Addr base) : base(base)
{
}

void UartDriver::putChar(char c)
{
    Mmio::write8(this->base + UART_THR, static_cast<Byte>(c));
}

int UartDriver::getChar()
{
    if (!(Mmio::read8(this->base + UART_LSR) & UART_LSR_DR)) return -1;
    return Mmio::read8(this->base + UART_RBR);
}

bool UartDriver::readReady()
{
    return (Mmio::read8(this->base + UART_LSR) & (UART_LSR_DR | UART_LSR_EOF)) != 0;
}

void UartDriver::setRxInterrupt(bool enabled)
{
    Mmio::write8(this->base + UART_IER, enabled ? UART_IER_ERBFI : 0);
}

size_t UartDriver::read(Byte* buffer, size_t size)
{
    size_t count = 0;
    while (count < size)
    {
        int c = this->getChar();
        if (c < 0) break;
        buffer[count++] = static_cast<Byte>(c);
        // a line at a time, like a terminal
        if (c == '\n') break;
    }
    return count;
}

size_t UartDriver::write(const Byte* buffer, size_t size)
{
    for (size_t i = 0; i < size; ++i) this->putChar(static_cast<char>(buffer[i]));
    return size;
}

DeviceType UartDriver::getType() const
{
    return DeviceType::Uart;
}
