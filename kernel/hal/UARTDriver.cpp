#include "UARTDriver.hpp"
#include "MMIO.hpp"

UARTDriver::UARTDriver(Addr base, Word interrupt) : base(base), interrupt(interrupt)
{
}

void UARTDriver::putChar(char c)
{
    MMIO::write8(this->base + UART_THR, static_cast<Byte>(c));
}

int UARTDriver::getChar()
{
    if (!(MMIO::read8(this->base + UART_LSR) & UART_LSR_DR)) return -1;
    return MMIO::read8(this->base + UART_RBR);
}

bool UARTDriver::readReady()
{
    return (MMIO::read8(this->base + UART_LSR) & (UART_LSR_DR | UART_LSR_EOF)) != 0;
}

void UARTDriver::setRxInterrupt(bool enabled)
{
    MMIO::write8(this->base + UART_IER, enabled ? UART_IER_ERBFI : 0);
}

bool UARTDriver::rxInterruptPending()
{
    return (MMIO::read8(this->base + UART_IER) & UART_IER_ERBFI) && this->readReady();
}

size_t UARTDriver::read(Byte* buffer, size_t size)
{
    SpinGuard guard(this->lock);
    size_t count = 0;
    while (count < size)
    {
        int c = this->getChar();
        if (c < 0) break;
        buffer[count++] = static_cast<Byte>(c);
        if (c == '\n') break;
    }
    return count;
}

size_t UARTDriver::write(const Byte* buffer, size_t size)
{
    // held for the whole buffer: a line comes out whole
    SpinGuard guard(this->lock);
    for (size_t i = 0; i < size; ++i) this->putChar(static_cast<char>(buffer[i]));
    return size;
}

DeviceType UARTDriver::getType() const
{
    return DeviceType::UART;
}
