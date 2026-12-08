#include "pch.h"
#include "Engine.h"
#include "rei_data_assets/render/RendererSettings.h"
#include "FrameRateLimiter.h"

#include <thread>

namespace rei::internal::engine
{
    FrameRateLimiter::FrameRateLimiter(const Engine& engine)
        : _engine(engine)
#ifdef _WIN32
        , _timer(CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_MODIFY_STATE | SYNCHRONIZE))
#endif
    {
    }

    FrameRateLimiter::~FrameRateLimiter()
    {
#ifdef _WIN32
        if (_timer != nullptr) CloseHandle(_timer);
#endif
    }

    void FrameRateLimiter::BeginFrame()
    {
        const auto& profile = _engine.GetProjectRendererSettings();
        const auto& settings = profile.IsLoaded() ? *profile.Get() : render::RendererSettings::Fallback();
        const auto framesPerSecond = settings.GetFrameRateLimit();
        if (framesPerSecond == _framesPerSecond) return;

        _framesPerSecond = framesPerSecond;
        if (_framesPerSecond == 0) return;

        _framePeriod = std::chrono::ceil<Clock::duration>(std::chrono::duration<f64>(1.0 / _framesPerSecond));
        _nextFrame = Clock::now() + _framePeriod;
    }

    void FrameRateLimiter::EndFrame()
    {
        if (_framesPerSecond == 0 || !_engine.IsRunning()) return;

        const auto deadline = _nextFrame;
        const auto now = Clock::now();
        if (now >= deadline)
        {
            _nextFrame = now + _framePeriod;
            return;
        }

        // Keep the schedule independent of how late the timer wakes up.
        _nextFrame += _framePeriod;

#ifdef _WIN32
        if (_timer != nullptr)
        {
            using TimerInterval = std::chrono::duration<i64, std::ratio<1, 10'000'000>>;
            LARGE_INTEGER dueTime{};
            dueTime.QuadPart = -std::chrono::ceil<TimerInterval>(deadline - now).count();
            if (SetWaitableTimer(_timer, &dueTime, 0, nullptr, nullptr, FALSE)
                && WaitForSingleObject(_timer, INFINITE) == WAIT_OBJECT_0) return;
        }
#endif

        std::this_thread::sleep_until(deadline);
    }
}
