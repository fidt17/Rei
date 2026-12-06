#pragma once

#include <vector>

namespace rei::render
{
    enum class TextureColorSpace
    {
        Srgb,
        Linear
    };

    enum TextureType
    {
        Diffuse,
        Specular,
        Normal,
        Height
    };
    
    class Texture
    {
    public:
        REI_API explicit Texture(resources::BinaryReader& reader);
        REI_API Texture(i32 width, i32 height, i32 format, std::vector<u8> rawData, TextureColorSpace colorSpace = TextureColorSpace::Srgb);
        Texture(const Texture&) = delete;
        Texture& operator=(const Texture&) = delete;
        REI_API Texture(Texture&& other) noexcept;
        REI_API Texture& operator=(Texture&& other) noexcept;
        REI_API ~Texture();

        REI_API void PostLoad();

        REI_API void Use(i32 idx = 0) const;

        REI_API u32 GetId() const;
        REI_API i32 GetWidth() const;
        REI_API i32 GetHeight() const;
        bool IsOpaque() const { return _opaque; }
        
        REI_API TextureType GetType() const;
        REI_API void SetType(TextureType type);

        REI_API std::string GetTag() const;

    private:
        void ReleaseTexture();

        u32 _id = 0;
        i32 _width = 0;
        i32 _height = 0;
        i32 _format = 0;
        TextureColorSpace _colorSpace = TextureColorSpace::Srgb;
        std::vector<u8> _rawData{};
        std::string _textureTag;
        TextureType _type = Diffuse;
        bool _opaque = false;
    };
}
