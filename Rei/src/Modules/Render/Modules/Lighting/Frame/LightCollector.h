#pragma once

namespace rei::render
{
    class RendererSettings;
    struct LightSnapshot;

    class LightCollector
    {
    public:
        static void Collect(const RendererSettings& settings, LightSnapshot& snapshot);
    };
}
