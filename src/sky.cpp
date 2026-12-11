#include "sky.hpp"
#include <d3d11.h>
#include <wrl/client.h>
#include <array>
#include <cstdint>
#include <fstream>
#include <stdexcept>
#include <vector>

namespace vf {
void loadFieldSky(ID3D11Device* device, ID3D11ShaderResourceView** output) {
    constexpr unsigned edge = 128, levels = 8, faces = 12;
    constexpr unsigned texels = faces * (4 * edge * edge - 1) / 3;
    std::ifstream input("assets/sky/weather.fgs", std::ios::binary);
    std::array<uint32_t, 4> header{};
    input.read(reinterpret_cast<char*>(header.data()), sizeof(header));
    if (header != std::array<uint32_t, 4>{0x31534746u, edge, levels, 2})
        throw std::runtime_error("Missing or invalid photographic sky library: assets/sky/weather.fgs");
    std::vector<uint32_t> pixels(texels);
    if (!input.read(reinterpret_cast<char*>(pixels.data()), texels * sizeof(uint32_t)) ||
        input.peek() != std::ifstream::traits_type::eof())
        throw std::runtime_error("Invalid radiance data in assets/sky/weather.fgs");
    std::array<D3D11_SUBRESOURCE_DATA, faces * levels> data{};
    size_t offset = 0;
    for (unsigned f = 0; f < faces; ++f)
        for (unsigned l = 0; l < levels; ++l) {
            unsigned n = edge >> l;
            data[f * levels + l] = {pixels.data() + offset, n * 4, 0};
            offset += n * n;
        }
    D3D11_TEXTURE2D_DESC d{};
    d.Width = d.Height = edge;
    d.MipLevels = levels;
    d.ArraySize = faces;
    d.SampleDesc.Count = 1;
    d.Format = DXGI_FORMAT_R9G9B9E5_SHAREDEXP;
    d.Usage = D3D11_USAGE_IMMUTABLE;
    d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    d.MiscFlags = D3D11_RESOURCE_MISC_TEXTURECUBE;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> cube;
    if (FAILED(device->CreateTexture2D(&d, data.data(), &cube)))
        throw std::runtime_error("Cannot allocate sky cube array");
    D3D11_SHADER_RESOURCE_VIEW_DESC v{};
    v.Format = d.Format;
    v.ViewDimension = D3D11_SRV_DIMENSION_TEXTURECUBEARRAY;
    v.TextureCubeArray.MipLevels = levels;
    v.TextureCubeArray.NumCubes = 2;
    if (FAILED(device->CreateShaderResourceView(cube.Get(), &v, output)))
        throw std::runtime_error("Cannot bind sky cube array");
}
} // namespace vf
