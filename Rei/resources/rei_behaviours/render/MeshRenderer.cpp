#include "pch.h"
#include "MeshRenderer.h"

#include "Engine/Engine.h"
#include "Modules/Editor/RendererSelectionColliderUtility.h"

namespace rei::render
{
    void MeshRenderer::ConfigureSelectionCollider() const
    {
        editor::renderer_selection::Configure(GetEntity(), _model);
    }

    void MeshRenderer::AfterREI_SET()
    {
        if (_instanceSourceId != _material.Id) ResetMaterialInstance();

        if (_loadedModelId != _model.Id)
        {
            if (GetEngine().IsEditor())
            {
                ConfigureSelectionCollider();
            }
        }
        
        _loadedModelId = _model.Id;
    }

    void MeshRenderer::Init()
    {
        if (GetEngine().IsEditor())
        {
            ConfigureSelectionCollider();
        }
    }

    void MeshRenderer::Render() const
    {
        if (!_model.IsLoaded()) return;
        Render(GetRenderMaterial());
    }

    void MeshRenderer::Render(const Material& material) const
    {
        if (!_model.IsLoaded()) return;
        material.Use();

        for (const auto& mesh : _model->GetMeshes())
        {
            mesh.Render();
        }
    }

    void MeshRenderer::SetModel(const assets::AssetRef<Model>& model)
    {
        _model = model;

        if (GetEngine().IsEditor())
        {
            ConfigureSelectionCollider();
        }
    }

    void MeshRenderer::SetSharedMaterial(const assets::AssetRef<Material>& material)
    {
        if (_material.Id != material.Id) ResetMaterialInstance();
        _material = material;
    }

    void MeshRenderer::ResetMaterialInstance()
    {
        _materialInstance = {};
        _instanceSourceId.clear();
    }

    assets::AssetRef<Model>& MeshRenderer::GetModel()
    {
        return _model;
    }

    assets::AssetRef<Material> MeshRenderer::GetSharedMaterial() const
    {
        return _material;
    }

    assets::AssetRef<Material> MeshRenderer::GetMaterial()
    {
        if (_materialInstance.IsLoaded()) return _materialInstance;
        if (!_material.IsLoaded()) return {};
        _materialInstance = Material::CreateInstanceFrom(*_material.Get());
        _instanceSourceId = _material.Id;
        return _materialInstance;
    }

    const Material& MeshRenderer::GetRenderMaterial() const
    {
        if (_materialInstance.IsLoaded()) return *_materialInstance.Get();
        if (_material.IsLoaded()) return *_material.Get();

        static assets::AssetRef<Material> fallbackMaterial = GetAssetManager().GetById<Material>(REI_ERROR_MATERIAL_ID);
        return *fallbackMaterial.Get();
    }
}
