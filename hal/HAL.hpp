#pragma once
#include "BlockDriver.hpp"
#include "ClintDriver.hpp"
#include "Common.hpp"
#include "DebugPortDriver.hpp"
#include "Device.hpp"
#include "DeviceMap.hpp"
#include "DiskInterface.hpp"
#include "KernelAlias.hpp"
#include "Machine.hpp"
#include "RtcDriver.hpp"
#include "SysConDriver.hpp"
#include "UartDriver.hpp"

class HAL
{
private:
    DeviceMap devices;
    // host build only: registers and pc of the hart (M4 replaces this with trap frames)
    Machine* cpu = nullptr;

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

    inline void attachCpu(Machine* machine) { this->cpu = machine; }
    inline Machine* getCpu() const { return this->cpu; }
};

#define CPU_HAL K_HAL->getCpu()
#define DISK_HAL K_HAL->getDevice<DiskInterface>(DeviceType::Disk)
#define SYSCON_HAL K_HAL->getDevice<SysConDriver>(DeviceType::SysCon)
#define UART_HAL K_HAL->getDevice<UartDriver>(DeviceType::Uart)
#define CLINT_HAL K_HAL->getDevice<ClintDriver>(DeviceType::Clint)
#define RTC_HAL K_HAL->getDevice<RtcDriver>(DeviceType::Rtc)
#define DEBUGPORT_HAL K_HAL->getDevice<DebugPortDriver>(DeviceType::DebugPort)
