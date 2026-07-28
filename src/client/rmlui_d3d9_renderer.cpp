#include "rmlui_d3d9_renderer.hpp"

#include "client_log.hpp"

#include <RmlUi/Core/Core.h>
#include <RmlUi/Core/FileInterface.h>

#include <algorithm>
#include <cstring>
#include <limits>
#include <new>
#include <sstream>

namespace omp_plus::client
{
namespace
{
#pragma pack(push, 1)
struct TargaHeader
{
    std::uint8_t idLength;
    std::uint8_t colourMapType;
    std::uint8_t dataType;
    std::uint16_t colourMapOrigin;
    std::uint16_t colourMapLength;
    std::uint8_t colourMapDepth;
    std::uint16_t xOrigin;
    std::uint16_t yOrigin;
    std::uint16_t width;
    std::uint16_t height;
    std::uint8_t bitsPerPixel;
    std::uint8_t imageDescriptor;
};
#pragma pack(pop)

std::uint8_t premultiply(std::uint8_t colour, std::uint8_t alpha)
{
    return static_cast<std::uint8_t>((static_cast<unsigned>(colour) * alpha) / 255U);
}
} // namespace

struct RmlUiD3D9Renderer::Geometry
{
    Rml::Span<const Rml::Vertex> vertices;
    Rml::Span<const int> indices;
};

RmlUiD3D9Renderer::~RmlUiD3D9Renderer()
{
    for (IDirect3DTexture9* texture : textures_)
        texture->Release();
}

void RmlUiD3D9Renderer::setDevice(IDirect3DDevice9& device)
{
    device_ = &device;
}

bool RmlUiD3D9Renderer::beginFrame(std::uint32_t width, std::uint32_t height)
{
    if (!device_ || width == 0 || height == 0)
        return false;

    width_ = width;
    height_ = height;

    D3DVIEWPORT9 inheritedViewport{};
    const HRESULT inheritedResult = device_->GetViewport(&inheritedViewport);
    const D3DVIEWPORT9 viewport{.X = 0,
                               .Y = 0,
                               .Width = width,
                               .Height = height,
                               .MinZ = 0.0F,
                               .MaxZ = 1.0F};
    const HRESULT viewportResult = device_->SetViewport(&viewport);
    D3DVIEWPORT9 appliedViewport{};
    const HRESULT appliedResult = device_->GetViewport(&appliedViewport);
    if (!viewportLogged_.exchange(true))
    {
        std::ostringstream message;
        message << "RmlUi D3D9 viewport: inherited=" << inheritedViewport.X << ','
                << inheritedViewport.Y << ' ' << inheritedViewport.Width << 'x'
                << inheritedViewport.Height << " hr=" << std::hex << inheritedResult
                << " requested=" << width << 'x' << height << " hr=" << viewportResult
                << " applied=" << std::dec << appliedViewport.X << ',' << appliedViewport.Y
                << ' ' << appliedViewport.Width << 'x' << appliedViewport.Height
                << " hr=" << std::hex << appliedResult << '.';
        ClientLog::instance().write(message.str());
    }
    static_cast<void>(device_->SetVertexShader(nullptr));
    static_cast<void>(device_->SetPixelShader(nullptr));
    static_cast<void>(device_->SetFVF(kVertexFormat));
    static_cast<void>(device_->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE));
    static_cast<void>(device_->SetRenderState(D3DRS_LIGHTING, FALSE));
    static_cast<void>(device_->SetRenderState(D3DRS_ZENABLE, FALSE));
    static_cast<void>(device_->SetRenderState(D3DRS_ZWRITEENABLE, FALSE));
    static_cast<void>(device_->SetRenderState(D3DRS_FOGENABLE, FALSE));
    static_cast<void>(device_->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE));
    static_cast<void>(device_->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE));
    static_cast<void>(device_->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE));
    static_cast<void>(device_->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA));
    static_cast<void>(device_->SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD));
    static_cast<void>(device_->SetRenderState(D3DRS_SEPARATEALPHABLENDENABLE, FALSE));
    static_cast<void>(device_->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE));
    static_cast<void>(device_->SetRenderState(
        D3DRS_COLORWRITEENABLE, D3DCOLORWRITEENABLE_RED | D3DCOLORWRITEENABLE_GREEN |
                                    D3DCOLORWRITEENABLE_BLUE | D3DCOLORWRITEENABLE_ALPHA));
    static_cast<void>(device_->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE));
    static_cast<void>(device_->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE));
    static_cast<void>(device_->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR));
    static_cast<void>(device_->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR));
    static_cast<void>(device_->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_NONE));
    static_cast<void>(device_->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP));
    static_cast<void>(device_->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP));
    return true;
}

void RmlUiD3D9Renderer::endFrame() {}

Rml::CompiledGeometryHandle
RmlUiD3D9Renderer::CompileGeometry(Rml::Span<const Rml::Vertex> vertices,
                                   Rml::Span<const int> indices)
{
    auto* geometry = new (std::nothrow) Geometry{vertices, indices};
    return reinterpret_cast<Rml::CompiledGeometryHandle>(geometry);
}

void RmlUiD3D9Renderer::RenderGeometry(Rml::CompiledGeometryHandle handle,
                                       Rml::Vector2f translation, Rml::TextureHandle texture)
{
    const auto* geometry = reinterpret_cast<const Geometry*>(handle);
    if (!device_ || !geometry || geometry->vertices.empty() || geometry->indices.empty() ||
        geometry->indices.size() % 3 != 0 ||
        geometry->vertices.size() > std::numeric_limits<UINT>::max())
    {
        return;
    }

    vertices_.resize(geometry->vertices.size());
    for (std::size_t index = 0; index < geometry->vertices.size(); ++index)
    {
        const Rml::Vertex& source = geometry->vertices[index];
        vertices_[index] = {
            .x = source.position.x + translation.x,
            .y = source.position.y + translation.y,
            .z = 0.0F,
            .rhw = 1.0F,
            .colour = D3DCOLOR_ARGB(source.colour.alpha, source.colour.red, source.colour.green,
                                    source.colour.blue),
            .u = source.tex_coord.x,
            .v = source.tex_coord.y,
        };
    }

    configureTexture(texture);
    const UINT primitiveCount = static_cast<UINT>(geometry->indices.size() / 3);
    const HRESULT result = device_->DrawIndexedPrimitiveUP(
        D3DPT_TRIANGLELIST, 0, static_cast<UINT>(vertices_.size()), primitiveCount,
        geometry->indices.data(), D3DFMT_INDEX32, vertices_.data(), sizeof(Vertex));
    if (SUCCEEDED(result))
        drawCalls_.fetch_add(1);
}

void RmlUiD3D9Renderer::ReleaseGeometry(Rml::CompiledGeometryHandle geometry)
{
    delete reinterpret_cast<Geometry*>(geometry);
}

Rml::TextureHandle RmlUiD3D9Renderer::LoadTexture(Rml::Vector2i& dimensions,
                                                  const Rml::String& source)
{
    Rml::FileInterface* files = Rml::GetFileInterface();
    if (!files)
        return {};

    Rml::String encoded;
    if (!files->LoadFile(source, encoded) || encoded.size() < sizeof(TargaHeader))
        return {};

    TargaHeader header{};
    std::memcpy(&header, encoded.data(), sizeof(header));
    const std::size_t channels = header.bitsPerPixel / 8U;
    const std::size_t pixelOffset = sizeof(header) + header.idLength;
    const std::size_t pixelCount =
        static_cast<std::size_t>(header.width) * static_cast<std::size_t>(header.height);
    if (header.colourMapType != 0 || header.dataType != 2 || header.width == 0 ||
        header.height == 0 || (channels != 3 && channels != 4) ||
        pixelCount > std::numeric_limits<std::size_t>::max() / 4U || pixelOffset > encoded.size() ||
        pixelCount > (encoded.size() - pixelOffset) / channels)
    {
        return {};
    }

    std::vector<Rml::byte> pixels(pixelCount * 4U);
    const auto* input = reinterpret_cast<const std::uint8_t*>(encoded.data() + pixelOffset);
    const bool topOrigin = (header.imageDescriptor & 0x20U) != 0;
    for (std::size_t y = 0; y < header.height; ++y)
    {
        const std::size_t sourceY = topOrigin ? y : header.height - 1U - y;
        for (std::size_t x = 0; x < header.width; ++x)
        {
            const std::size_t sourceIndex = (sourceY * header.width + x) * channels;
            const std::size_t destinationIndex = (y * header.width + x) * 4U;
            const std::uint8_t alpha = channels == 4 ? input[sourceIndex + 3] : 255;
            pixels[destinationIndex] = premultiply(input[sourceIndex + 2], alpha);
            pixels[destinationIndex + 1] = premultiply(input[sourceIndex + 1], alpha);
            pixels[destinationIndex + 2] = premultiply(input[sourceIndex], alpha);
            pixels[destinationIndex + 3] = alpha;
        }
    }

    dimensions = {header.width, header.height};
    return createTexture(pixels, dimensions);
}

Rml::TextureHandle RmlUiD3D9Renderer::GenerateTexture(Rml::Span<const Rml::byte> source,
                                                      Rml::Vector2i dimensions)
{
    return createTexture(source, dimensions);
}

void RmlUiD3D9Renderer::ReleaseTexture(Rml::TextureHandle texture)
{
    auto* resource = reinterpret_cast<IDirect3DTexture9*>(texture);
    if (!resource)
        return;

    const auto found = textures_.find(resource);
    if (found != textures_.end())
    {
        resource->Release();
        textures_.erase(found);
    }
}

void RmlUiD3D9Renderer::EnableScissorRegion(bool enable)
{
    if (device_)
        static_cast<void>(device_->SetRenderState(D3DRS_SCISSORTESTENABLE, enable));
}

void RmlUiD3D9Renderer::SetScissorRegion(Rml::Rectanglei region)
{
    if (!device_)
        return;

    if (!scissorLogged_.exchange(true))
    {
        std::ostringstream message;
        message << "RmlUi D3D9 first scissor: " << region.Left() << ',' << region.Top()
                << " to " << region.Right() << ',' << region.Bottom()
                << " backbuffer=" << width_ << 'x' << height_ << '.';
        ClientLog::instance().write(message.str());
    }
    RECT rectangle{.left = region.Left(),
                   .top = region.Top(),
                   .right = region.Right(),
                   .bottom = region.Bottom()};
    static_cast<void>(device_->SetScissorRect(&rectangle));
}

std::uint64_t RmlUiD3D9Renderer::drawCalls() const
{
    return drawCalls_.load();
}

Rml::TextureHandle RmlUiD3D9Renderer::createTexture(Rml::Span<const Rml::byte> source,
                                                    Rml::Vector2i dimensions)
{
    if (!device_ || dimensions.x <= 0 || dimensions.y <= 0)
        return {};

    const std::size_t width = static_cast<std::size_t>(dimensions.x);
    const std::size_t height = static_cast<std::size_t>(dimensions.y);
    if (width > std::numeric_limits<UINT>::max() || height > std::numeric_limits<UINT>::max() ||
        width > std::numeric_limits<std::size_t>::max() / height ||
        width * height > source.size() / 4U)
    {
        return {};
    }

    IDirect3DTexture9* texture{};
    if (FAILED(device_->CreateTexture(static_cast<UINT>(width), static_cast<UINT>(height), 1, 0,
                                      D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &texture, nullptr)) ||
        !texture)
    {
        return {};
    }

    D3DLOCKED_RECT locked{};
    if (FAILED(texture->LockRect(0, &locked, nullptr, 0)))
    {
        texture->Release();
        return {};
    }

    for (std::size_t y = 0; y < height; ++y)
    {
        auto* destination = reinterpret_cast<std::uint32_t*>(static_cast<std::byte*>(locked.pBits) +
                                                             y * locked.Pitch);
        for (std::size_t x = 0; x < width; ++x)
        {
            const std::size_t sourceIndex = (y * width + x) * 4U;
            destination[x] = D3DCOLOR_ARGB(source[sourceIndex + 3], source[sourceIndex],
                                           source[sourceIndex + 1], source[sourceIndex + 2]);
        }
    }

    static_cast<void>(texture->UnlockRect(0));
    textures_.insert(texture);
    return reinterpret_cast<Rml::TextureHandle>(texture);
}

void RmlUiD3D9Renderer::configureTexture(Rml::TextureHandle texture)
{
    auto* resource = reinterpret_cast<IDirect3DTexture9*>(texture);
    static_cast<void>(device_->SetTexture(0, resource));

    if (resource)
    {
        static_cast<void>(device_->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE));
        static_cast<void>(device_->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE));
        static_cast<void>(device_->SetTextureStageState(0, D3DTSS_COLORARG2, D3DTA_DIFFUSE));
        static_cast<void>(device_->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_MODULATE));
        static_cast<void>(device_->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE));
        static_cast<void>(device_->SetTextureStageState(0, D3DTSS_ALPHAARG2, D3DTA_DIFFUSE));
    }
    else
    {
        static_cast<void>(device_->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1));
        static_cast<void>(device_->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_DIFFUSE));
        static_cast<void>(device_->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1));
        static_cast<void>(device_->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_DIFFUSE));
    }
}
} // namespace omp_plus::client
