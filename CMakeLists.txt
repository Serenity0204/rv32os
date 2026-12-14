cmake_minimum_required(VERSION 3.10)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Debug)
endif()

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR})
project(rv32umos CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_compile_options(-Wall -Wextra)

include_directories(
    .
    rv32vm
    rv32vm/devices
    hal
    common
    disk
    filesystem
    kernel
    memory
    process
    scheduler
    sync
    syscall
    thread
)

file(GLOB_RECURSE SOURCES 
    "RV32UMOS.cpp"
    "main.cpp"
    "common/*.cpp"
    "disk/*.cpp"
    "filesystem/*.cpp"
    "kernel/*.cpp"
    "memory/*.cpp"
    "process/*.cpp"
    "scheduler/*.cpp"
    "sync/*.cpp"
    "syscall/*.cpp"
    "thread/*.cpp"
    "rv32vm/*.cpp"
)

add_executable(rv32umos ${SOURCES})

file(GLOB PROGRAM_SOURCES "user/programs/*.c")
# every program links the user lib, relink when any lib file changes
file(GLOB_RECURSE USER_LIB_FILES "user/lib/*.c" "user/lib/*.S" "user/lib/*.h")
set(PROGRAM_BINS "")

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
endforeach()

add_custom_target(programs ALL DEPENDS ${PROGRAM_BINS})
set_directory_properties(PROPERTIES ADDITIONAL_CLEAN_FILES "${PROGRAM_BINS}")