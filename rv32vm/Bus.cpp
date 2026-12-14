#include "Bus.hpp"

void Bus::map(Addr base, Addr size, BusDevice* device)
{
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

bool Bus::load(Addr paddr, std::size_t size, Word& value)
{
    Addr offset = 0;
    BusDevice* device = this->find(paddr, size, offset);
    if (device == nullptr) return false;
    value = device->load(offset, size);
    return true;
}

bool Bus::store(Addr paddr, std::size_t size, Word value)
{
    Addr offset = 0;
    BusDevice* device = this->find(paddr, size, offset);
    if (device == nullptr) return false;
    device->store(offset, size, value);
    return true;
}
