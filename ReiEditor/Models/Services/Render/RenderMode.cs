namespace ReiEditor.Models.Services.Render;

public enum RenderMode
{
    Shaded = 0,
    WireframeLines = 1,
    Depth = 3,
    DirectionalShadowCascades = 9,
    LightingOnly = 10,
    Normals = 12,
    AmbientOcclusion = 13
}