#include "demi/runtime/render/bgfx3d/FoliageVoxelBrick3D.h"
namespace demi::runtime::render {
FoliageVoxelBrick3D::~FoliageVoxelBrick3D() = default;
bool FoliageVoxelBrick3D::upload(const FoliageVoxelVolume3D &volume,
                                 std::string &error) {
  auto allocation = atlas_.upload(
      volume.dimensions[0], volume.dimensions[1] * volume.dimensions[2],
      std::as_bytes(std::span(volume.cells)), error);
  if (!allocation) {
    return false;
  }
  texture = allocation->texture;
  atlasCoordinates = allocation->coordinates;
  page_ = std::move(allocation->page);
  bounds = volume.bounds;
  grid = {float(volume.dimensions[0]), float(volume.dimensions[1]),
          float(volume.dimensions[2]), atlas_.homogeneousDepth() ? 1.F : 0.F};
  return true;
}
} // namespace demi::runtime::render
