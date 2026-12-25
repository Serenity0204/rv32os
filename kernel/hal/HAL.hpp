#pragma once
#include "BlockDriver.hpp"
#include "CLINTDriver.hpp"
#include "Common.hpp"
#include "DebugPortDriver.hpp"
#include "Device.hpp"
#include "DeviceMap.hpp"
#include "FramebufferDriver.hpp"
#include "KernelAlias.hpp"
#include "KeyboardDriver.hpp"
#include "PLICDriver.hpp"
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

#define DISK_HAL K_HAL->getDevice<BlockDriver>(DeviceType::Disk)
#define SYSCON_HAL K_HAL->getDevice<SysConDriver>(DeviceType::SysCon)
#define UART_HAL K_HAL->getDevice<UARTDriver>(DeviceType::UART)
#define CLINT_HAL K_HAL->getDevice<CLINTDriver>(DeviceType::CLINT)
#define RTC_HAL K_HAL->getDevice<RTCDriver>(DeviceType::RTC)
#define DEBUGPORT_HAL K_HAL->getDevice<DebugPortDriver>(DeviceType::DebugPort)
#define FB_HAL K_HAL->getDevice<FramebufferDriver>(DeviceType::Framebuffer)
#define KBD_HAL K_HAL->getDevice<KeyboardDriver>(DeviceType::Keyboard)
#define PLIC_HAL K_HAL->getDevice<PLICDriver>(DeviceType::PLIC)
