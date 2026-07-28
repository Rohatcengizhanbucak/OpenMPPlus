#pragma once

#include <Windows.h>
#include <d3d9.h>

#include <RmlUi/Core/RenderInterface.h>

#include <atomic>
#include <cstdint>
#include <unordered_set>
#include <vector>

namespace omp_plus::client
{
class RmlUiD3D9Renderer final : public Rml::RenderInterface
{
  public:
    RmlUiD3D9Renderer() = default;
    ~RmlUiD3D9Renderer() override;

    void setDevice(IDirect3DDevice9& device);
    [[nodiscard]] bool beginFrame(std::uint32_t width, std::uint32_t height);
    void endFrame();

    Rml::CompiledGeometryHandle CompileGeometry(Rml::Span<const Rml::Vertex> vertices,
                                                Rml::Span<const int> indices) override;
    void RenderGeometry(Rml::CompiledGeometryHandle geometry, Rml::Vector2f translation,
                        Rml::TextureHandle texture) override;
    void ReleaseGeometry(Rml::CompiledGeometryHandle geometry) override;

    Rml::TextureHandle LoadTexture(Rml::Vector2i& dimensions, const Rml::String& source) override;
    Rml::TextureHandle GenerateTexture(Rml::Span<const Rml::byte> source,
                                       Rml::Vector2i dimensions) override;
    void ReleaseTexture(Rml::TextureHandle texture) override;

    void EnableScissorRegion(bool enable) override;
    void SetScissorRegion(Rml::Rectanglei region) override;

    [[nodiscard]] std::uint64_t drawCalls() const;

  private:
    struct Geometry;
    struct Vertex
    {
        float x;
        float y;
        float z;
        float rhw;
        D3DCOLOR colour;
        float u;
        float v;
    };

    [[nodiscard]] Rml::TextureHandle createTexture(Rml::Span<const Rml::byte> source,
                                                   Rml::Vector2i dimensions);
    void configureTexture(Rml::TextureHandle texture);

    static constexpr DWORD kVertexFormat = D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1;

    IDirect3DDevice9* device_{};
    std::uint32_t width_{};
    std::uint32_t height_{};
    std::vector<Vertex> vertices_;
    std::unordered_set<IDirect3DTexture9*> textures_;
    std::atomic_bool viewportLogged_{};
    std::atomic_bool scissorLogged_{};
    std::atomic_uint64_t drawCalls_{};
};
} // namespace omp_plus::client
