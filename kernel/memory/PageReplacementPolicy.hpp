#pragma once
#include "Common.hpp"
#include "Process.hpp"
#include "Queue.hpp"
#include "Spinlock.hpp"
#include "Utility.hpp"
#include "Vector.hpp"
#include <cstddef>

// owners: who maps the frame (bit p: process p), all at the same vpn
// an owner is added only under the space lock of one that owns it already (or to a fresh frame),
// and removed only under its own: who holds the locks of all owners sees a stable set
struct FrameInfo
{
public:
    Word owners;
    Addr vpn;
    bool allocated;

    void clear()
    {
        this->owners = 0;
        this->vpn = 0;
        this->allocated = false;
    }
};

// false when the frame cannot be taken now; true locks what keeps it from changing
// secondChance: also false for a page used since the last such call
using FrameFilter = bool (*)(const FrameInfo&, bool secondChance);

class PageReplacementPolicy
{
public:
    virtual ~PageReplacementPolicy() = default;
    virtual void init(size_t) {}
    virtual void onAllocate(size_t) {}
    virtual void onFree(size_t) {}
    virtual int findVictim(const klib::Vector<FrameInfo>&, const klib::Vector<Process*>&, FrameFilter) = 0;
};

class FIFOPolicy : public PageReplacementPolicy
{
public:
    void init(size_t totalFrames) override;
    void onAllocate(size_t ppn) override;
    void onFree(size_t ppn) override;
    int findVictim(const klib::Vector<FrameInfo>&, const klib::Vector<Process*>&, FrameFilter) override;

private:
    // queue entry is {ppn, generation}, only the latest generation of a frame is valid
    klib::Queue<klib::Pair<size_t, size_t>> queue;
    klib::Vector<size_t> generation;
    Spinlock lock{LOCK_RANK_LEAF};
};

// second chance: a hand goes round the frames and passes over a page that was used since its last visit
class ClockPolicy : public PageReplacementPolicy
{
public:
    int findVictim(const klib::Vector<FrameInfo>&, const klib::Vector<Process*>&, FrameFilter) override;

private:
    size_t hand = 0;
};
