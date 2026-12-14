#pragma once
#include "Bus.hpp"
#include "Common.hpp"
#include <string>

// 16550 subset on the host console: THR writes go to stdout, RBR reads come from stdin.
// receiving is still synchronous: reading LSR with no byte buffered blocks on the host stdin,
// DR stays clear at end of input (interrupt driven polling comes in M5)
class Uart : public BusDevice
{
public:
    Uart() = default;
    ~Uart();

    Word load(Addr offset, std::size_t size) override;
    void store(Addr offset, std::size_t size, Word value) override;

    // write out buffered output
    void flush();

private:
    std::string txBuffer;
    int rxByte = -1;
    bool rxEof = false;

    // blocking read of one host stdin byte into rxByte, false at end of input
    bool fillRx();
};
