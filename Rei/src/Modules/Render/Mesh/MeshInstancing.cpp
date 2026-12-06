#include "pch.h"
#include "Mesh.h"

#include "Common/Profiling/ProfileMarkers.h"
#include "glad/glad.h"
#include "glm/mat4x4.hpp"

namespace
{
    constexpr u32 FIRST_MATRIX_COLUMN = 3;

    void SetInstanceMatrixOffset(const size_t offset)
    {
        for (u32 column = 0; column < 4; ++column)
        {
            glVertexAttribPointer(FIRST_MATRIX_COLUMN + column, 4, GL_FLOAT, GL_FALSE, sizeof(glm::mat4),
                reinterpret_cast<const void*>(offset + column * sizeof(glm::vec4)));
        }
    }
}

void rei::render::Mesh::InitializeInstancing() const
{
    glGenVertexArrays(1, &_instanceVao);
    glGenBuffers(1, &_instanceBuffer);
    glBindVertexArray(_instanceVao);
    glBindBuffer(GL_ARRAY_BUFFER, VBO);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, EBO);
    ConfigureVertexAttributes();
    for (u32 column = 0; column < 4; ++column)
    {
        glEnableVertexAttribArray(FIRST_MATRIX_COLUMN + column);
        glVertexAttribDivisor(FIRST_MATRIX_COLUMN + column, 1);
    }
    glBindVertexArray(0);
}

void rei::render::Mesh::UploadInstances(const std::span<const glm::mat4> transforms) const
{
    REI_PROFILE_SCOPE(profiling::markers::MESH_INSTANCE_UPLOAD.Id);
    if (_instanceVao == 0) InitializeInstancing();
    glBindBuffer(GL_ARRAY_BUFFER, _instanceBuffer);
    glBufferData(GL_ARRAY_BUFFER, transforms.size_bytes(), transforms.data(), GL_STREAM_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void rei::render::Mesh::RenderUploadedInstances(const size_t first, const size_t count) const
{
    REI_PROFILE_SCOPE(profiling::markers::MESH_SUBMIT.Id);
    glBindVertexArray(_instanceVao);
    glBindBuffer(GL_ARRAY_BUFFER, _instanceBuffer);
    SetInstanceMatrixOffset(first * sizeof(glm::mat4));
    glDrawElementsInstanced(GL_TRIANGLES, static_cast<GLsizei>(Indices.size()), GL_UNSIGNED_INT, nullptr, static_cast<GLsizei>(count));
    profiling::RecordDraw(Indices.size() * count, (Indices.size() / 3) * count);
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}
