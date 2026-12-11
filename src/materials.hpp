#pragma once
#include <iosfwd>
#include <string>
struct ID3D11Device;
struct ID3D11DeviceContext;
struct ID3D11ShaderResourceView;
namespace vf {
// Array slices, in order: turf, earth, sand, rock, asphalt, concrete, brick, boards, bark, metal, snow, roof.
// Additional slices: meadow, woodland duff, stubble, river gravel, plaster, corrugated sheet.
// Albedo is sRGB; detail channels = tangent-space normal XY encoded 0..1, perceptual roughness, occlusion.
// Slot 18 is independent in each array: burned-car steel (albedo), relightable clouds (detail).
bool loadMaterialLibrary(ID3D11Device*, ID3D11DeviceContext*, ID3D11ShaderResourceView** albedo,
                         ID3D11ShaderResourceView** detail, std::string& error);
bool testMaterials(std::ostream& out);
} // namespace vf
