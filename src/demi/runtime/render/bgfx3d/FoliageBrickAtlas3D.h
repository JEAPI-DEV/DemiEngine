#pragma once
#include "demi/runtime/render/backend/GpuResources.h"
#include <array>
#include <memory>
#include <optional>
#include <span>
#include <vector>
namespace demi::runtime::render {
struct FoliageBrickAtlasPage3D;
struct FoliageBrickAtlasAllocation3D {
  std::shared_ptr<FoliageBrickAtlasPage3D> page;
  TextureHandle texture;
  std::array<float, 4> coordinates{};
  // Atlas-space rectangle in pixels: x, y, width, height.
  std::array<unsigned, 4> rectangle{};
};
// Pages are reused across bricks and individual allocations return to their
// page's free list on release, so moving cameras can stream tiles in and out
// without growing VRAM indefinitely.
class FoliageBrickAtlas3D {
public:
  explicit FoliageBrickAtlas3D(GpuResources &resources);
  ~FoliageBrickAtlas3D();
  void clear();
  void setMaximumBytes(std::size_t bytes);
  [[nodiscard]] std::size_t residentBytes() const;
  [[nodiscard]] bool homogeneousDepth() const;
  [[nodiscard]] std::optional<FoliageBrickAtlasAllocation3D>
  upload(unsigned width, unsigned height, std::span<const std::byte> data,
         std::string &error);
  void release(FoliageBrickAtlasPage3D &page,
                std::array<unsigned, 4> rectangle);

private:
  struct State;
  std::unique_ptr<State> state_;
};
} // namespace demi::runtime::render
