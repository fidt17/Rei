#pragma once

#include <chrono>

#ifdef _WIN32
#include <windows.h>
#endif

#include "Common/Primitives.h"

namespace rei::time
{
    class FrameRateLimiter
    {
    public:
        using Clock = std::chrono::steady_clock;

        FrameRateLimiter();
        ~FrameRateLimiter();

        FrameRateLimiter(const FrameRateLimiter&) = delete;
        FrameRateLimiter& operator=(const FrameRateLimiter&) = delete;

        void Wait(Clock::time_point frameStart, i32 framesPerSecond) const;

    private:
#ifdef _WIN32
        HANDLE _timer;
#endif
    };
}
