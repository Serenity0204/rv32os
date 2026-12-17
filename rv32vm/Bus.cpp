#include "Bus.hpp"
#include "Memory.hpp"

void Bus::map(Addr base, Addr size, BusDevice* device)
{
    // only the first Memory with no earlier overlapping region gets the fast path
    Memory* memory = dynamic_cast<Memory*>(device);
    if (memory != nullptr && this->ram == nullptr)
    {
        bool overlaps = false;
        for (const Region& r : this->regions)
        {
            if (static_cast<uint64_t>(r.base) < static_cast<uint64_t>(base) + size && static_cast<uint64_t>(base) < static_cast<uint64_t>(r.base) + r.size) overlaps = true;
        }
        if (!overlaps)
        {
            this->ram = memory->data();
            this->ramBase = base;
            this->ramSize = size;
        }
    }
    this->regions.push_back({base, size, device});
}

BusDevice* Bus::find(Addr paddr, std::size_t size, Addr& offset)
{
    for (const Region& region : this->regions)
    {
        // the whole access must stay inside one device
        Addr off = paddr - region.base;
        if (off < region.size && size <= region.size - off)
        {
            offset = off;
            return region.device;
        }
    }
    return nullptr;
}

bool Bus::loadSlow(Addr paddr, std::size_t size, Word& value)
{
    Addr offset = 0;
    BusDevice* device = this->find(paddr, size, offset);
    if (device == nullptr) return false;
    value = device->load(offset, size);
    return true;
}

bool Bus::storeSlow(Addr paddr, std::size_t size, Word value)
{
    Addr offset = 0;
    BusDevice* device = this->find(paddr, size, offset);
    if (device == nullptr) return false;
    device->store(offset, size, value);
    return true;
}
