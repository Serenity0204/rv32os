#pragma once
#include "FileHandleInterface.hpp"
#include "String.hpp"
#include "Thread.hpp"
#include "Vector.hpp"

class Loader
{
public:
    Loader() = default;
    // commandLine is "path arg1 arg2 ...", split on spaces; return PID if success, else -1
    // in and out become the new process's fd 0 and 1, nullptr leaves the console there
    static int loadELF(const klib::String& commandLine, FileHandleInterface* in = nullptr, FileHandleInterface* out = nullptr);

private:
    // file is set to nullptr once a process slot owns it
    static int loadFromFile(const klib::String& filename, const klib::Vector<klib::String>& argv, FileHandleInterface*& file, FileHandleInterface* in, FileHandleInterface* out);
    // strings, then the NULL terminated pointer array, on the main stack; sets sp, a0 = argc, a1 = argv
    static bool setupArgs(Thread* thread, const klib::Vector<klib::String>& argv);
};