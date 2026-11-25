#pragma once

#include "Common/Math/Vector3.h"
#include "Modules/Behaviour/Behaviour.h"

namespace rei::physics
{
    class BoxCollider : public Behaviour
    {
        REQUIRE_COMPONENT(Transform)
        BEHAVIOUR_BODY(BoxCollider)

        SERIALIZE math::Vector3 _size = math::Vector3(1.0f, 1.0f, 1.0f);
        SERIALIZE math::Vector3 _center = math::Vector3(0.0f, 0.0f, 0.0f);

    public:
        REI_API const math::Vector3& GetSize() const;
        REI_API const math::Vector3& GetCenter() const;
        REI_API bool SetBounds(const math::Vector3& center, const math::Vector3& size);
        REI_API void Init() override;
        REI_API void OnGizmosSelected() override;
        REI_API void AfterREI_SET() override;
        REI_API void Enable() override;
        REI_API void Disable() override;

    private:
        void MarkChanged() const;
    };
}

EXPORT_COMPONENT(rei::physics::BoxCollider)
