#include "demi/runtime/render/bgfx3d/FoliageBrickAtlas3D.h"

#include <algorithm>
#include <iterator>
#include <limits>

namespace demi::runtime::render {
namespace {
constexpr unsigned PageWidth = 1024;
constexpr unsigned PageHeight = 4096;

struct AtlasRectangle {
  unsigned x = 0;
  unsigned y = 0;
  unsigned width = 0;
  unsigned height = 0;
};

struct AtlasAccounting {
  std::size_t bytes = 0;
};
} // namespace

struct FoliageBrickAtlasPage3D {
  GpuResources &resources;
  std::shared_ptr<AtlasAccounting> accounting;
  TextureHandle texture;
  unsigned height;
  std::vector<AtlasRectangle> freeRectangles;

  FoliageBrickAtlasPage3D(GpuResources &owner,
                            std::shared_ptr<AtlasAccounting> sharedAccounting,
                            TextureHandle pageTexture, unsigned pageHeight)
      : resources(owner), accounting(std::move(sharedAccounting)),
        texture(pageTexture), height(pageHeight),
        freeRectangles{{0, 0, PageWidth, pageHeight}} {}

  ~FoliageBrickAtlasPage3D() {
    if (texture) {
      resources.destroy(texture);
      accounting->bytes -= std::size_t(PageWidth) * height * 4;
    }
  }

  std::optional<AtlasRectangle> allocate(const unsigned width,
                                         const unsigned rows) {
    auto best = freeRectangles.end();
    std::size_t bestWaste = std::numeric_limits<std::size_t>::max();
    for (auto candidate = freeRectangles.begin();
         candidate != freeRectangles.end(); ++candidate) {
      if (candidate->width < width || candidate->height < rows) {
        continue;
      }
      const std::size_t waste =
          (std::size_t(candidate->width) - width) * rows +
          std::size_t(candidate->height - rows) * width;
      if (waste < bestWaste) {
        bestWaste = waste;
        best = candidate;
      }
    }
    if (best == freeRectangles.end()) {
      return {};
    }
    const AtlasRectangle space = *best;
    freeRectangles.erase(best);
    if (space.width > width) {
      freeRectangles.push_back(
          {space.x + width, space.y, space.width - width, rows});
    }
    if (space.height > rows) {
      freeRectangles.push_back(
          {space.x, space.y + rows, space.width, space.height - rows});
    }
    return AtlasRectangle{space.x, space.y, width, rows};
  }

  void release(const AtlasRectangle released) {
    if (released.width == 0 || released.height == 0) {
      return;
    }
    freeRectangles.push_back(released);
    bool merged = true;
    while (merged) {
      merged = false;
      for (auto i = freeRectangles.begin();
           i != freeRectangles.end() && !merged; ++i) {
        for (auto j = std::next(i); j != freeRectangles.end(); ++j) {
          if (i->x == j->x && i->width == j->width) {
            if (i->y == j->y + j->height) {
              i->y = j->y;
              i->height += j->height;
              freeRectangles.erase(j);
              merged = true;
              break;
            }
            if (j->y == i->y + i->height) {
              i->height += j->height;
              freeRectangles.erase(j);
              merged = true;
              break;
            }
          }
          if (i->y == j->y && i->height == j->height) {
            if (i->x == j->x + j->width) {
              i->x = j->x;
              i->width += j->width;
              freeRectangles.erase(j);
              merged = true;
              break;
            }
            if (j->x == i->x + i->width) {
              i->width += j->width;
              freeRectangles.erase(j);
              merged = true;
              break;
            }
          }
        }
      }
    }
  }
};

struct FoliageBrickAtlas3D::State {
  GpuResources &resources;
  std::shared_ptr<AtlasAccounting> accounting =
      std::make_shared<AtlasAccounting>();
  std::vector<std::shared_ptr<FoliageBrickAtlasPage3D>> pages;
  std::size_t maximumBytes = 1024U * 1024U * 1024U;
};

FoliageBrickAtlas3D::FoliageBrickAtlas3D(GpuResources &resources)
    : state_(std::make_unique<State>(resources)) {}
FoliageBrickAtlas3D::~FoliageBrickAtlas3D() = default;
void FoliageBrickAtlas3D::clear() { state_->pages.clear(); }
void FoliageBrickAtlas3D::setMaximumBytes(const std::size_t bytes) {
  state_->maximumBytes = bytes;
}
std::size_t FoliageBrickAtlas3D::residentBytes() const {
  return state_->accounting->bytes;
}
bool FoliageBrickAtlas3D::homogeneousDepth() const {
  const auto backend = state_->resources.shaderBackend();
  return backend == "opengl" || backend == "opengles";
}
void FoliageBrickAtlas3D::release(FoliageBrickAtlasPage3D &page,
                                   const std::array<unsigned, 4> rectangle) {
  page.release({rectangle[0], rectangle[1], rectangle[2], rectangle[3]});
}
std::optional<FoliageBrickAtlasAllocation3D>
FoliageBrickAtlas3D::upload(const unsigned width, const unsigned height,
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
  std::shared_ptr<FoliageBrickAtlasPage3D> target;
  std::optional<AtlasRectangle> rectangle;
  for (const auto &page : state.pages) {
    if (page == nullptr) {
      continue;
    }
    rectangle = page->allocate(width, height);
    if (rectangle) {
      target = page;
      break;
    }
  }
  if (!rectangle) {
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
    target = std::make_shared<FoliageBrickAtlasPage3D>(
        state.resources, state.accounting, texture, pageHeight);
    state.accounting->bytes += bytes;
    state.pages.push_back(target);
    rectangle = target->allocate(width, height);
    if (!rectangle) {
      state.pages.pop_back();
      return {};
    }
  }
  if (!state.resources.updateTexture(
          target->texture,
          {.x = static_cast<std::uint16_t>(rectangle->x),
           .y = static_cast<std::uint16_t>(rectangle->y),
           .width = static_cast<std::uint16_t>(width),
           .height = static_cast<std::uint16_t>(height),
           .data = data},
          error)) {
    target->release(*rectangle);
    return {};
  }
  return FoliageBrickAtlasAllocation3D{
      target,
      target->texture,
      {float(rectangle->x), float(rectangle->y), 1.F / PageWidth,
       1.F / pageHeight},
      {rectangle->x, rectangle->y, rectangle->width, rectangle->height}};
}
} // namespace demi::runtime::render
