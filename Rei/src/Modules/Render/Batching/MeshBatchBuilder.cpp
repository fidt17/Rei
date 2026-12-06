#include "pch.h"
#include "MeshBatchBuilder.h"

void rei::render::MeshBatchBuilder::Clear()
{
    _count = 0;
    _indices.clear();
}

size_t rei::render::MeshBatchBuilder::Add(const Mesh& mesh, const glm::mat4& transform)
{
    const auto [entry, inserted] = _indices.try_emplace(&mesh, _count);
    if (inserted)
    {
        if (_count == _groups.size()) _groups.push_back({&mesh, transform, {}});
        else
        {
            auto& group = _groups[_count];
            group.Geometry = &mesh;
            group.First = transform;
            group.Instances.clear();
        }
        ++_count;
        return 0;
    }

    auto& group = _groups[entry->second];
    if (group.Instances.empty()) group.Instances.push_back(group.First);
    group.Instances.push_back(transform);
    return group.Instances.size() - 1;
}

rei::render::MeshDrawBatch rei::render::MeshBatchBuilder::Get(const size_t index) const
{
    const auto& group = _groups[index];
    if (group.Instances.empty()) return {*group.Geometry, {&group.First, 1}};
    return {*group.Geometry, group.Instances};
}
