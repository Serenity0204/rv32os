#pragma once
#include "Device.hpp"

class DeviceMap
{
private:
    // indexed by DeviceType, owns the drivers
    Device* devices[NUM_DEVICE_TYPES] = {};

public:
    DeviceMap() = default;
    ~DeviceMap()
    {
        for (Device*& device : this->devices)
        {
            delete device;
            device = nullptr;
        }
    }

    // device tree
    inline void registerDevice(Device* dev)
    {
        if (dev == nullptr) return;
        Device*& slot = this->devices[static_cast<std::size_t>(dev->getType())];
        if (slot != dev) delete slot;
        slot = dev;
    }

    template <typename T>
    inline T* getDevice(DeviceType type) const
    {
        return static_cast<T*>(this->devices[static_cast<std::size_t>(type)]);
    }
};
