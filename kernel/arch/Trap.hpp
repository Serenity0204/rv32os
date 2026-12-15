#pragma once
#include "TrapFrame.hpp"

extern "C"
{
    void trapEntry();
    [[noreturn]] void trapReturn(TrapFrame* frame);

    // instret when the hart last entered U-mode (written by trapReturn)
    extern uint64_t userEntryInstret;

    // returns the trap frame to resume; userExitInstret is instret when U-mode stopped
    TrapFrame* trapHandler(uint64_t userExitInstret);
    [[noreturn]] void kernelTrapHandler();

    [[noreturn]] void kmain(Word hartid, Addr bootInfo);
}
