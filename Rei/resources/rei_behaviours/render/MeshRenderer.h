#pragma once
#include "Modules/Render/Material/Material.h"
#include "Modules/Render/Model/Model.h"

namespace rei::render
{
    class MeshRenderer : public Behaviour
    {
        BEHAVIOUR_BODY(MeshRenderer)
    private:
        SERIALIZE assets::AssetRef<Model> _model;
        SERIALIZE assets::AssetRef<Material> _material = assets::AssetRef<Material>("rei_simple_lit.mat");

    public:
        REI_API void AfterREI_SET() override;

        REI_API void Init() override;

        void Render() const;
        void Render(const Material& material) const;

        REI_API void SetModel(const assets::AssetRef<Model>& model);
        REI_API void SetSharedMaterial(const assets::AssetRef<Material>& material);
        REI_API void ResetMaterialInstance();

        REI_API assets::AssetRef<Model>& GetModel();
        REI_API assets::AssetRef<Material> GetSharedMaterial() const;
        REI_API assets::AssetRef<Material> GetMaterial();
        REI_API const Material& GetRenderMaterial() const;

    private:
        void ConfigureSelectionCollider() const;
        std::string _loadedModelId{};
        assets::AssetRef<Material> _materialInstance;
        std::string _instanceSourceId;
    };
}

EXPORT_COMPONENT(rei::render::MeshRenderer)
