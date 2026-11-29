#include "pch.h"
#include "Gizmos.h"

#include <array>

#include "Common/Profiling/ProfileMarkers.h"
#include "Modules/Editor/Components/SelectedTag.h"
#include "glad/glad.h"
#include "glm/detail/type_quat.hpp"
#include "Modules/EntityManagement/EntityManager.h"
#include "Modules/Render/Material/Material.h"

rei::render::Gizmos::Gizmos(const std::shared_ptr<CameraModule>& cameraModule): _cameraModule(cameraModule)
{
}

void rei::render::Gizmos::Setup()
{
    _gizmosMaterial = GetAssetManager().GetById<Material>(REI_COLOR_MATERIAL_ID);
}

void rei::render::Gizmos::Render(const bool drawSelectedBehaviours)
{
    if (drawSelectedBehaviours)
    {
        REI_PROFILE_SCOPE(profiling::markers::GIZMOS_SELECTED.Id);
        ECS_WORLD(GetInternalWorld());
        const auto selected = FILTER(editor::SelectedTag, BehaviourCollection);
        const auto& entities = GetEntityManager();
        FOR(entity, selected)
        {
            if (!IS_ALIVE(entity) || !HAS(entity, BehaviourCollection)) continue;
            const auto behaviours = GET(entity, BehaviourCollection).SelectedGizmos;
            for (const auto id : behaviours)
            {
                if (!IS_ALIVE(entity)) break;
                if (!entities.HasBehaviour(entity, id)) continue;
                REI_PROFILE_SCOPE(profiling::markers::GIZMO_SELECTION_CALLBACK.Id);
                entities.GetBehaviour(entity, id).OnGizmosSelected();
            }
        }
    }

    for (const auto & action : _drawCommands)
    {
        action(*this);
    }
    _drawCommands.clear();
}

void rei::render::Gizmos::DrawLines(const std::vector<glm::vec3>& vertices, const Color& color) const
{
    if (vertices.empty()) return;
    const auto& shader = _gizmosMaterial->GetShader();
    shader.SetColor("_Color", color);
    shader.SetViewMatrices(_cameraModule->GetProjectionMatrix(), _cameraModule->GetViewMatrix(), glm::mat4(1));
    shader.Use();
    i32 previousArray = 0;
    i32 previousBuffer = 0;
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &previousArray);
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &previousBuffer);
    glBindVertexArray(_lineBatchMesh._vertexArray);
    glBindBuffer(GL_ARRAY_BUFFER, _lineBatchMesh._vertexBuffer);
    glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(glm::vec3), vertices.data(), GL_STREAM_DRAW);
    profiling::RecordDraw(static_cast<u32>(vertices.size()), 0);
    glDrawArrays(GL_LINES, 0, static_cast<i32>(vertices.size()));
    glBindVertexArray(previousArray);
    glBindBuffer(GL_ARRAY_BUFFER, previousBuffer);
}

void rei::render::Gizmos::DrawSelectionLines(const std::vector<glm::vec3>& vertices, const Color& color) const
{
    DrawSelectionLines(vertices, color, 0.2f);
}

void rei::render::Gizmos::DrawSelectionLines(const std::vector<glm::vec3>& vertices, const Color& color, const f32 occludedOpacity) const
{
    if (vertices.empty()) return;
    const auto depthEnabled = glIsEnabled(GL_DEPTH_TEST);
    i32 depthFunction = GL_LESS;
    GLboolean depthWrite = GL_TRUE;
    glGetIntegerv(GL_DEPTH_FUNC, &depthFunction);
    glGetBooleanv(GL_DEPTH_WRITEMASK, &depthWrite);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glDepthFunc(GL_GREATER);
    DrawLines(vertices, Color(color.r, color.g, color.b, color.a * occludedOpacity));
    glDepthFunc(GL_LEQUAL);
    DrawLines(vertices, color);
    glDepthFunc(depthFunction);
    glDepthMask(depthWrite);
    if (!depthEnabled) glDisable(GL_DEPTH_TEST);
}

void rei::render::Gizmos::DrawLine(const math::Vector3& start, const math::Vector3& end, const Color& color, const bool useDepth) const
{
    using glm::vec3;
    using glm::mat4;

    const vec3 direction = vec3(end - start);
    const f32 distance = length(direction) / 1.7320508076;
    const vec3 v1_normalized = normalize(vec3(1, 1, 1));
    const vec3 v2_normalized = normalize(vec3(direction));
    const vec3 rotation_axis = cross(v1_normalized, v2_normalized);
    const f32 dotProduct = dot(v1_normalized, v2_normalized);
    const f32 angle = glm::acos(glm::clamp(dotProduct, -1.0f, 1.0f)); // Clamp to avoid floating point errors with acos
    mat4 rotation = mat4(1.0f);
    if (rotation_axis.x != 0 || rotation_axis.y != 0 || rotation_axis.z != 0)
    {
        rotation = rotate(mat4(1.0f), angle, rotation_axis);
    }

    auto model = mat4(1.0f);
    model = translate(model, vec3(start));
    model = scale(model, vec3(distance, distance, distance));
    model = model * rotation;

    const auto& shader = _gizmosMaterial->GetShader();
    shader.SetColor("_Color", color);
    shader.SetViewMatrices(_cameraModule->GetProjectionMatrix(), _cameraModule->GetViewMatrix(), model);

    if (!useDepth)
    {
        glDisable(GL_DEPTH_TEST);
    }
    else
    {
        glEnable(GL_DEPTH_TEST);
    }

    _lineMesh.Render();

    glEnable(GL_DEPTH_TEST);
}

void rei::render::Gizmos::DrawBox(const glm::mat4& transformation, const Color& color, bool useDepth) const
{
    DrawBox(transformation, color, useDepth, false);
}

void rei::render::Gizmos::DrawBox(const math::Vector3& pos, const math::Vector3& size, const glm::quat& rotation, const Color& color, const bool useDepth) const
{
    DrawBox(GetTransformationMatrix(pos, glm::quat(rotation), size), color, useDepth, false);
}

void rei::render::Gizmos::DrawWireframeBox(const glm::mat4& transformation, const Color& color, bool useDepth) const
{
    DrawBox(transformation, color, useDepth, true);
}

namespace
{
    std::vector<glm::vec3> BuildBoxEdges(const rei::math::Vector3& position, const rei::math::Vector3& size, const glm::quat& rotation)
    {
        const auto halfSize = size / 2.0f;
        const auto matrix = rei::math::GetRotationMatrix(rotation);
        std::array<rei::math::Vector3, 8> corners = {{
            {-halfSize.x, -halfSize.y, +halfSize.z},
            {+halfSize.x, -halfSize.y, +halfSize.z},
            {+halfSize.x, +halfSize.y, +halfSize.z},
            {-halfSize.x, +halfSize.y, +halfSize.z},
            {-halfSize.x, -halfSize.y, -halfSize.z},
            {+halfSize.x, -halfSize.y, -halfSize.z},
            {+halfSize.x, +halfSize.y, -halfSize.z},
            {-halfSize.x, +halfSize.y, -halfSize.z}
        }};
        for (auto& corner : corners) corner = corner.Transform(matrix) + position;

        constexpr std::array<u32, 24> EDGES{0, 1, 1, 2, 2, 3, 3, 0, 4, 5, 5, 6, 6, 7, 7, 4, 0, 4, 1, 5, 2, 6, 3, 7};
        std::vector<glm::vec3> lines;
        lines.reserve(EDGES.size());
        for (const auto corner : EDGES) lines.emplace_back(corners[corner]);
        return lines;
    }
}

void rei::render::Gizmos::DrawWireframeBox(const math::Vector3& pos, const math::Vector3& size, const glm::quat& rotation, const Color& color, const bool useDepth) const
{
    const auto edges = BuildBoxEdges(pos, size, rotation);
    for (size_t i = 0; i < edges.size(); i += 2)
        DrawLine(math::Vector3(edges[i]), math::Vector3(edges[i + 1]), color, useDepth);
}

void rei::render::Gizmos::DrawSelectionBox(const math::Vector3& position, const math::Vector3& size, const glm::quat& rotation, const Color& color) const
{
    DrawSelectionBox(position, size, rotation, color, 0.2f);
}

void rei::render::Gizmos::DrawSelectionBox(const math::Vector3& position, const math::Vector3& size, const glm::quat& rotation,
    const Color& color, const f32 occludedOpacity) const
{
    DrawSelectionLines(BuildBoxEdges(position, size, rotation), color, occludedOpacity);
}

void rei::render::Gizmos::DrawCircle(const math::Vector3& center, const math::Vector3& forward, const math::Vector3& up, const f32 radius, const Color& color,
                                     i32 segments, const bool useDepth)
{
    using math::Vector3;

    segments = std::max(segments, 4);

    auto model = glm::mat4(1);
    model = translate(model, glm::vec3(center));
    model = model * math::GetRotationMatrix(LookAt(forward, up));
    model = scale(model, {radius, radius, radius});

    const auto& shader = _gizmosMaterial->GetShader();
    shader.SetColor("_Color", color);
    shader.SetViewMatrices(_cameraModule->GetProjectionMatrix(), _cameraModule->GetViewMatrix(), model);

    if (!useDepth)
    {
        glDisable(GL_DEPTH_TEST);
    }
    else
    {
        glEnable(GL_DEPTH_TEST);
    }

    if (!_circles.contains(segments))
    {
        _circles.emplace(segments, std::make_unique<CircleVertexData>(segments));
    }
    _circles[segments]->Render();

    glEnable(GL_DEPTH_TEST);
}

void rei::render::Gizmos::DrawWireSphere(const math::Vector3& center, const f32 radius, const Color& color, i32 segments, const bool useDepth)
{
    using math::Vector3;

    segments = std::max(segments, 4);

    for (i32 i = 0; i <= segments; i++)
    {
        const f32 angle = PI * i / segments;
        const f32 circleRadius = radius * sin(angle);
        const f32 offset = radius * cos(angle);

        Vector3 circleCenter = {center.x, center.y + offset, center.z};
        DrawCircle(circleCenter, Vector3::Up(), Vector3::Right(), circleRadius, color, 2 * segments * (circleRadius / radius), useDepth);
    }

    for (i32 i = 0; i <= segments; i++)
    {
        const f32 angle = PI * i / segments;
        const f32 circleRadius = radius * sin(angle);
        const f32 offset = radius * cos(angle);

        Vector3 circleCenter = {center.x, center.y, center.z + offset};
        DrawCircle(circleCenter, Vector3::Forward(), Vector3::Up(), circleRadius, color, 2 * segments * (circleRadius / radius), useDepth);
    }
}

void rei::render::Gizmos::EnqueueDrawCommand(const std::function<void(Gizmos& g)>& f)
{
    _drawCommands.push_back(f);
}

void rei::render::Gizmos::DrawBox(const glm::mat4& transformation, const Color& color, const bool useDepth, const bool wireframe) const
{
    if (wireframe)
    {
        glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
    }
    if (!useDepth)
    {
        glDisable(GL_DEPTH_TEST);
    }
    else
    {
        glEnable(GL_DEPTH_TEST);
    }

    const auto& shader = _gizmosMaterial->GetShader();
    shader.SetColor("_Color", color);
    shader.SetViewMatrices(_cameraModule->GetProjectionMatrix(), _cameraModule->GetViewMatrix(), transformation);

    _cubeMesh.Render();

    glEnable(GL_DEPTH_TEST);
    if (wireframe)
    {
        glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    }
}
