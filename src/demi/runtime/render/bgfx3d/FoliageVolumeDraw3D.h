#pragma once
#include "demi/runtime/render/bgfx3d/FoliageVoxelBrick3D.h"
#include "demi/runtime/scene/Transform3DHierarchy.h"
#include <cstddef>

namespace demi::runtime::render {
struct FoliageVolumeDraw3D {
  const FoliageVoxelBrick3D *brick = nullptr;
  WorldTransform3D transform;
  Color tint{1, 1, 1, 1};
  float roughness = .8F;
  std::size_t sourceInstances = 0;
  bool aggregate = false;
  // Positive fraction in (0, 1) dissolves the tile in over still-visible
  // source geometry; zero draws it fully opaque.
  float dither = 0.0F;
};
} // namespace demi::runtime::render
