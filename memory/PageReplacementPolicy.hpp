#pragma once
#include "Common.hpp"
#include "Process.hpp"
#include <cstddef>
#include <queue>
#include <utility>
#include <vector>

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
    virtual void init(std::size_t) {}
    virtual void onAllocate(std::size_t) {}
    virtual void onFree(std::size_t) {}
    virtual int findVictim(const std::vector<FrameInfo>&, const std::vector<Process*>&) = 0;
};

class FIFOPolicy : public PageReplacementPolicy
{
public:
    void init(std::size_t totalFrames) override;
    void onAllocate(size_t ppn) override;
    void onFree(std::size_t ppn) override;
    int findVictim(const std::vector<FrameInfo>&, const std::vector<Process*>&) override;

private:
    // queue entry is {ppn, generation}, only the latest generation of a frame is valid
    std::queue<std::pair<std::size_t, std::size_t>> queue;
    std::vector<std::size_t> generation;
};
