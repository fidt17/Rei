#pragma once

namespace rei::ecs
{
    template <typename T>
    class ComponentRef;
}

namespace rei::render
{
    class Camera;
    struct LightSnapshot;

    class LightCollector
    {
    public:
        static void Collect(const ecs::ComponentRef<Camera>& camera, LightSnapshot& snapshot);
    };
}
