#include "PageReplacementPolicy.hpp"

void FIFOPolicy::init(size_t totalFrames)
{
    this->generation.assign(totalFrames, 0);
}

void FIFOPolicy::onAllocate(size_t ppn)
{
    if (ppn >= this->generation.size()) this->generation.resize(ppn + 1, 0);
    this->generation[ppn]++;
    this->queue.push({ppn, this->generation[ppn]});
}

void FIFOPolicy::onFree(size_t ppn)
{
    // invalidate any queued entry of this frame
    if (ppn < this->generation.size()) this->generation[ppn]++;
}

int FIFOPolicy::findVictim(const klib::Vector<FrameInfo>& frameTable, const klib::Vector<Process*>&)
{
    while (!this->queue.empty())
    {
        size_t victim = this->queue.front().first;
        size_t gen = this->queue.front().second;
        this->queue.pop();

        // skip stale entries (frame freed or re-queued since)
        if (gen != this->generation[victim]) continue;
        if (frameTable[victim].allocated) return static_cast<int>(victim);
    }
    return -1;
}