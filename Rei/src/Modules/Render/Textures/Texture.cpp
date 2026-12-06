#include "pch.h"
#include "Common/Profiling/ProfileMarkers.h"
#include "Texture.h"

#include "glad/glad.h"
#include <utility>

rei::render::Texture::Texture(resources::BinaryReader& reader)
{
    _width = reader.GetI32();
    _height = reader.GetI32();
    _format = reader.GetI32();
    // Sized RGB/RGBA formats explicitly mark linear data; legacy RGB/RGBA packs contain sRGB colors.
    if (_format == GL_RGB8 || _format == GL_RGBA8) _colorSpace = TextureColorSpace::Linear;

    _rawData = reader.GetVector<u8>();
}

rei::render::Texture::Texture(const i32 width, const i32 height, const i32 format, std::vector<u8> rawData, const TextureColorSpace colorSpace)
    : _width(width),
      _height(height),
      _format(format),
      _colorSpace(colorSpace),
      _rawData(std::move(rawData))
{
}

rei::render::Texture::Texture(Texture&& other) noexcept
    : _id(std::exchange(other._id, 0)),
      _width(other._width),
      _height(other._height),
      _format(other._format),
      _colorSpace(other._colorSpace),
      _rawData(std::move(other._rawData)),
      _textureTag(std::move(other._textureTag)),
      _type(other._type),
      _opaque(other._opaque)
{
}

rei::render::Texture& rei::render::Texture::operator=(Texture&& other) noexcept
{
    if (this == &other) return *this;
    ReleaseTexture();
    _id = std::exchange(other._id, 0);
    _width = other._width;
    _height = other._height;
    _format = other._format;
    _colorSpace = other._colorSpace;
    _rawData = std::move(other._rawData);
    _textureTag = std::move(other._textureTag);
    _type = other._type;
    _opaque = other._opaque;
    return *this;
}

rei::render::Texture::~Texture()
{
    ReleaseTexture();
}

void rei::render::Texture::ReleaseTexture()
{
    if (_id == 0) return;
    glDeleteTextures(1, &_id);
    _id = 0;
}

void rei::render::Texture::PostLoad()
{
    if (_id != 0) return;

    glGenTextures(1, &_id);
    glBindTexture(GL_TEXTURE_2D, _id);

    const auto format = _format == GL_RGB8 ? GL_RGB : _format == GL_RGBA8 ? GL_RGBA : _format;
    const auto internalFormat = format == GL_RGB ? (_colorSpace == TextureColorSpace::Srgb ? GL_SRGB8 : GL_RGB8)
        : format == GL_RGBA ? (_colorSpace == TextureColorSpace::Srgb ? GL_SRGB8_ALPHA8 : GL_RGBA8) : format;
    i32 unpackAlignment = 0;
    glGetIntegerv(GL_UNPACK_ALIGNMENT, &unpackAlignment);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, internalFormat, _width, _height, 0, format, GL_UNSIGNED_BYTE, _rawData.data());
    glPixelStorei(GL_UNPACK_ALIGNMENT, unpackAlignment);
    glGenerateMipmap(GL_TEXTURE_2D);

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    _opaque = format == GL_RGB;
    if (format == GL_RGBA && !_rawData.empty())
    {
        _opaque = true;
        for (size_t alpha = 3; alpha < _rawData.size(); alpha += 4)
        {
            if (_rawData[alpha] == 255) continue;
            _opaque = false;
            break;
        }
    }
    _rawData.clear();
    _rawData.shrink_to_fit();
}

void rei::render::Texture::Use(const i32 idx) const
{
    profiling::Count(profiling::markers::TEXTURES.Id);
    glActiveTexture(GL_TEXTURE0 + idx);
    glBindTexture(GL_TEXTURE_2D, _id);
}

u32 rei::render::Texture::GetId() const
{
    return _id;
}

i32 rei::render::Texture::GetWidth() const
{
    return _width;
}

i32 rei::render::Texture::GetHeight() const
{
    return _height;
}

rei::render::TextureType rei::render::Texture::GetType() const
{
    return _type;
}

void rei::render::Texture::SetType(const TextureType type)
{
    _type = type;
}

std::string rei::render::Texture::GetTag() const
{
    return _textureTag;
}
