#include "PLIC.hpp"
#include "Machine.hpp"
#include "MachineLog.hpp"

// bits 1..PLIC_NUM_SOURCES
static const Word SOURCE_MASK = static_cast<Word>((1ULL << (PLIC_NUM_SOURCES + 1)) - 2);

static const char* sourceName(Word source)
{
    if (source == IRQ_UART) return "UART";
    if (source == IRQ_RTC) return "RTC";
    if (source == IRQ_DISK) return "disk";
    return "unknown";
}

void PLIC::setLine(Word source, bool raised)
{
    Word bit = (1u << source) & SOURCE_MASK;
    if (raised) this->lines |= bit;
    else this->lines &= ~bit;
    // pending latches: a line that drops takes nothing back
    Word latched = this->pending | (this->lines & ~this->inService);
    if (latched == this->pending) return;
    HWLOG("PLIC", "source %u (%s) pending", source, sourceName(source));
    this->pending = latched;
    this->update();
}

bool PLIC::canDeliver(Word source, std::size_t hart) const
{
    return (this->enable[hart] & ~this->inService & (1u << source)) != 0 && this->priority[source] > this->threshold[hart];
}

Word PLIC::highest(std::size_t hart, Word floor) const
{
    Word candidates = this->pending & this->enable[hart];
    Word best = 0;
    for (Word source = 1; candidates != 0 && source <= PLIC_NUM_SOURCES; ++source)
    {
        if (!(candidates & (1u << source)) || this->priority[source] <= floor) continue;
        best = source;
        floor = this->priority[source];
    }
    return best;
}

void PLIC::update()
{
    for (std::size_t i = 0; i < MAX_HARTS; ++i)
    {
        if (this->harts[i] != nullptr) this->harts[i]->setInterruptPending(MIP_MEIP, this->highest(i, this->threshold[i]) != 0);
    }
}

Word PLIC::claim(std::size_t hart)
{
    // the threshold does not limit a claim
    Word source = this->highest(hart, 0);
    if (source == 0) return 0;
    this->pending &= ~(1u << source);
    this->inService |= 1u << source;
    HWLOG("PLIC", "hart %zu: claim source %u (%s)", hart, source, sourceName(source));
    this->update();
    return source;
}

void PLIC::complete(std::size_t hart, Word source)
{
    if (source > PLIC_NUM_SOURCES || !(this->enable[hart] & (1u << source))) return;
    this->inService &= ~(1u << source);
    this->pending |= this->lines & (1u << source);
    HWLOG("PLIC", "hart %zu: complete source %u (%s)%s", hart, source, sourceName(source),
          (this->lines & (1u << source)) ? ", still raised: pending again" : "");
    this->update();
}

Word PLIC::load(Addr offset, std::size_t)
{
    if (offset % 4 != 0) return 0;
    if (offset <= 4 * PLIC_NUM_SOURCES) return this->priority[offset / 4];
    if (offset == PLIC_PENDING) return this->pending;
    if (offset >= PLIC_ENABLE && offset < PLIC_ENABLE + MAX_HARTS * PLIC_ENABLE_STRIDE)
    {
        Addr in = offset - PLIC_ENABLE;
        return (in % PLIC_ENABLE_STRIDE == 0) ? this->enable[in / PLIC_ENABLE_STRIDE] : 0;
    }
    if (offset >= PLIC_CONTEXT && offset < PLIC_CONTEXT + MAX_HARTS * PLIC_CONTEXT_STRIDE)
    {
        std::size_t hart = (offset - PLIC_CONTEXT) / PLIC_CONTEXT_STRIDE;
        Addr reg = (offset - PLIC_CONTEXT) % PLIC_CONTEXT_STRIDE;
        if (reg == 0) return this->threshold[hart];
        if (reg == PLIC_CLAIM) return this->claim(hart);
    }
    return 0;
}

void PLIC::store(Addr offset, std::size_t, Word value)
{
    if (offset % 4 != 0) return;
    if (offset <= 4 * PLIC_NUM_SOURCES)
    {
        if (offset == 0) return;
        this->priority[offset / 4] = value & PLIC_MAX_PRIORITY;
        this->update();
    }
    else if (offset >= PLIC_ENABLE && offset < PLIC_ENABLE + MAX_HARTS * PLIC_ENABLE_STRIDE)
    {
        Addr in = offset - PLIC_ENABLE;
        if (in % PLIC_ENABLE_STRIDE != 0) return;
        this->enable[in / PLIC_ENABLE_STRIDE] = value & SOURCE_MASK;
        this->update();
    }
    else if (offset >= PLIC_CONTEXT && offset < PLIC_CONTEXT + MAX_HARTS * PLIC_CONTEXT_STRIDE)
    {
        std::size_t hart = (offset - PLIC_CONTEXT) / PLIC_CONTEXT_STRIDE;
        Addr reg = (offset - PLIC_CONTEXT) % PLIC_CONTEXT_STRIDE;
        if (reg == 0)
        {
            this->threshold[hart] = value & PLIC_MAX_PRIORITY;
            this->update();
        }
        else if (reg == PLIC_CLAIM) this->complete(hart, value);
    }
}
