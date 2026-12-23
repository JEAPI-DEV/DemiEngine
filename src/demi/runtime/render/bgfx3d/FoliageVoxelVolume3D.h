#pragma once

#include "demi/assets/GltfMaterials.h"
#include "demi/runtime/render/backend/TextureLibrary2D.h"
#include "demi/runtime/render/bgfx3d/GpuMesh3D.h"
#include "demi/runtime/render/bgfx3d/MeshBounds3D.h"

#include <array>
#include <memory>
#include <span>
#include <stop_token>
#include <vector>

namespace demi::runtime::render {

struct FoliageVoxelSurface3D {
  Color color{1, 1, 1, 1};
  const PreparedTexture2D *albedo = nullptr;
  float alphaCutoff = 0;
  bool masked = false;
};

// CPU-only opacity/color volume. Occupancy comes from real source triangles
// after alpha testing, rather than a synthetic population or canopy envelope.
struct FoliageVoxelVolume3D {
  MeshBounds3D bounds;
  float cellSize = 0;
  float geometricError = 0;
  std::array<unsigned, 3> dimensions{};
  std::vector<std::uint32_t> cells;
  [[nodiscard]] std::uint32_t at(int x, int y, int z) const;
};

// Unsupported/non-finite geometry returns no volume; callers retain the source.
[[nodiscard]] std::shared_ptr<const FoliageVoxelVolume3D>
voxelizeFoliage3D(std::span<const GpuMeshVertex3D> vertices,
                  std::span<const std::uint32_t> indices,
                  std::span<const assets::GltfMaterialSection3D> sections,
                  std::span<const FoliageVoxelSurface3D> surfaces,
                  unsigned resolution, std::stop_token stop = {});

struct FoliageVoxelInstance3D {
  const FoliageVoxelVolume3D *volume = nullptr;
  std::array<float, 16> transform;
};

[[nodiscard]] std::shared_ptr<const FoliageVoxelVolume3D>
aggregateFoliageVoxels3D(std::span<const FoliageVoxelInstance3D> instances,
                         unsigned resolution, std::stop_token stop = {});

} // namespace demi::runtime::render
