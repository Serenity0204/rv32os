#pragma once
#include "Bus.hpp"
#include "Machine.hpp"
#include "Platform.hpp"
#include <array>
#include <functional>
#include <memory>
#include <vector>

class CLINT;
class PLIC;
class RTC;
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
    inline void attachPLIC(PLIC* controller) { this->plic = controller; }
    // of the external interrupt sources the UART and the RTC alarm wait for the host: an idle cluster may block on them
    inline void attachUART(UART* serial) { this->uart = serial; }
    inline void attachRTC(RTC* realTime) { this->rtc = realTime; }
    // for a window that must stay alive: no host sleep for the alarm is longer than limitMs, hook runs after each
    inline void setSleepHook(int limitMs, std::function<void()> hook)
    {
        this->sleepLimit = limitMs;
        this->sleepHook = std::move(hook);
    }

    // one round: every hart that is not waiting in wfi steps, then mtime advances by 1
    void step();
    // a seed other than 0 stalls harts and reorders them at random, to find races in the kernel
    inline void setShuffle(uint32_t seed) { this->shuffleState = seed * 0x9E3779B9u; }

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
    PLIC* plic = nullptr;
    UART* uart = nullptr;
    RTC* rtc = nullptr;
    int sleepLimit = 0;
    std::function<void()> sleepHook;
    // false only when no hart holds a valid reservation (true may be stale)
    bool reservationsLive = false;
    // xorshift state, 0 without a shuffle seed
    uint32_t shuffleState = 0;
    // rounds each hart still sits out
    std::array<uint32_t, MAX_HARTS> stalls{};

    uint32_t nextRandom();
    void shuffledStep();
    void dropReservations(Addr word);
    // every hart waits: jump to the nearest timer or disk deadline, else sleep until the alarm or host input,
    // else block on host input, else wfi is a nop
    void idle();
    void sleepUntilAlarm(bool inputWake);
};
