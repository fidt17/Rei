#pragma once
#include "Face.h"
#include "MeshBVHNode.h"
#include "Vertex.h"
#include "glm/mat4x4.hpp"
#include <span>

namespace rei::render
{
    class Mesh
    {
    public:
        std::string Name;
        std::vector<Vertex> Vertices;
        std::vector<u32> Indices;

        u32 VAO, VBO, EBO;

        MeshBVHNode BVHRoot;

        REI_API Mesh() = default;
        Mesh(resources::BinaryReader& reader);
        Mesh(std::string name, const std::vector<Vertex>& vertices, const std::vector<u32>& indices);

        Face GetFace(u32 triangle) const;

        REI_API void PostLoad();
        REI_API void Dispose() const;

        REI_API void Render() const;
        void UploadInstances(std::span<const glm::mat4> transforms) const;
        void RenderUploadedInstances(size_t first, size_t count) const;

    private:
        static void ConfigureVertexAttributes();
        void InitializeInstancing() const;

        mutable u32 _instanceVao = 0;
        mutable u32 _instanceBuffer = 0;
        bool _didSetupBvh = false;
        bool _didSetupOpenGlObjects = false;

        void ValidateGeometry() const;
        void SetupOpenGlObjects();
        void SetupBVH();
    };
}
