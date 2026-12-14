#pragma once
#include "FileHandleInterface.hpp"
#include <string>

class Loader
{
public:
    Loader() = default;
    // return PID if success, else -1
    static int loadELF(const std::string& filename);

private:
    // file is set to nullptr once a process slot owns it
    static int loadFromFile(const std::string& filename, FileHandleInterface*& file);
};