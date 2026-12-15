#pragma once
#include "Bus.hpp"
#include "Platform.hpp"
#include <deque>
#include <string>

class Machine;

// 16550 subset on the host console: RBR reads come from host stdin through an RX FIFO, read without blocking
// with IER.ERBFI the UART raises MEIP while a byte is buffered or the input ended (permanent)
class UART : public BusDevice
{
public:
    explicit UART(Machine* cpu);
    ~UART();

    Word load(Addr offset, std::size_t size) override;
    void store(Addr offset, std::size_t size, Word value) override;

    void flush();

    // run loop poll: reads host stdin only while the RX interrupt is enabled and nothing is buffered
    void pollInput();
    // the RX interrupt is enabled and more input can still arrive (wfi may wait for it)
    bool canInterrupt() const;
    // reads what host stdin has: 0 = no waiting, -1 = until at least one byte or end of input
    void readHostInput(int timeoutMs);

private:
    Machine* cpu;
    std::string txBuffer;
    std::deque<Byte> rxFIFO;
    Word ier = 0;
    bool rxEOF = false;

    void updateInterrupt();
};
