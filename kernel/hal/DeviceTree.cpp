#include "DeviceTree.hpp"
#include "FDT.hpp"

const Byte* DeviceTree::structs = nullptr;
const char* DeviceTree::strings = nullptr;
Word DeviceTree::structsSize = 0;
Word DeviceTree::stringsSize = 0;

bool DeviceTree::attach(Addr paddr)
{
    const Byte* blob = reinterpret_cast<const Byte*>(paddr);
    if (DeviceTree::readWord(blob + FDT_OFF_MAGIC) != FDT_MAGIC) return false;

    Word total = DeviceTree::readWord(blob + FDT_OFF_TOTALSIZE);
    Word structOffset = DeviceTree::readWord(blob + FDT_OFF_DT_STRUCT);
    Word structSize = DeviceTree::readWord(blob + FDT_OFF_SIZE_DT_STRUCT);
    Word stringOffset = DeviceTree::readWord(blob + FDT_OFF_DT_STRINGS);
    Word stringSize = DeviceTree::readWord(blob + FDT_OFF_SIZE_DT_STRINGS);
    if (total < FDT_HEADER_SIZE || total > MEMORY_MAX_SIZE) return false;
    if (DeviceTree::readWord(blob + FDT_OFF_VERSION) < FDT_VERSION) return false;
    if (DeviceTree::readWord(blob + FDT_OFF_LAST_COMP_VERSION) > FDT_VERSION) return false;
    if (structOffset > total || structSize > total - structOffset) return false;
    if (stringOffset > total || stringSize > total - stringOffset) return false;

    DeviceTree::structs = blob + structOffset;
    DeviceTree::structsSize = structSize;
    DeviceTree::strings = reinterpret_cast<const char*>(blob + stringOffset);
    DeviceTree::stringsSize = stringSize;
    return true;
}

Addr DeviceTree::baseOf(const char* compatible)
{
    Word offset = 0;
    Token token;
    bool matches = false;
    const Byte* reg = nullptr;
    // a node's properties come before its children, so they are complete at the next node begin or end
    while (DeviceTree::next(offset, token))
    {
        if (token.tag != FDT_PROP)
        {
            if (matches && reg != nullptr) return DeviceTree::readWord(reg);
            matches = false;
            reg = nullptr;
            continue;
        }
        if (DeviceTree::equals(token.name, "reg") && token.length >= sizeof(Word)) reg = token.data;
        if (!DeviceTree::equals(token.name, "compatible")) continue;

        for (size_t i = 0;; ++i)
        {
            const char* entry = DeviceTree::listEntry(token.data, token.length, i);
            if (entry == nullptr) break;
            if (DeviceTree::equals(entry, compatible)) matches = true;
        }
    }
    return 0;
}

bool DeviceTree::memory(Addr& base, Addr& size)
{
    Token token;
    if (!DeviceTree::findProperty("memory", "reg", token) || token.length < 2 * sizeof(Word)) return false;
    base = DeviceTree::readWord(token.data);
    size = DeviceTree::readWord(token.data + sizeof(Word));
    return true;
}

size_t DeviceTree::countCpus()
{
    Word offset = 0;
    Token token;
    int depth = 0;
    bool inCpus = false;
    size_t count = 0;
    while (DeviceTree::next(offset, token))
    {
        if (token.tag == FDT_END_NODE) --depth;
        if (token.tag != FDT_BEGIN_NODE) continue;

        ++depth;
        if (depth == 2) inCpus = DeviceTree::isNamed(token.name, "cpus");
        if (depth == 3 && inCpus && DeviceTree::isNamed(token.name, "cpu")) ++count;
    }
    return count;
}

bool DeviceTree::hasChosen(const char* property)
{
    Token token;
    return DeviceTree::findProperty("chosen", property, token);
}

const char* DeviceTree::chosenString(const char* property, size_t index)
{
    Token token;
    if (!DeviceTree::findProperty("chosen", property, token)) return nullptr;
    return DeviceTree::listEntry(token.data, token.length, index);
}

bool DeviceTree::next(Word& offset, Token& token)
{
    const Word size = DeviceTree::structsSize;
    while (offset < size && size - offset >= sizeof(Word))
    {
        token.tag = DeviceTree::readWord(DeviceTree::structs + offset);
        offset += sizeof(Word);
        if (token.tag == FDT_NOP) continue;
        if (token.tag == FDT_END_NODE) return true;

        if (token.tag == FDT_BEGIN_NODE)
        {
            token.name = reinterpret_cast<const char*>(DeviceTree::structs + offset);
            Word length = DeviceTree::boundedLength(token.name, size - offset);
            if (length == size - offset) return false;
            offset += (length + 1 + 3) & ~3u;
            return true;
        }

        if (token.tag != FDT_PROP || size - offset < 2 * sizeof(Word)) return false;
        token.length = DeviceTree::readWord(DeviceTree::structs + offset);
        Word nameOffset = DeviceTree::readWord(DeviceTree::structs + offset + sizeof(Word));
        offset += 2 * sizeof(Word);
        if (token.length > size - offset || nameOffset >= DeviceTree::stringsSize) return false;
        token.name = DeviceTree::strings + nameOffset;
        Word nameSpace = DeviceTree::stringsSize - nameOffset;
        if (DeviceTree::boundedLength(token.name, nameSpace) == nameSpace) return false;
        token.data = DeviceTree::structs + offset;
        offset += (token.length + 3) & ~3u;
        return true;
    }
    return false;
}

bool DeviceTree::findProperty(const char* node, const char* property, Token& token)
{
    Word offset = 0;
    int depth = 0;
    bool inNode = false;
    while (DeviceTree::next(offset, token))
    {
        if (token.tag == FDT_BEGIN_NODE)
        {
            ++depth;
            if (depth == 2) inNode = DeviceTree::isNamed(token.name, node);
        }
        else if (token.tag == FDT_END_NODE)
        {
            --depth;
        }
        else if (depth == 2 && inNode && DeviceTree::equals(token.name, property))
        {
            return true;
        }
    }
    return false;
}

const char* DeviceTree::listEntry(const Byte* data, Word length, size_t index)
{
    const char* text = reinterpret_cast<const char*>(data);
    Word offset = 0;
    while (offset < length)
    {
        Word entryLength = DeviceTree::boundedLength(text + offset, length - offset);
        if (entryLength == length - offset) break;
        if (index == 0) return text + offset;
        --index;
        offset += entryLength + 1;
    }
    return nullptr;
}

bool DeviceTree::equals(const char* a, const char* b)
{
    while (*a != '\0' && *a == *b)
    {
        ++a;
        ++b;
    }
    return *a == *b;
}

bool DeviceTree::isNamed(const char* nodeName, const char* name)
{
    while (*name != '\0' && *nodeName == *name)
    {
        ++nodeName;
        ++name;
    }
    return *name == '\0' && (*nodeName == '\0' || *nodeName == '@');
}

Word DeviceTree::readWord(const Byte* data)
{
    return (static_cast<Word>(data[0]) << 24) | (static_cast<Word>(data[1]) << 16) | (static_cast<Word>(data[2]) << 8) | data[3];
}

Word DeviceTree::boundedLength(const char* text, Word length)
{
    Word i = 0;
    while (i < length && text[i] != '\0') ++i;
    return i;
}
