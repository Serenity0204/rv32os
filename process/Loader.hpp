#pragma once
#include "FileHandleInterface.hpp"
#include "String.hpp"

class Loader
{
public:
    Loader() = default;
    // return PID if success, else -1
    static int loadELF(const klib::String& filename);

private:
    // file is set to nullptr once a process slot owns it
    static int loadFromFile(const klib::String& filename, FileHandleInterface*& file);
};