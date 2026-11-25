#pragma once

namespace rei
{
    struct TransformChangedTag
    {
        bool FromPhysics = false;
    };
}

EXPORT_COMPONENT(rei::TransformChangedTag)
