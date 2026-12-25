#pragma once
#include "Platform.hpp"
#include <map>
#include <string>
#include <vector>

// builds a flattened device tree, nodes and properties in call order
class DeviceTreeWriter
{
public:
    DeviceTreeWriter() = default;
    ~DeviceTreeWriter() = default;

    void beginNode(const std::string& name);
    void endNode();
    // no value: a boolean property
    void property(const std::string& name);
    void property(const std::string& name, const std::vector<Word>& cells);
    void property(const std::string& name, const std::string& text);
    void property(const std::string& name, const std::vector<std::string>& list);

    std::vector<Byte> finish();

private:
    std::vector<Byte> structBlock;
    std::vector<Byte> stringBlock;
    std::map<std::string, Word> nameOffsets;

    void addProperty(const std::string& name, const std::vector<Byte>& value);
};

// the tree of the machine: harts, RAM, devices of Platform.hpp and, in /chosen, what the kernel is asked to do
std::vector<Byte> buildDeviceTree(Addr ramSize, std::size_t numHarts, bool logs, const std::vector<std::string>& programs);
// the first program the kernel cannot be handed (too many, or too long a name), nullptr when all fit
const std::string* findRejectedProgram(const std::vector<std::string>& programs);
// where the tree goes: the last pages of RAM
Addr deviceTreeAddr(Addr ramSize, std::size_t treeSize);
