cmake_minimum_required(VERSION 3.10)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Debug)
endif()

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR})
project(rv32umos CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_compile_options(-Wall -Wextra)

# the host side: the simulator and the disk tools (the kernel is a guest program, built below)
# common/ holds the machine constants and BootInfo, filesystem/ the on-disk layout mkdisk writes
include_directories(
    rv32vm
    rv32vm/devices
    common
    filesystem
    tools
)

file(GLOB_RECURSE SOURCES 
    "main.cpp"
    "rv32vm/*.cpp"
    "tools/DiskImage.cpp"
)

add_executable(rv32umos ${SOURCES})
# the disk image mkdisk packs and the kernel compile_kernel.sh links below
target_compile_definitions(rv32umos PRIVATE DISK_IMAGE_PATH="${CMAKE_BINARY_DIR}/disk.img" KERNEL_IMAGE_PATH="${CMAKE_BINARY_DIR}/kernel.elf")

# host tool: packs the program ELFs into the disk image, stays in the build dir
add_executable(mkdisk tools/mkdisk.cpp tools/DiskImage.cpp)
set_target_properties(mkdisk PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})

file(GLOB PROGRAM_SOURCES "user/programs/*.c")
# every program links the user lib, relink when any lib file changes
file(GLOB_RECURSE USER_LIB_FILES "user/lib/*.c" "user/lib/*.S" "user/lib/*.h")
set(PROGRAM_BINS "")
# disk names of the programs, relative to the source dir (programs/<name>.elf)
set(PROGRAM_DISK_NAMES "")

foreach(SOURCE_FILE ${PROGRAM_SOURCES})
    get_filename_component(NAME_WE ${SOURCE_FILE} NAME_WE)
    set(OUTPUT_FILE "${CMAKE_CURRENT_SOURCE_DIR}/programs/${NAME_WE}.elf")
    
    add_custom_command(
        OUTPUT ${OUTPUT_FILE}
        COMMAND ${CMAKE_SOURCE_DIR}/scripts/compile.sh ${SOURCE_FILE}
        DEPENDS ${SOURCE_FILE} ${USER_LIB_FILES}
        COMMENT "[PROGRAM] Compiling ${NAME_WE}.c"
        WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
    )
    
    list(APPEND PROGRAM_BINS ${OUTPUT_FILE})
    list(APPEND PROGRAM_DISK_NAMES "programs/${NAME_WE}.elf")
endforeach()

# every program on one disk image, stored as programs/<name>.elf
set(DISK_IMAGE "${CMAKE_BINARY_DIR}/disk.img")
add_custom_command(
    OUTPUT ${DISK_IMAGE}
    COMMAND mkdisk ${DISK_IMAGE} ${PROGRAM_DISK_NAMES}
    DEPENDS mkdisk ${PROGRAM_BINS}
    COMMENT "[DISK] Packing programs into disk.img"
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
)

add_custom_target(programs ALL DEPENDS ${PROGRAM_BINS} ${DISK_IMAGE})

# the guest kernel: freestanding RV32, relinked when any kernel or klib file changes
set(KERNEL_IMAGE "${CMAKE_BINARY_DIR}/kernel.elf")
file(GLOB_RECURSE KERNEL_FILES
    "RV32UMOS.cpp" "RV32UMOS.hpp"
    "common/*.hpp" "disk/*" "filesystem/*" "hal/*" "kernel/*" "klib/*"
    "memory/*" "process/*" "scheduler/*" "sync/*" "syscall/*" "thread/*"
)
add_custom_command(
    OUTPUT ${KERNEL_IMAGE}
    COMMAND ${CMAKE_SOURCE_DIR}/scripts/compile_kernel.sh ${KERNEL_IMAGE}
    DEPENDS ${KERNEL_FILES} ${CMAKE_SOURCE_DIR}/scripts/compile_kernel.sh
    COMMENT "[KERNEL] Building kernel.elf"
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
)
add_custom_target(kernel ALL DEPENDS ${KERNEL_IMAGE})
set_directory_properties(PROPERTIES ADDITIONAL_CLEAN_FILES "${PROGRAM_BINS};${DISK_IMAGE};${KERNEL_IMAGE}")
