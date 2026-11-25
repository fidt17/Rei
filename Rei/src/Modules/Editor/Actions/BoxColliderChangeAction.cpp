#include "pch.h"
#include "BoxColliderChangeAction.h"

#include "EditorActionTarget.h"

namespace rei::editor
{
    BoxColliderChangeAction::BoxColliderChangeAction(ecs::ComponentRef<physics::BoxCollider> target, const Bounds before, const Bounds after) :
        _target(std::move(target)), _before(before), _after(after)
    {
    }

    EditorActionReplayResult BoxColliderChangeAction::Undo() { return Apply(_before); }
    EditorActionReplayResult BoxColliderChangeAction::Redo() { return Apply(_after); }

    EditorActionReplayResult BoxColliderChangeAction::Apply(const Bounds& bounds)
    {
        if (!ResolveEditorActionTarget(_target)) return EditorActionReplayResult::TargetMissing;
        _target.Get().SetBounds(bounds.Center, bounds.Size);
        return EditorActionReplayResult::Applied;
    }
}
