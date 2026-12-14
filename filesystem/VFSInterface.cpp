#include "VFSInterface.hpp"

bool VFSInterface::mount()
{
    return this->mountImpl();
}
FileHandleInterface* VFSInterface::open(const klib::String& filename)
{
    return this->openImpl(filename);
}
bool VFSInterface::createFile(const klib::String& filename, size_t sizeBytes)
{
    return this->createFileImpl(filename, sizeBytes);
}
bool VFSInterface::removeFile(const klib::String& filename)
{
    return this->removeFileImpl(filename);
}
