#pragma once

namespace rei::editor
{
    enum TransformationMode
    {
        Movement = 0,
        Scale = 1,
        Rotation = 2,
        RectTransform = 3,
        EditBoxCollider = 4,
        EditSphereCollider = 5,
        EditCapsuleCollider = 6
    };

    constexpr bool IsColliderEditMode(const TransformationMode mode)
    {
        return mode == EditBoxCollider || mode == EditSphereCollider || mode == EditCapsuleCollider;
    }
}
