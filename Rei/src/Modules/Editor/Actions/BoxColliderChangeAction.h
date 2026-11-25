#pragma once

#include "Ecs/ComponentRef.h"
#include "IEditorAction.h"
#include "rei_behaviours/physics/BoxCollider.h"

namespace rei::editor
{
    class BoxColliderChangeAction final : public IEditorAction
    {
    public:
        struct Bounds
        {
            math::Vector3 Center;
            math::Vector3 Size;
        };

        BoxColliderChangeAction(ecs::ComponentRef<physics::BoxCollider> target, Bounds before, Bounds after);
        EditorActionReplayResult Undo() override;
        EditorActionReplayResult Redo() override;

    private:
        EditorActionReplayResult Apply(const Bounds& bounds);

        ecs::ComponentRef<physics::BoxCollider> _target;
        Bounds _before;
        Bounds _after;
    };
}
