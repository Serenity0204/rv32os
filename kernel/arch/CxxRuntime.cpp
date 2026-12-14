#include "KernelPanic.hpp"

// the few C++ runtime hooks the compiler emits calls to (no libstdc++ / libsupc++ in the kernel)
extern "C"
{
    // a pure virtual function called during construction or destruction
    void __cxa_pure_virtual()
    {
        PANIC("Pure virtual function called");
    }

    // destructors of static objects: the kernel never exits, nothing is registered
    // (built with -fno-use-cxa-atexit, so function-local statics register through atexit)
    int atexit(void (*)())
    {
        return 0;
    }
}
