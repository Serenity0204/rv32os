#pragma once
#include "Bus.hpp"
#include "Platform.hpp"

class Machine;

// RISC-V platform level interrupt controller: context h is M-mode of hart h, the device lines are level triggered
class PLIC : public BusDevice
{
public:
    PLIC() = default;
    ~PLIC() = default;

    Word load(Addr offset, std::size_t size) override;
    void store(Addr offset, std::size_t size, Word value) override;

    inline void attachHart(std::size_t hart, Machine* cpu) { this->harts[hart] = cpu; }

    // the line of a device
    void setLine(Word source, bool raised);
    // once the source pends, it raises MEIP of the hart
    bool canDeliver(Word source, std::size_t hart) const;

private:
    Machine* harts[MAX_HARTS] = {};
    Word priority[PLIC_NUM_SOURCES + 1] = {};
    // one bit per source, bit 0 stays clear
    Word lines = 0;
    Word pending = 0;
    // claimed and not yet completed
    Word inService = 0;
    Word enable[MAX_HARTS] = {};
    Word threshold[MAX_HARTS] = {};

    Word claim(std::size_t hart);
    void complete(std::size_t hart, Word source);
    // the enabled pending source with the highest priority above floor, the lowest id on a tie; 0 when there is none
    Word highest(std::size_t hart, Word floor) const;
    // MEIP of every hart, after any change of state
    void update();
};
