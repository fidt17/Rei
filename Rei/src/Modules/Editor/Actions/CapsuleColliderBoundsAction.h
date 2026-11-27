#pragma once

#include "Ecs/ComponentRef.h"
#include "IEditorAction.h"
#include "rei_behaviours/physics/CapsuleCollider.h"

namespace rei::editor
{
    class CapsuleColliderBoundsAction final : public IEditorAction
    {
    public:
        struct Bounds
        {
            f32 Radius;
            f32 Height;

            bool operator==(const Bounds&) const = default;
        };

        CapsuleColliderBoundsAction(ecs::ComponentRef<physics::CapsuleCollider> target, Bounds before, Bounds after);
        EditorActionReplayResult Undo() override;
        EditorActionReplayResult Redo() override;

    private:
        EditorActionReplayResult Apply(const Bounds& bounds);

        ecs::ComponentRef<physics::CapsuleCollider> _target;
        Bounds _before;
        Bounds _after;
    };
}
