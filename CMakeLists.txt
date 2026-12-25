cmake_minimum_required(VERSION 3.10)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Debug)
endif()

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR})
project(rv32os CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_compile_options(-Wall -Wextra)

include_directories(
    rv32vm
    rv32vm/devices
    platform
    tools
)

file(GLOB_RECURSE SOURCES 
    "main.cpp"
    "Display.cpp"
    "rv32vm/*.cpp"
    "tools/DeviceTree.cpp"
    "tools/DiskImage.cpp"
)

add_executable(rv32os ${SOURCES})
target_compile_definitions(rv32os PRIVATE DISK_IMAGE_PATH="${CMAKE_BINARY_DIR}/disk.img" KERNEL_IMAGE_PATH="${CMAKE_BINARY_DIR}/kernel.elf")

include(CheckIPOSupported)
check_ipo_supported(RESULT IPO_SUPPORTED OUTPUT IPO_ERROR LANGUAGES CXX)
if(IPO_SUPPORTED)
    message(STATUS "IPO/LTO enabled for rv32os")
    set_property(TARGET rv32os PROPERTY INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)
else()
    message(STATUS "IPO/LTO not supported: ${IPO_ERROR}")
endif()

find_package(SDL2 QUIET)
if(SDL2_FOUND)
    target_compile_definitions(rv32os PRIVATE RV32OS_SDL)
    if(TARGET SDL2::SDL2)
        target_link_libraries(rv32os PRIVATE SDL2::SDL2)
    else()
        target_include_directories(rv32os PRIVATE ${SDL2_INCLUDE_DIRS})
        target_link_libraries(rv32os PRIVATE ${SDL2_LIBRARIES})
    endif()
else()
    message(STATUS "SDL2 not found, building headless")
endif()

add_executable(mkdisk tools/mkdisk.cpp tools/DiskImage.cpp)
set_target_properties(mkdisk PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})

file(GLOB PROGRAM_SOURCES "user/programs/*.c")
file(GLOB_RECURSE USER_LIB_FILES "user/lib/*.c" "user/lib/*.S" "user/lib/*.h")
set(PROGRAM_BINS "")
set(PROGRAM_DISK_NAMES "")

foreach(SOURCE_FILE ${PROGRAM_SOURCES})
    get_filename_component(NAME_WE ${SOURCE_FILE} NAME_WE)
    set(OUTPUT_FILE "${CMAKE_CURRENT_SOURCE_DIR}/programs/${NAME_WE}.elf")
    
    add_custom_command(
        OUTPUT ${OUTPUT_FILE}
        COMMAND ${CMAKE_SOURCE_DIR}/scripts/compile.sh ${SOURCE_FILE}
        DEPENDS ${SOURCE_FILE} ${USER_LIB_FILES} ${CMAKE_SOURCE_DIR}/scripts/compile.sh
        COMMENT "[PROGRAM] Compiling ${NAME_WE}.c"
        WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
    )
    
    list(APPEND PROGRAM_BINS ${OUTPUT_FILE})
    list(APPEND PROGRAM_DISK_NAMES "programs/${NAME_WE}.elf")
endforeach()

# Doom: only when scripts/fetch_doom.sh has fetched the sources (and the WAD for the disk)
set(DOOM_DIR "${CMAKE_SOURCE_DIR}/third_party/doomgeneric/doomgeneric")
if(EXISTS ${DOOM_DIR})
    file(GLOB DOOM_SOURCES "${DOOM_DIR}/*.c" "${DOOM_DIR}/*.h")
    set(DOOM_ELF "${CMAKE_SOURCE_DIR}/programs/doom.elf")
    add_custom_command(
        OUTPUT ${DOOM_ELF}
        COMMAND ${CMAKE_SOURCE_DIR}/scripts/compile_doom.sh
        DEPENDS ${DOOM_SOURCES} ${CMAKE_SOURCE_DIR}/user/doom/doomgeneric_rv32os.c ${CMAKE_SOURCE_DIR}/scripts/compile_doom.sh ${USER_LIB_FILES}
        COMMENT "[PROGRAM] Compiling doom"
        WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
    )
    list(APPEND PROGRAM_BINS ${DOOM_ELF})
    list(APPEND PROGRAM_DISK_NAMES "programs/doom.elf")
    if(EXISTS "${CMAKE_BINARY_DIR}/doom1.wad")
        list(APPEND PROGRAM_DISK_NAMES "doom1.wad=${CMAKE_BINARY_DIR}/doom1.wad")
    endif()
endif()

set(DISK_IMAGE "${CMAKE_BINARY_DIR}/disk.img")
add_custom_command(
    OUTPUT ${DISK_IMAGE}
    COMMAND mkdisk ${DISK_IMAGE} ${PROGRAM_DISK_NAMES}
    DEPENDS mkdisk ${PROGRAM_BINS}
    COMMENT "[DISK] Packing programs into disk.img"
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
)

add_custom_target(programs ALL DEPENDS ${PROGRAM_BINS} ${DISK_IMAGE})

set(KERNEL_IMAGE "${CMAKE_BINARY_DIR}/kernel.elf")
file(GLOB_RECURSE KERNEL_FILES "kernel/*" "platform/*")
add_custom_command(
    OUTPUT ${KERNEL_IMAGE}
    COMMAND ${CMAKE_SOURCE_DIR}/scripts/compile_kernel.sh ${KERNEL_IMAGE}
    DEPENDS ${KERNEL_FILES} ${CMAKE_SOURCE_DIR}/scripts/compile_kernel.sh
    COMMENT "[KERNEL] Building kernel.elf"
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
)
add_custom_target(kernel ALL DEPENDS ${KERNEL_IMAGE})
set_directory_properties(PROPERTIES ADDITIONAL_CLEAN_FILES "${PROGRAM_BINS};${DISK_IMAGE};${KERNEL_IMAGE}")
