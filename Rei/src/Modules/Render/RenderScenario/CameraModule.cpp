#include "pch.h"
#include "CameraModule.h"
#include "Modules/Render/RenderTransform.h"

void rei::render::CameraModule::OnBeforeRender()
{
    _projectionMatrix = _camera.Get().GetProjectionMatrix();
    _viewMatrix = _camera.Get().GetViewMatrix();
    if (const auto offset = GetRenderOffset(_camera.Get().GetTransform())) _viewMatrix *= glm::inverse(*offset);
    _camera.Get().GetOutputSize(_outputWidth, _outputHeight);
}

const glm::mat4& rei::render::CameraModule::GetProjectionMatrix() const
{
    return _projectionMatrix;
}

const glm::mat4& rei::render::CameraModule::GetViewMatrix() const
{
    return _viewMatrix;
}

i32 rei::render::CameraModule::GetWidth() const
{
    return _outputWidth;
}

i32 rei::render::CameraModule::GetHeight() const
{
    return _outputHeight;
}

rei::render::Color rei::render::CameraModule::GetBackgroundColor() const
{
    return _camera.Get().GetBackgroundColor();
}

void rei::render::CameraModule::SetCamera(const ecs::ComponentRef<Camera>& camera)
{
    _camera = camera;
}

rei::ecs::ComponentRef<rei::render::Camera>& rei::render::CameraModule::GetCamera()
{
    return _camera;
}
