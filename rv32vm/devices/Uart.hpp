#pragma once
#include "Bus.hpp"
#include "Common.hpp"
#include <deque>
#include <string>

class Machine;

// 16550 subset on the host console: THR writes go to stdout, RBR reads come from host stdin through an RX FIFO.
// host stdin is read without blocking (LSR/RBR reads with an empty FIFO, the run loop's periodic poll, wfi);
// with IER.ERBFI the UART raises MEIP while a byte is buffered or the input ended. end of input is permanent
class Uart : public BusDevice
{
public:
    explicit Uart(Machine* cpu);
    ~Uart();

    Word load(Addr offset, std::size_t size) override;
    void store(Addr offset, std::size_t size, Word value) override;

    // write out buffered output
    void flush();

    // run loop, every UART_POLL_INTERVAL instructions: reads host stdin without blocking, only while the RX interrupt is enabled and nothing is buffered (flushes TX first so a prompt shows)
    void pollInput();
    // the RX interrupt is enabled and more input can still arrive (wfi may wait for it)
    bool canInterrupt() const;
    // reads what host stdin has: 0 = no waiting, -1 = until at least one byte or end of input
    void readHostInput(int timeoutMs);

private:
    Machine* cpu;
    std::string txBuffer;
    std::deque<Byte> rxFifo;
    Word ier = 0;
    bool rxEof = false;

    // MEIP follows IER.ERBFI and (RX FIFO not empty or end of input)
    void updateInterrupt();
};
