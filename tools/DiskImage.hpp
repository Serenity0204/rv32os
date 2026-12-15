#pragma once
#include "Platform.hpp"
#include "DiskLayout.hpp"
#include <string>
#include <vector>

// host side view of a disk image in the kernel's on-disk format
class DiskImage
{
public:
    DiskImage();
    ~DiskImage() = default;

    void format();
    // false when the file is missing or holds no filesystem (the disk stays as it was)
    bool load(const std::string& path);
    bool save(const std::string& path) const;

    bool hasFile(const std::string& name) const;
    bool addHostFile(const std::string& name, const std::string& hostPath);
    bool addFile(const std::string& name, const std::vector<Byte>& contents);
    bool removeFile(const std::string& name);

    inline std::vector<Byte>& getData() { return this->data; }

private:
    std::vector<Byte> data;

    SuperBlock readSuperBlock() const;
    DirEntry readEntry(uint32_t index) const;
    void writeEntry(uint32_t index, const DirEntry& entry);
};
