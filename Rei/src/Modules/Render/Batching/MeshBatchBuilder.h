#pragma once

#include "MeshDrawBatch.h"
#include <unordered_map>
#include <vector>

namespace rei::render
{
    class MeshBatchBuilder
    {
    public:
        void Clear();
        size_t Add(const Mesh& mesh, const glm::mat4& transform);
        size_t Size() const { return _count; }
        MeshDrawBatch Get(size_t index) const;

    private:
        struct Group
        {
            const Mesh* Geometry;
            glm::mat4 First;
            std::vector<glm::mat4> Instances;
        };

        size_t _count = 0;
        std::vector<Group> _groups;
        std::unordered_map<const Mesh*, size_t> _indices;
    };
}
