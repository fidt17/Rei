#pragma once

#include "BodyShape.h"

namespace rei::physics
{
    bool IsValidBodyShape(const BodyShape& shape, u32 layerCount);
}
