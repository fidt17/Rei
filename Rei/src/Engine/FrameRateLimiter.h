#pragma once

#include <chrono>

#ifdef _WIN32
#include <windows.h>
#endif

#include "Common/Primitives.h"

namespace rei::internal::engine
{
    class Engine;

    class FrameRateLimiter
    {
    public:
        explicit FrameRateLimiter(const Engine& engine);
        ~FrameRateLimiter();

        FrameRateLimiter(const FrameRateLimiter&) = delete;
        FrameRateLimiter& operator=(const FrameRateLimiter&) = delete;

        void BeginFrame();
        void EndFrame();

    private:
        using Clock = std::chrono::steady_clock;

        const Engine& _engine;
        i32 _framesPerSecond = 0;
        Clock::duration _framePeriod{};
        Clock::time_point _nextFrame{};

#ifdef _WIN32
        HANDLE _timer;
#endif
    };
}
