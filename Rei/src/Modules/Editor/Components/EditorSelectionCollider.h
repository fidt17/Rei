#pragma once
#include "Modules/Input/Pointer/Colliders/PointerCollider.h"

namespace rei::editor
{
    struct EditorSelectionCollider
    {
        std::shared_ptr<physics::PointerCollider> Collider;
    };
}

EXPORT_COMPONENT(rei::editor::EditorSelectionCollider)
