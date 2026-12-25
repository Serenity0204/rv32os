#pragma once
#include "Context.hpp"
#include "TrapFrame.hpp"

extern "C"
{
    void trapEntry();
    [[noreturn]] void trapReturn(TrapFrame* frame);
    void switchContext(Context* from, Context* to);
    // where a new thread's context starts
    [[noreturn]] void threadEntry();

    // instret when each hart last entered U-mode (written by trapReturn, indexed by mhartid)
    extern uint64_t userEntryInstret[MAX_HARTS];

    // set by hart 0 once the kernel is initialised: releases the parked harts
    extern Word smpRelease;

    // returns the trap frame to resume; userExitInstret is instret when U-mode stopped
    TrapFrame* trapHandler(uint64_t userExitInstret);
    [[noreturn]] void kernelTrapHandler();

    [[noreturn]] void kmain(Word hartid, Addr deviceTree);
    [[noreturn]] void ksecondary(Word hartid);
}
