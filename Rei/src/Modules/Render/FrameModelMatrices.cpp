#include "pch.h"
#include "FrameModelMatrices.h"

#include "RenderTransform.h"
#include "rei_behaviours/transformation/Transform.h"

glm::mat4 rei::render::FrameModelMatrices::Get(const Transform& transform)
{
    if (!_active) return GetRenderModelMatrix(transform);

    const auto entity = transform.GetEntity();
    if (entity.Id < 0) return GetRenderModelMatrix(transform);

    const auto index = static_cast<size_t>(entity.Id);
    if (index >= _entries.size()) _entries.resize(index + 1);

    auto& entry = _entries[index];
    if (entry.Frame != _frame || entry.Generation != entity.Generation)
    {
        entry = {GetRenderModelMatrix(transform), _frame, entity.Generation};
    }
    return entry.Matrix;
}
