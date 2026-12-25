#pragma once
#include "Common.hpp"
#include "Device.hpp"

// routes the device interrupts to harts and says which one to serve
class PLICDriver : public Device
{
public:
    explicit PLICDriver(Addr base);
    ~PLICDriver() = default;

    // the source interrupts that hart from now on; no lock, boot only
    void enable(Word source, Word hart);
    // the next source of this hart, 0 when there is none; it is not raised again until complete()
    Word claim();
    void complete(Word source);

    DeviceType getType() const override;

private:
    Addr base;

    // claim and complete register of this hart
    Addr claimRegister() const;
};
