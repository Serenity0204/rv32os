#pragma once
#include "Platform.hpp"

// flattened device tree, version 17: written by the simulator, read by the kernel; every field is big endian
// header | memory reservation block | structure block (tokens, 4 byte aligned) | strings block (property names)
const Word FDT_MAGIC = 0xD00DFEED;
const Word FDT_VERSION = 17;
const Word FDT_LAST_COMPATIBLE_VERSION = 16;

const Word FDT_BEGIN_NODE = 1;
const Word FDT_END_NODE = 2;
const Word FDT_PROP = 3;
const Word FDT_NOP = 4;
const Word FDT_END = 9;

// header fields, byte offsets
const Word FDT_OFF_MAGIC = 0;
const Word FDT_OFF_TOTALSIZE = 4;
const Word FDT_OFF_DT_STRUCT = 8;
const Word FDT_OFF_DT_STRINGS = 12;
const Word FDT_OFF_VERSION = 20;
const Word FDT_OFF_LAST_COMP_VERSION = 24;
const Word FDT_OFF_SIZE_DT_STRINGS = 32;
const Word FDT_OFF_SIZE_DT_STRUCT = 36;
const Word FDT_HEADER_SIZE = 40;
