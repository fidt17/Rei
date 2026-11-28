#pragma once

#include <optional>
#include <unordered_map>

#include "BodyHandle.h"
#include "BodyTransform.h"
#include "Ecs/Entity.h"

namespace rei::physics
{
    class BodyPoseInterpolation
    {
        struct Samples
        {
            BodyHandle Body;
            BodyTransform Previous;
            BodyTransform Current;
        };

    public:
        bool Empty() const { return _samples.empty(); }
        void SetAlpha(const f32 alpha) { _alpha = alpha; }
        void Track(ecs::Entity entity, BodyHandle body, const BodyTransform& pose)
        {
            _samples.insert_or_assign(entity, Samples{body, pose, pose});
        }

        bool Tracks(ecs::Entity entity, BodyHandle body) const
        {
            const auto it = _samples.find(entity);
            return it != _samples.end() && it->second.Body == body;
        }

        void Untrack(ecs::Entity entity) { _samples.erase(entity); }

        template <typename ReadPose>
        void RecordStep(const ReadPose& readPose, const bool succeeded)
        {
            for (auto& [entity, samples] : _samples)
            {
                if (const auto pose = readPose(samples.Body))
                {
                    samples.Previous = succeeded ? samples.Current : *pose;
                    samples.Current = *pose;
                }
            }
        }

        std::optional<BodyTransform> GetPose(ecs::Entity entity) const
        {
            const auto it = _samples.find(entity);
            if (it == _samples.end()) return std::nullopt;
            const auto& [body, previous, current] = it->second;
            return BodyTransform{
                glm::mix(glm::vec3(previous.Position), glm::vec3(current.Position), _alpha),
                glm::slerp(previous.Rotation, current.Rotation, _alpha)
            };
        }

    private:
        std::unordered_map<ecs::Entity, Samples> _samples;
        f32 _alpha = 0.0f;
    };
}
