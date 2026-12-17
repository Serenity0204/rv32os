#include "KeyboardDriver.hpp"
#include "MMIO.hpp"

KeyboardDriver::KeyboardDriver(Addr base) : base(base)
{
}

int KeyboardDriver::poll()
{
    if (MMIO::read32(this->base + KBD_STATUS) == 0) return -1;
    Word event = MMIO::read32(this->base + KBD_DATA);
    return event == KBD_EMPTY ? -1 : static_cast<int>(event);
}

DeviceType KeyboardDriver::getType() const
{
    return DeviceType::Keyboard;
}
