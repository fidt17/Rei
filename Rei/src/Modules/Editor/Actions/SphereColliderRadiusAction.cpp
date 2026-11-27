#include "pch.h"
#include "SphereColliderRadiusAction.h"

#include "EditorActionTarget.h"

namespace rei::editor
{
    SphereColliderRadiusAction::SphereColliderRadiusAction(ecs::ComponentRef<physics::SphereCollider> target, const f32 before, const f32 after)
        : _target(std::move(target)), _before(before), _after(after)
    {
    }

    EditorActionReplayResult SphereColliderRadiusAction::Undo() { return Apply(_before); }
    EditorActionReplayResult SphereColliderRadiusAction::Redo() { return Apply(_after); }

    EditorActionReplayResult SphereColliderRadiusAction::Apply(const f32 radius)
    {
        if (!ResolveEditorActionTarget(_target)) return EditorActionReplayResult::TargetMissing;
        auto& sphere = _target.Get();
        sphere.SetBounds(sphere.GetCenter(), radius);
        return EditorActionReplayResult::Applied;
    }
}
