#pragma once
#include "Common.hpp"

// the parts of the ELF32 format the loader reads (field names as in <elf.h>; the constants
// carry an ELF_ prefix so they never clash with the <elf.h> macros of host code)
const int ELF_NIDENT = 16;

// e_ident indices and values
const int ELF_EI_MAG0 = 0;
const int ELF_EI_MAG1 = 1;
const int ELF_EI_MAG2 = 2;
const int ELF_EI_MAG3 = 3;
const int ELF_EI_CLASS = 4;
const int ELF_EI_DATA = 5;
const Byte ELF_MAG0 = 0x7F;
const Byte ELF_MAG1 = 'E';
const Byte ELF_MAG2 = 'L';
const Byte ELF_MAG3 = 'F';
const Byte ELF_CLASS32 = 1;
const Byte ELF_DATA2LSB = 1;

// e_machine
const Half ELF_EM_RISCV = 243;

// p_type and p_flags
const Word ELF_PT_LOAD = 1;
const Word ELF_PF_X = 1u << 0;
const Word ELF_PF_W = 1u << 1;
const Word ELF_PF_R = 1u << 2;

struct Elf32Header
{
    Byte e_ident[ELF_NIDENT];
    Half e_type;
    Half e_machine;
    Word e_version;
    Addr e_entry;
    Word e_phoff;
    Word e_shoff;
    Word e_flags;
    Half e_ehsize;
    Half e_phentsize;
    Half e_phnum;
    Half e_shentsize;
    Half e_shnum;
    Half e_shstrndx;
};

struct Elf32ProgramHeader
{
    Word p_type;
    Word p_offset;
    Addr p_vaddr;
    Addr p_paddr;
    Word p_filesz;
    Word p_memsz;
    Word p_flags;
    Word p_align;
};

static_assert(sizeof(Elf32Header) == 52, "ELF32 header layout");
static_assert(sizeof(Elf32ProgramHeader) == 32, "ELF32 program header layout");
