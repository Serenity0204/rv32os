#include "PageReplacementPolicy.hpp"

void FIFOPolicy::init(size_t totalFrames)
{
    this->generation.assign(totalFrames, 0);
}

void FIFOPolicy::onAllocate(size_t ppn)
{
    SpinGuard guard(this->lock);
    if (ppn >= this->generation.size()) this->generation.resize(ppn + 1, 0);
    this->generation[ppn]++;

    // freed frames leave stale entries behind, drop them before they fill the kernel heap
    if (this->queue.size() >= 2 * this->generation.size())
    {
        for (size_t n = this->queue.size(); n > 0; --n)
        {
            klib::Pair<size_t, size_t> entry = this->queue.front();
            this->queue.pop();
            if (entry.second == this->generation[entry.first]) this->queue.push(entry);
        }
    }
    this->queue.push({ppn, this->generation[ppn]});
}

void FIFOPolicy::onFree(size_t ppn)
{
    SpinGuard guard(this->lock);
    if (ppn < this->generation.size()) this->generation[ppn]++;
}

int FIFOPolicy::findVictim(const klib::Vector<FrameInfo>& frameTable, const klib::Vector<Process*>&, FrameFilter take)
{
    // one pass over the queue; take() runs without the lock, releasing an address space wakes sleepers
    this->lock.acquire();
    for (size_t n = this->queue.size(); n > 0 && !this->queue.empty(); --n)
    {
        klib::Pair<size_t, size_t> entry = this->queue.front();
        this->queue.pop();

        if (entry.second != this->generation[entry.first] || !frameTable[entry.first].allocated) continue;
        this->lock.release();
        if (take(frameTable[entry.first])) return static_cast<int>(entry.first);
        this->lock.acquire();
        // skipped, it stays a candidate
        this->queue.push(entry);
    }
    this->lock.release();
    return -1;
}
