#include "pch.h"
#include "BoxCollider.h"

namespace rei::physics
{
    const math::Vector3& BoxCollider::GetSize() const
    {
        return _size;
    }
}
