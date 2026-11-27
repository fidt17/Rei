#pragma once

#include "Ecs/ComponentRef.h"
#include "IEditorAction.h"
#include "rei_behaviours/physics/SphereCollider.h"

namespace rei::editor
{
    class SphereColliderRadiusAction final : public IEditorAction
    {
    public:
        SphereColliderRadiusAction(ecs::ComponentRef<physics::SphereCollider> target, f32 before, f32 after);
        EditorActionReplayResult Undo() override;
        EditorActionReplayResult Redo() override;

    private:
        EditorActionReplayResult Apply(f32 radius);

        ecs::ComponentRef<physics::SphereCollider> _target;
        f32 _before;
        f32 _after;
    };
}
