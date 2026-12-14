#pragma once
#include "Common.hpp"
#include "DiskLayout.hpp"
#include <string>
#include <vector>

// host side view of a disk image in the kernel's on-disk format (DiskLayout.hpp),
// used by mkdisk at build time and by the simulator to add command line programs
class DiskImage
{
public:
    // an empty formatted disk
    DiskImage();
    ~DiskImage() = default;

    void format();
    // false when the file is missing or holds no filesystem (the disk stays as it was)
    bool load(const std::string& path);
    bool save(const std::string& path) const;

    bool hasFile(const std::string& name) const;
    // a file named name (as the kernel sees it) with the contents of a host file
    bool addHostFile(const std::string& name, const std::string& hostPath);
    bool addFile(const std::string& name, const std::vector<Byte>& contents);
    // drops the entry, its blocks are free for the next add
    bool removeFile(const std::string& name);

    // the raw blocks, handed to the block device
    inline std::vector<Byte>& getData() { return this->data; }

private:
    std::vector<Byte> data;

    SuperBlock readSuperBlock() const;
    DirEntry readEntry(uint32_t index) const;
    void writeEntry(uint32_t index, const DirEntry& entry);
};
