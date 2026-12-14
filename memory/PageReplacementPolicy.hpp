#pragma once
#include "Common.hpp"
#include "Process.hpp"
#include "Queue.hpp"
#include "Utility.hpp"
#include "Vector.hpp"
#include <cstddef>

struct FrameInfo
{
public:
    int ownerPid;
    Addr vpn;
    bool allocated;

    void clear()
    {
        this->ownerPid = -1;
        this->vpn = 0;
        this->allocated = false;
    }
};

class PageReplacementPolicy
{
public:
    virtual ~PageReplacementPolicy() = default;
    virtual void init(size_t) {}
    virtual void onAllocate(size_t) {}
    virtual void onFree(size_t) {}
    virtual int findVictim(const klib::Vector<FrameInfo>&, const klib::Vector<Process*>&) = 0;
};

class FIFOPolicy : public PageReplacementPolicy
{
public:
    void init(size_t totalFrames) override;
    void onAllocate(size_t ppn) override;
    void onFree(size_t ppn) override;
    int findVictim(const klib::Vector<FrameInfo>&, const klib::Vector<Process*>&) override;

private:
    // queue entry is {ppn, generation}, only the latest generation of a frame is valid
    klib::Queue<klib::Pair<size_t, size_t>> queue;
    klib::Vector<size_t> generation;
};
