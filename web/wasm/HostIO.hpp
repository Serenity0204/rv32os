#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

// replaces host stdin/stdout for the wasm build: UART.cpp reaches them through ::poll/::read/::write
namespace HostIO
{
// thrown by poll(-1) with nothing queued: the only caller is Machine::waitForInterrupt via UART::readHostInput(-1)
struct WouldBlock
{
};

// thrown by poll with a timeout and nothing queued: the machine never blocks the host here
struct Sleep
{
    int ms;
};

void reset();
void pushInput(const uint8_t* data, std::size_t len);
void closeInput();
std::string& output();
}
