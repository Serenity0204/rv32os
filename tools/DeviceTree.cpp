#include "DeviceTree.hpp"
#include "CSR.hpp"
#include "FDT.hpp"
#include <cstdio>

// mtime counts machine steps, there is no real frequency
static const Word TIMEBASE_FREQUENCY = 10000000;

static void appendWord(std::vector<Byte>& out, Word value)
{
    for (int shift = 24; shift >= 0; shift -= 8) out.push_back(static_cast<Byte>(value >> shift));
}

static void appendString(std::vector<Byte>& out, const std::string& text)
{
    out.insert(out.end(), text.begin(), text.end());
    out.push_back(0);
}

static void alignWord(std::vector<Byte>& out)
{
    while (out.size() % 4 != 0) out.push_back(0);
}

void DeviceTreeWriter::beginNode(const std::string& name)
{
    appendWord(this->structBlock, FDT_BEGIN_NODE);
    appendString(this->structBlock, name);
    alignWord(this->structBlock);
}

void DeviceTreeWriter::endNode()
{
    appendWord(this->structBlock, FDT_END_NODE);
}

void DeviceTreeWriter::addProperty(const std::string& name, const std::vector<Byte>& value)
{
    auto found = this->nameOffsets.find(name);
    if (found == this->nameOffsets.end())
    {
        found = this->nameOffsets.emplace(name, static_cast<Word>(this->stringBlock.size())).first;
        appendString(this->stringBlock, name);
    }
    appendWord(this->structBlock, FDT_PROP);
    appendWord(this->structBlock, static_cast<Word>(value.size()));
    appendWord(this->structBlock, found->second);
    this->structBlock.insert(this->structBlock.end(), value.begin(), value.end());
    alignWord(this->structBlock);
}

void DeviceTreeWriter::property(const std::string& name)
{
    this->addProperty(name, {});
}

void DeviceTreeWriter::property(const std::string& name, const std::vector<Word>& cells)
{
    std::vector<Byte> value;
    for (Word cell : cells) appendWord(value, cell);
    this->addProperty(name, value);
}

void DeviceTreeWriter::property(const std::string& name, const std::string& text)
{
    std::vector<Byte> value;
    appendString(value, text);
    this->addProperty(name, value);
}

void DeviceTreeWriter::property(const std::string& name, const std::vector<std::string>& list)
{
    std::vector<Byte> value;
    for (const std::string& text : list) appendString(value, text);
    this->addProperty(name, value);
}

std::vector<Byte> DeviceTreeWriter::finish()
{
    std::vector<Byte> structs = this->structBlock;
    appendWord(structs, FDT_END);

    // the memory reservation block is just its terminating pair of 64 bit zeros
    const Word reservationSize = 16;
    const Word structOffset = FDT_HEADER_SIZE + reservationSize;
    const Word stringsOffset = structOffset + static_cast<Word>(structs.size());
    const Word totalSize = stringsOffset + static_cast<Word>(this->stringBlock.size());

    std::vector<Byte> blob;
    appendWord(blob, FDT_MAGIC);
    appendWord(blob, totalSize);
    appendWord(blob, structOffset);
    appendWord(blob, stringsOffset);
    appendWord(blob, FDT_HEADER_SIZE);
    appendWord(blob, FDT_VERSION);
    appendWord(blob, FDT_LAST_COMPATIBLE_VERSION);
    appendWord(blob, 0); // boot hart
    appendWord(blob, static_cast<Word>(this->stringBlock.size()));
    appendWord(blob, static_cast<Word>(structs.size()));
    blob.insert(blob.end(), reservationSize, 0);
    blob.insert(blob.end(), structs.begin(), structs.end());
    blob.insert(blob.end(), this->stringBlock.begin(), this->stringBlock.end());
    return blob;
}

static std::string unitName(const std::string& name, Addr addr)
{
    char unit[16];
    std::snprintf(unit, sizeof(unit), "@%x", static_cast<unsigned int>(addr));
    return name + unit;
}

// hart h's interrupt controller
static Word intcPhandle(std::size_t hart)
{
    return static_cast<Word>(hart + 1);
}

// the harts' controllers have 1..MAX_HARTS
static const Word PLIC_PHANDLE = static_cast<Word>(MAX_HARTS + 1);

static void beginDevice(DeviceTreeWriter& tree, const std::string& name, const std::vector<std::string>& compatible, Addr base, Addr size)
{
    tree.beginNode(unitName(name, base));
    tree.property("compatible", compatible);
    tree.property("reg", std::vector<Word>{base, size});
}

// source: the device's interrupt number at the PLIC, 0 without one
static void addDevice(DeviceTreeWriter& tree, const std::string& name, const std::string& compatible, Addr base, Addr size, Word source = 0)
{
    beginDevice(tree, name, {compatible}, base, size);
    if (source != 0) tree.property("interrupts", std::vector<Word>{source});
    tree.endNode();
}

static void addCpus(DeviceTreeWriter& tree, std::size_t numHarts)
{
    tree.beginNode("cpus");
    tree.property("#address-cells", std::vector<Word>{1});
    tree.property("#size-cells", std::vector<Word>{0});
    tree.property("timebase-frequency", std::vector<Word>{TIMEBASE_FREQUENCY});
    for (std::size_t i = 0; i < numHarts; ++i)
    {
        tree.beginNode(unitName("cpu", static_cast<Addr>(i)));
        tree.property("device_type", std::string("cpu"));
        tree.property("reg", std::vector<Word>{static_cast<Word>(i)});
        tree.property("status", std::string("okay"));
        tree.property("compatible", std::string("riscv"));
        tree.property("riscv,isa", std::string("rv32ima_zicsr"));
        tree.property("mmu-type", std::string("riscv,sv32"));
        tree.beginNode("interrupt-controller");
        tree.property("compatible", std::string("riscv,cpu-intc"));
        tree.property("#address-cells", std::vector<Word>{0});
        tree.property("#interrupt-cells", std::vector<Word>{1});
        tree.property("interrupt-controller");
        tree.property("phandle", std::vector<Word>{intcPhandle(i)});
        tree.endNode();
        tree.endNode();
    }
    tree.endNode();
}

static void addDevices(DeviceTreeWriter& tree, std::size_t numHarts)
{
    std::vector<Word> clintInterrupts;
    for (std::size_t i = 0; i < numHarts; ++i)
    {
        // machine software and timer
        for (Word cause : {3u, 7u}) clintInterrupts.insert(clintInterrupts.end(), {intcPhandle(i), cause});
    }
    std::vector<Word> plicInterrupts;
    // machine external, context h of the PLIC is hart h
    for (std::size_t i = 0; i < numHarts; ++i) plicInterrupts.insert(plicInterrupts.end(), {intcPhandle(i), 11u});

    tree.beginNode("soc");
    tree.property("compatible", std::string("simple-bus"));
    tree.property("#address-cells", std::vector<Word>{1});
    tree.property("#size-cells", std::vector<Word>{1});
    tree.property("ranges");
    tree.property("interrupt-parent", std::vector<Word>{PLIC_PHANDLE});
    addDevice(tree, "syscon", "rv32os,syscon", SYSCON_BASE, SYSCON_SIZE);
    beginDevice(tree, "clint", {"riscv,clint0"}, CLINT_BASE, CLINT_SIZE);
    tree.property("interrupts-extended", clintInterrupts);
    tree.endNode();
    beginDevice(tree, "interrupt-controller", {"sifive,plic-1.0.0", "riscv,plic0"}, PLIC_BASE, PLIC_SIZE);
    tree.property("#address-cells", std::vector<Word>{0});
    tree.property("#interrupt-cells", std::vector<Word>{1});
    tree.property("interrupt-controller");
    tree.property("interrupts-extended", plicInterrupts);
    tree.property("riscv,ndev", std::vector<Word>{PLIC_NUM_SOURCES});
    tree.property("phandle", std::vector<Word>{PLIC_PHANDLE});
    tree.endNode();
    addDevice(tree, "serial", "ns16550a", UART_BASE, UART_SIZE, IRQ_UART);
    addDevice(tree, "blockdev", "rv32os,blockdev", BLOCKDEV_BASE, BLOCKDEV_SIZE, IRQ_DISK);
    addDevice(tree, "debugport", "rv32os,debugport", DEBUGPORT_BASE, DEBUGPORT_SIZE);
    addDevice(tree, "rtc", "rv32os,rtc", RTC_BASE, RTC_SIZE, IRQ_RTC);
    addDevice(tree, "framebuffer", "rv32os,framebuffer", FB_BASE, FB_SIZE);
    addDevice(tree, "keyboard", "rv32os,keyboard", KBD_BASE, KBD_SIZE);
    tree.endNode();
}

std::vector<Byte> buildDeviceTree(Addr ramSize, std::size_t numHarts, bool logs, const std::vector<std::string>& programs)
{
    DeviceTreeWriter tree;
    tree.beginNode("");
    tree.property("#address-cells", std::vector<Word>{1});
    tree.property("#size-cells", std::vector<Word>{1});
    tree.property("model", std::string("rv32os"));
    tree.property("compatible", std::string("rv32os,virt"));

    tree.beginNode("chosen");
    tree.property("stdout-path", "/soc/" + unitName("serial", UART_BASE));
    if (!programs.empty()) tree.property("rv32os,programs", programs);
    if (logs) tree.property("rv32os,logs");
    tree.endNode();

    addCpus(tree, numHarts);

    tree.beginNode(unitName("memory", MEMORY_BASE));
    tree.property("device_type", std::string("memory"));
    tree.property("reg", std::vector<Word>{MEMORY_BASE, ramSize});
    tree.endNode();

    addDevices(tree, numHarts);
    tree.endNode();
    return tree.finish();
}

const std::string* findRejectedProgram(const std::vector<std::string>& programs)
{
    for (std::size_t i = 0; i < programs.size(); ++i)
    {
        if (i == MAX_BOOT_PROGRAMS || programs[i].size() >= MAX_FILE_NAME_LENGTH) return &programs[i];
    }
    return nullptr;
}

Addr deviceTreeAddr(Addr ramSize, std::size_t treeSize)
{
    const Addr pages = static_cast<Addr>((treeSize + SV32_PAGE_SIZE - 1) / SV32_PAGE_SIZE);
    return MEMORY_BASE + ramSize - pages * SV32_PAGE_SIZE;
}
