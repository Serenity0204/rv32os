#pragma once
#include "FileHandleInterface.hpp"
#include "Segment.hpp"
#include "String.hpp"
#include "Thread.hpp"
#include "Vector.hpp"

class Process;

class Loader
{
public:
    Loader() = default;
    // commandLine is "path arg1 arg2 ...", split on spaces; return PID if success, else -1
    // in and out become the new process's fd 0 and 1, nullptr leaves the console there
    static int loadELF(const klib::String& commandLine, FileHandleInterface* in = nullptr, FileHandleInterface* out = nullptr);
    // replaces the program of the calling process; false with the old one untouched, else its registers are set up
    static bool exec(const klib::String& commandLine);

private:
    // what a checked ELF file says about the program
    struct Image
    {
        Addr entry;
        klib::Vector<Segment> segments;
    };

    // splits the command line, opens and checks the program; nullptr on failure, else the caller owns a reference
    static FileHandleInterface* openImage(const klib::String& commandLine, klib::Vector<klib::String>& argv, Image& image);
    static bool readImage(const klib::String& filename, FileHandleInterface* file, Image& image);
    static void installSegments(Process* process, const Image& image);
    // file is set to nullptr once a process slot owns it
    static int startProcess(const Image& image, const klib::Vector<klib::String>& argv, FileHandleInterface*& file, FileHandleInterface* in, FileHandleInterface* out);
    // strings, then the NULL terminated pointer array, on the main stack; sets sp, a0 = argc, a1 = argv
    static bool setupArgs(Thread* thread, const klib::Vector<klib::String>& argv);
};
