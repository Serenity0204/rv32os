#include "Rtc.hpp"
#include <chrono>

Word Rtc::load(Addr offset, std::size_t)
{
    if (offset != RTC_TIME_MS) return 0;
    auto now = std::chrono::steady_clock::now();
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count();
    return static_cast<Word>(ms & 0xFFFFFFFF);
}

void Rtc::store(Addr, std::size_t, Word)
{
    // read-only
}
