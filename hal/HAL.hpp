#pragma once
#include "BlockDriver.hpp"
#include "CLINTDriver.hpp"
#include "Common.hpp"
#include "DebugPortDriver.hpp"
#include "Device.hpp"
#include "DeviceMap.hpp"
#include "DiskInterface.hpp"
#include "KernelAlias.hpp"
#include "RTCDriver.hpp"
#include "SysConDriver.hpp"
#include "UARTDriver.hpp"

class HAL
{
private:
    DeviceMap devices;

public:
    HAL() = default;
    ~HAL() = default;

    // device related
    template <typename T>
    inline T* getDevice(DeviceType type) const
    {
        return this->devices.getDevice<T>(type);
    }

    inline void registerDevice(Device* dev)
    {
        this->devices.registerDevice(dev);
    }
};

#define DISK_HAL K_HAL->getDevice<DiskInterface>(DeviceType::Disk)
#define SYSCON_HAL K_HAL->getDevice<SysConDriver>(DeviceType::SysCon)
#define UART_HAL K_HAL->getDevice<UARTDriver>(DeviceType::UART)
#define CLINT_HAL K_HAL->getDevice<CLINTDriver>(DeviceType::CLINT)
#define RTC_HAL K_HAL->getDevice<RTCDriver>(DeviceType::RTC)
#define DEBUGPORT_HAL K_HAL->getDevice<DebugPortDriver>(DeviceType::DebugPort)
