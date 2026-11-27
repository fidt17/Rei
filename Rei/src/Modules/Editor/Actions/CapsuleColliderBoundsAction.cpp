#include "pch.h"
#include "CapsuleColliderBoundsAction.h"

#include "EditorActionTarget.h"

namespace rei::editor
{
    CapsuleColliderBoundsAction::CapsuleColliderBoundsAction(ecs::ComponentRef<physics::CapsuleCollider> target, const Bounds before, const Bounds after)
        : _target(std::move(target)), _before(before), _after(after)
    {
    }

    EditorActionReplayResult CapsuleColliderBoundsAction::Undo() { return Apply(_before); }
    EditorActionReplayResult CapsuleColliderBoundsAction::Redo() { return Apply(_after); }

    EditorActionReplayResult CapsuleColliderBoundsAction::Apply(const Bounds& bounds)
    {
        if (!ResolveEditorActionTarget(_target)) return EditorActionReplayResult::TargetMissing;
        auto& capsule = _target.Get();
        capsule.SetBounds(capsule.GetCenter(), bounds.Radius, bounds.Height);
        return EditorActionReplayResult::Applied;
    }
}
