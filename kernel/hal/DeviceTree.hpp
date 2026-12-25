#pragma once
#include "Common.hpp"

// read-only view of the flattened device tree the machine left in RAM
// no heap and no constructors; the strings it returns point into the tree
class DeviceTree
{
public:
    // false when there is no usable tree at paddr, the other functions then find nothing
    static bool attach(Addr paddr);

    // first reg address of the first node compatible with it, 0 when there is none
    static Addr baseOf(const char* compatible);
    // its interrupt number at the PLIC, 0 when there is none
    static Word interruptOf(const char* compatible);
    static bool memory(Addr& base, Addr& size);
    static size_t countCpus();
    static bool hasChosen(const char* property);
    // entry index of a string list in /chosen, nullptr past its end
    static const char* chosenString(const char* property, size_t index);

private:
    struct Token
    {
        Word tag;
        // node or property name
        const char* name;
        // property value
        const Byte* data;
        Word length;
    };

    static const Byte* structs;
    static const char* strings;
    static Word structsSize;
    static Word stringsSize;

    // the node begin/end or property at offset, which moves past it; false at the end of the tree
    static bool next(Word& offset, Token& token);
    // a property, at least one cell long, of the first node compatible with it
    static bool findCompatible(const char* compatible, const char* property, Token& token);
    // a property of a child of the root, the node name taken without its unit address
    static bool findProperty(const char* node, const char* property, Token& token);
    static const char* listEntry(const Byte* data, Word length, size_t index);
    static bool equals(const char* a, const char* b);
    static bool isNamed(const char* nodeName, const char* name);
    static Word readWord(const Byte* data);
    // length when there is no NUL in the first length bytes
    static Word boundedLength(const char* text, Word length);
};
