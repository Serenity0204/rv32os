#pragma once
#include "Bus.hpp"
#include "Machine.hpp"
#include "Platform.hpp"
#include <memory>
#include <vector>

class CLINT;
class UART;

// the shared bus and its harts, stepped round-robin one instruction each
class Cluster
{
public:
    explicit Cluster(std::size_t numHarts);
    ~Cluster() = default;
    Cluster(const Cluster&) = delete;
    Cluster& operator=(const Cluster&) = delete;

    inline Bus& getBus() { return this->bus; }
    inline Addr getRamSize() const { return this->ramSize; }
    inline void setRamSize(Addr size) { this->ramSize = size; }
    inline std::size_t getNumHarts() const { return this->harts.size(); }
    inline Machine& hart(std::size_t index) { return *this->harts[index]; }

    inline void attachCLINT(CLINT* timer) { this->clint = timer; }
    // the UART is the only external interrupt source; an idle cluster may wait on host stdin for it
    inline void attachUART(UART* serial) { this->uart = serial; }

    // one round: every hart that is not waiting in wfi steps, then mtime advances by 1
    void step();

    // a store or atomic to the word drops the LR reservation of every hart
    inline void invalidateReservation(Addr paddr)
    {
        if (this->reservationsLive) this->dropReservations(paddr & ~3u);
    }
    // an LR took a reservation
    inline void noteReservation() { this->reservationsLive = true; }
    // non-standard on purpose: sfence.vma is broadcast, it flushes the TLB of every hart
    void flushTLBs(bool hasAddr, Addr vaddr, bool hasASID, Word asid);

    uint64_t getInstret() const;
    uint64_t getMachineInstret() const;
    uint64_t getPageWalks() const;

private:
    Bus bus;
    Addr ramSize = MEMORY_SIZE;
    std::vector<std::unique_ptr<Machine>> harts;
    CLINT* clint = nullptr;
    UART* uart = nullptr;
    // false only when no hart holds a valid reservation (true may be stale)
    bool reservationsLive = false;

    void dropReservations(Addr word);
    // every hart waits: jump to the nearest timer deadline, else block on host input, else wfi is a nop
    void idle();
};
