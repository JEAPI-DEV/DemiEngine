#include "demi/runtime/render/bgfx3d/FoliageBrickAtlas3D.h"
#include <algorithm>
namespace demi::runtime::render {
namespace {
constexpr unsigned ColumnWidth = 32;
constexpr unsigned PageWidth = 1024;
constexpr unsigned PageHeight = 4096;
constexpr unsigned Columns = PageWidth / ColumnWidth;
struct AtlasAccounting {
  std::size_t bytes = 0;
};
} // namespace
struct FoliageBrickAtlasPage3D {
  GpuResources &resources;
  std::shared_ptr<AtlasAccounting> accounting;
  TextureHandle texture;
  unsigned height;
  std::array<unsigned, Columns> nextRow{};
  ~FoliageBrickAtlasPage3D() {
    if (texture) {
      resources.destroy(texture);
      accounting->bytes -= std::size_t(PageWidth) * height * 4;
    }
  }
  std::optional<std::array<unsigned, 2>> allocate(unsigned width,
                                                  unsigned rows) {
    const unsigned span = (width + ColumnWidth - 1) / ColumnWidth;
    unsigned bestColumn = Columns;
    unsigned bestRow = height;
    for (unsigned column = 0; column + span <= Columns; ++column) {
      const auto top = *std::max_element(nextRow.begin() + column,
                                         nextRow.begin() + column + span);
      if (top + rows <= height && top < bestRow) {
        bestColumn = column;
        bestRow = top;
      }
    }
    if (bestColumn == Columns) {
      return {};
    }
    std::fill_n(nextRow.begin() + bestColumn, span, bestRow + rows);
    return std::array<unsigned, 2>{bestColumn * ColumnWidth, bestRow};
  }
};
struct FoliageBrickAtlas3D::State {
  GpuResources &resources;
  std::shared_ptr<AtlasAccounting> accounting =
      std::make_shared<AtlasAccounting>();
  std::shared_ptr<FoliageBrickAtlasPage3D> active;
  std::size_t maximumBytes = 1024U * 1024U * 1024U;
};
FoliageBrickAtlas3D::FoliageBrickAtlas3D(GpuResources &resources)
    : state_(std::make_unique<State>(resources)) {}
FoliageBrickAtlas3D::~FoliageBrickAtlas3D() = default;
void FoliageBrickAtlas3D::clear() { state_->active.reset(); }
void FoliageBrickAtlas3D::setMaximumBytes(std::size_t bytes) {
  state_->maximumBytes = bytes;
}
std::size_t FoliageBrickAtlas3D::residentBytes() const {
  return state_->accounting->bytes;
}
bool FoliageBrickAtlas3D::homogeneousDepth() const {
  const auto backend = state_->resources.shaderBackend();
  return backend == "opengl" || backend == "opengles";
}
std::optional<FoliageBrickAtlasAllocation3D>
FoliageBrickAtlas3D::upload(unsigned width, unsigned height,
                            std::span<const std::byte> data,
                            std::string &error) {
  auto &state = *state_;
  const auto pageHeight =
      std::min(PageHeight, unsigned(state.resources.limits().maxTextureSize));
  if (width == 0 || width > PageWidth || height == 0 || height > pageHeight ||
      data.size() != std::size_t(width) * height * 4) {
    error = "Invalid foliage brick dimensions or pixel payload";
    return {};
  }
  if (state.active && state.active.use_count() == 1) {
    // No published brick uses this page anymore; restart its allocator.
    state.active->nextRow.fill(0);
  }
  std::optional<std::array<unsigned, 2>> coordinate;
  if (state.active) {
    coordinate = state.active->allocate(width, height);
  }
  if (!coordinate) {
    const auto bytes = std::size_t(PageWidth) * pageHeight * 4;
    if (state.accounting->bytes + bytes > state.maximumBytes) {
      error = "Foliage atlas GPU budget is full";
      return {};
    }
    const auto texture = state.resources.createTexture(
        {.width = PageWidth,
         .height = static_cast<std::uint16_t>(pageHeight),
         .format = TextureFormat::RGBA8,
         .srgb = true,
         .filter = TextureFilter::Nearest,
         .wrap = TextureWrap::Clamp,
         .debugName = "Foliage brick atlas page"},
        error);
    if (!texture) {
      return {};
    }
    auto page = std::make_shared<FoliageBrickAtlasPage3D>(
        state.resources, state.accounting, texture, pageHeight);
    state.accounting->bytes += bytes;
    state.active = std::move(page);
    coordinate = state.active->allocate(width, height);
  }
  const auto x = (*coordinate)[0];
  const auto y = (*coordinate)[1];
  if (!state.resources.updateTexture(
          state.active->texture,
          {.x = static_cast<std::uint16_t>(x),
           .y = static_cast<std::uint16_t>(y),
           .width = static_cast<std::uint16_t>(width),
           .height = static_cast<std::uint16_t>(height),
           .data = data},
          error)) {
    return {};
  }
  return FoliageBrickAtlasAllocation3D{
      state.active,
      state.active->texture,
      {float(x), float(y), 1.F / PageWidth, 1.F / pageHeight}};
}
} // namespace demi::runtime::render
