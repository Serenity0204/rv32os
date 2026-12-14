#include "PageReplacementPolicy.hpp"

void FIFOPolicy::init(std::size_t totalFrames)
{
    this->generation.assign(totalFrames, 0);
}

void FIFOPolicy::onAllocate(size_t ppn)
{
    if (ppn >= this->generation.size()) this->generation.resize(ppn + 1, 0);
    this->generation[ppn]++;
    this->queue.push({ppn, this->generation[ppn]});
}

void FIFOPolicy::onFree(std::size_t ppn)
{
    // invalidate any queued entry of this frame
    if (ppn < this->generation.size()) this->generation[ppn]++;
}

int FIFOPolicy::findVictim(const std::vector<FrameInfo>& frameTable, const std::vector<Process*>&)
{
    while (!this->queue.empty())
    {
        std::size_t victim = this->queue.front().first;
        std::size_t gen = this->queue.front().second;
        this->queue.pop();

        // skip stale entries (frame freed or re-queued since)
        if (gen != this->generation[victim]) continue;
        if (frameTable[victim].allocated) return static_cast<int>(victim);
    }
    return -1;
}