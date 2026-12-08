#include "pch.h"
#include "FrameRateLimiter.h"

#include <thread>

namespace rei::time
{
    FrameRateLimiter::FrameRateLimiter()
#ifdef _WIN32
        : _timer(CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_MODIFY_STATE | SYNCHRONIZE))
#endif
    {
    }

    FrameRateLimiter::~FrameRateLimiter()
    {
#ifdef _WIN32
        if (_timer != nullptr) CloseHandle(_timer);
#endif
    }

    void FrameRateLimiter::Wait(const Clock::time_point frameStart, const i32 framesPerSecond) const
    {
        const auto framePeriod = std::chrono::ceil<Clock::duration>(std::chrono::duration<f64>(1.0 / framesPerSecond));
        const auto deadline = frameStart + framePeriod;
        const auto remaining = deadline - Clock::now();
        if (remaining <= Clock::duration::zero()) return;

#ifdef _WIN32
        if (_timer != nullptr)
        {
            using TimerInterval = std::chrono::duration<i64, std::ratio<1, 10'000'000>>;
            LARGE_INTEGER dueTime{};
            dueTime.QuadPart = -std::chrono::ceil<TimerInterval>(remaining).count();
            if (SetWaitableTimer(_timer, &dueTime, 0, nullptr, nullptr, FALSE)
                && WaitForSingleObject(_timer, INFINITE) == WAIT_OBJECT_0) return;
        }
#endif

        std::this_thread::sleep_until(deadline);
    }
}
