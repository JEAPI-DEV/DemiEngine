#pragma once
#include "demi/runtime/render/bgfx3d/FoliageBrickAtlas3D.h"
#include "demi/runtime/render/bgfx3d/FoliageVoxelVolume3D.h"
namespace demi::runtime::render {
// GPU brick storage is a nearest-sampled 2D atlas of the volume's Z slices.
// This keeps the owning subsystem backend-neutral and needs no texture3D API.
class FoliageVoxelBrick3D {
public:
  explicit FoliageVoxelBrick3D(FoliageBrickAtlas3D &atlas) : atlas_(atlas) {}
  ~FoliageVoxelBrick3D();
  [[nodiscard]] bool upload(const FoliageVoxelVolume3D &volume,
                            std::string &error);
  TextureHandle texture;
  MeshBounds3D bounds;
  std::array<float, 4> grid{};
  std::array<float, 4> atlasCoordinates{};
  std::array<unsigned, 4> atlasRectangle{};

private:
  FoliageBrickAtlas3D &atlas_;
  std::shared_ptr<FoliageBrickAtlasPage3D> page_;
};
} // namespace demi::runtime::render
