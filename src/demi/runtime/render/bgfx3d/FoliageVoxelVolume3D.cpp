#include "demi/runtime/render/bgfx3d/FoliageVoxelVolume3D.h"

#include "demi/runtime/math/VectorMath.h"
#include "demi/runtime/render/backend/ImageColorSpace.h"
#include "demi/runtime/render/bgfx2d/ColorPacking2D.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace demi::runtime::render {
namespace {
Vec3 point(const std::array<float, 16> &matrix, Vec3 value) {
  return {matrix[0] * value.x + matrix[4] * value.y + matrix[8] * value.z +
              matrix[12],
          matrix[1] * value.x + matrix[5] * value.y + matrix[9] * value.z +
              matrix[13],
          matrix[2] * value.x + matrix[6] * value.y + matrix[10] * value.z +
              matrix[14]};
}

bool finite(Vec3 value) {
  return std::isfinite(value.x) && std::isfinite(value.y) &&
         std::isfinite(value.z);
}

void include(MeshBounds3D &bounds, Vec3 value) {
  bounds.minimum = {std::min(bounds.minimum.x, value.x),
                    std::min(bounds.minimum.y, value.y),
                    std::min(bounds.minimum.z, value.z)};
  bounds.maximum = {std::max(bounds.maximum.x, value.x),
                    std::max(bounds.maximum.y, value.y),
                    std::max(bounds.maximum.z, value.z)};
}

class VolumeBuilder {
public:
  explicit VolumeBuilder(MeshBounds3D bounds, unsigned resolution) {
    volume.bounds = bounds;
    const Vec3 extent{bounds.maximum.x - bounds.minimum.x,
                      bounds.maximum.y - bounds.minimum.y,
                      bounds.maximum.z - bounds.minimum.z};
    volume.cellSize = std::max({extent.x, extent.y, extent.z}) / resolution;
    if (!(volume.cellSize > 0) || !std::isfinite(volume.cellSize)) {
      return;
    }
    const std::array<float, 3> extents{extent.x, extent.y, extent.z};
    for (unsigned axis = 0; axis < 3; ++axis) {
      volume.dimensions[axis] = std::clamp(
          unsigned(std::ceil(extents[axis] / volume.cellSize)), 1U, resolution);
    }
    volume.bounds.maximum = {
        volume.bounds.minimum.x + volume.dimensions[0] * volume.cellSize,
        volume.bounds.minimum.y + volume.dimensions[1] * volume.cellSize,
        volume.bounds.minimum.z + volume.dimensions[2] * volume.cellSize};
    const auto count = std::size_t(volume.dimensions[0]) *
                       volume.dimensions[1] * volume.dimensions[2];
    samples.resize(count);
    volume.cells.resize(count);
    volume.geometricError = std::sqrt(3.F) * volume.cellSize;
  }

  void add(Vec3 position, Color linearColor) {
    if (samples.empty()) {
      return;
    }
    const auto coordinate = [&](float value, float minimum,
                                unsigned dimension) {
      return unsigned(
          std::clamp(int(std::floor((value - minimum) / volume.cellSize)), 0,
                     int(dimension) - 1));
    };
    const auto x =
        coordinate(position.x, volume.bounds.minimum.x, volume.dimensions[0]);
    const auto y =
        coordinate(position.y, volume.bounds.minimum.y, volume.dimensions[1]);
    const auto z =
        coordinate(position.z, volume.bounds.minimum.z, volume.dimensions[2]);
    auto &sample =
        samples[(z * volume.dimensions[1] + y) * volume.dimensions[0] + x];
    sample.red += linearColor.r;
    sample.green += linearColor.g;
    sample.blue += linearColor.b;
    ++sample.count;
  }

  std::shared_ptr<const FoliageVoxelVolume3D> finish() {
    bool occupied = false;
    for (std::size_t index = 0; index < samples.size(); ++index) {
      const auto &sample = samples[index];
      if (sample.count == 0) {
        continue;
      }
      // Five-bit display color is sufficient at this projected footprint and
      // permits coplanar faces to merge without retaining texture-sized noise.
      const auto encode = [&](float channel) {
        const auto display = std::clamp(
            float(encodeSrgbChannel(channel / sample.count)), 0.F, 1.F);
        return std::round(display * 31.F) / 31.F;
      };
      volume.cells[index] = packVertexColorRgba8(
          {encode(sample.red), encode(sample.green), encode(sample.blue), 1});
      occupied = true;
    }
    return occupied
               ? std::make_shared<const FoliageVoxelVolume3D>(std::move(volume))
               : nullptr;
  }

  FoliageVoxelVolume3D volume;

private:
  struct Sample {
    float red = 0;
    float green = 0;
    float blue = 0;
    unsigned count = 0;
  };
  std::vector<Sample> samples;
};

Color linearColor(std::uint32_t rgba) {
  return {float(decodeSrgbChannel((rgba & 255U) / 255.0)),
          float(decodeSrgbChannel(((rgba >> 8U) & 255U) / 255.0)),
          float(decodeSrgbChannel(((rgba >> 16U) & 255U) / 255.0)), 1};
}

Color sampleColor(const FoliageVoxelSurface3D &surface, float u, float v) {
  Color result{1, 1, 1, 1};
  if (surface.albedo && surface.albedo->width && surface.albedo->height) {
    const auto &image = *surface.albedo;
    const auto coordinate = [](float uv, unsigned size, TextureWrap wrap) {
      if (wrap == TextureWrap::Repeat) {
        uv -= std::floor(uv);
      } else if (wrap == TextureWrap::Mirror) {
        uv = std::abs(std::fmod(uv, 2.F));
        uv = uv > 1 ? 2 - uv : uv;
      }
      return unsigned(std::clamp(int(std::floor(uv * size)), 0, int(size) - 1));
    };
    const auto x = coordinate(u, image.width, image.sampling.wrap);
    const auto y = coordinate(
        v, image.height, image.sampling.wrapV.value_or(image.sampling.wrap));
    const auto offset = (std::size_t(y) * image.width + x) * 4;
    result.r *= std::to_integer<unsigned>(image.rgbaMipBytes[offset]) / 255.F;
    result.g *=
        std::to_integer<unsigned>(image.rgbaMipBytes[offset + 1]) / 255.F;
    result.b *=
        std::to_integer<unsigned>(image.rgbaMipBytes[offset + 2]) / 255.F;
    result.a *=
        std::to_integer<unsigned>(image.rgbaMipBytes[offset + 3]) / 255.F;
  }
  result.r =
      float(decodeSrgbChannel(result.r) * decodeSrgbChannel(surface.color.r));
  result.g =
      float(decodeSrgbChannel(result.g) * decodeSrgbChannel(surface.color.g));
  result.b =
      float(decodeSrgbChannel(result.b) * decodeSrgbChannel(surface.color.b));
  result.a *= surface.color.a;
  return result;
}
} // namespace

std::uint32_t FoliageVoxelVolume3D::at(int x, int y, int z) const {
  if (x < 0 || y < 0 || z < 0 || unsigned(x) >= dimensions[0] ||
      unsigned(y) >= dimensions[1] || unsigned(z) >= dimensions[2]) {
    return 0;
  }
  return cells[(std::size_t(z) * dimensions[1] + y) * dimensions[0] + x];
}

std::shared_ptr<const FoliageVoxelVolume3D>
voxelizeFoliage3D(std::span<const GpuMeshVertex3D> vertices,
                  std::span<const std::uint32_t> indices,
                  std::span<const assets::GltfMaterialSection3D> sections,
                  std::span<const FoliageVoxelSurface3D> surfaces,
                  unsigned resolution, std::stop_token stop) {
  if (vertices.empty() || indices.empty() || resolution == 0 ||
      resolution > 64) {
    return {};
  }
  const auto position = [](const GpuMeshVertex3D &v) {
    return Vec3{v.x, v.y, v.z};
  };
  MeshBounds3D bounds{position(vertices.front()), position(vertices.front())};
  for (const auto &vertex : vertices) {
    if (!finite(position(vertex)) || !std::isfinite(vertex.u) ||
        !std::isfinite(vertex.v)) {
      return {};
    }
    include(bounds, position(vertex));
  }
  VolumeBuilder builder(bounds, resolution);
  if (builder.volume.cells.empty()) {
    return {};
  }
  std::size_t sectionIndex = 0;
  for (std::size_t first = 0; first + 2 < indices.size(); first += 3) {
    if ((first & 255U) == 0 && stop.stop_requested()) {
      return {};
    }
    while (sectionIndex + 1 < sections.size() &&
           first >= sections[sectionIndex].firstIndex +
                        sections[sectionIndex].indexCount) {
      ++sectionIndex;
    }
    const auto material =
        sections.empty() ? 0 : sections[sectionIndex].material;
    if (material >= surfaces.size() || indices[first] >= vertices.size() ||
        indices[first + 1] >= vertices.size() ||
        indices[first + 2] >= vertices.size()) {
      return {};
    }
    const auto &a = vertices[indices[first]];
    const auto &b = vertices[indices[first + 1]];
    const auto &c = vertices[indices[first + 2]];
    const Vec3 ab{b.x - a.x, b.y - a.y, b.z - a.z};
    const Vec3 ac{c.x - a.x, c.y - a.y, c.z - a.z};
    const Vec3 bc{c.x - b.x, c.y - b.y, c.z - b.z};
    const float longest = std::sqrt(
        std::max({math::dot(ab, ab), math::dot(ac, ac), math::dot(bc, bc)}));
    const unsigned steps = std::max(
        1U, unsigned(std::ceil(longest * 2 / builder.volume.cellSize)));
    for (unsigned i = 0; i <= steps; ++i) {
      for (unsigned j = 0; j + i <= steps; ++j) {
        const float u = float(i) / steps;
        const float v = float(j) / steps;
        const float w = 1 - u - v;
        auto color =
            sampleColor(surfaces[material], a.u * w + b.u * u + c.u * v,
                        a.v * w + b.v * u + c.v * v);
        if (surfaces[material].masked &&
            color.a < surfaces[material].alphaCutoff) {
          continue;
        }
        const auto ca = linearColor(a.rgba);
        const auto cb = linearColor(b.rgba);
        const auto cc = linearColor(c.rgba);
        color = {color.r * (ca.r * w + cb.r * u + cc.r * v),
                 color.g * (ca.g * w + cb.g * u + cc.g * v),
                 color.b * (ca.b * w + cb.b * u + cc.b * v), 1};
        builder.add({a.x * w + b.x * u + c.x * v, a.y * w + b.y * u + c.y * v,
                     a.z * w + b.z * u + c.z * v},
                    color);
      }
    }
  }
  return stop.stop_requested() ? nullptr : builder.finish();
}

std::shared_ptr<const FoliageVoxelVolume3D>
aggregateFoliageVoxels3D(std::span<const FoliageVoxelInstance3D> instances,
                         unsigned resolution, std::stop_token stop) {
  if (instances.empty() || resolution == 0 || resolution > 64) {
    return {};
  }
  const float infinity = std::numeric_limits<float>::infinity();
  MeshBounds3D bounds{{infinity, infinity, infinity},
                      {-infinity, -infinity, -infinity}};
  float inheritedError = 0;
  for (const auto &instance : instances) {
    if (!instance.volume) {
      return {};
    }
    for (unsigned corner = 0; corner < 8; ++corner) {
      const auto &b = instance.volume->bounds;
      const auto p =
          point(instance.transform, {(corner & 1) ? b.maximum.x : b.minimum.x,
                                     (corner & 2) ? b.maximum.y : b.minimum.y,
                                     (corner & 4) ? b.maximum.z : b.minimum.z});
      if (!finite(p)) {
        return {};
      }
      include(bounds, p);
    }
    const auto &m = instance.transform;
    const float scale =
        std::max({std::hypot(m[0], m[1], m[2]), std::hypot(m[4], m[5], m[6]),
                  std::hypot(m[8], m[9], m[10])});
    inheritedError =
        std::max(inheritedError, instance.volume->geometricError * scale);
  }
  VolumeBuilder builder(bounds, resolution);
  for (const auto &instance : instances) {
    const auto &volume = *instance.volume;
    for (unsigned z = 0; z < volume.dimensions[2]; ++z) {
      if (stop.stop_requested()) {
        return {};
      }
      for (unsigned y = 0; y < volume.dimensions[1]; ++y) {
        for (unsigned x = 0; x < volume.dimensions[0]; ++x) {
          const auto rgba = volume.at(x, y, z);
          if (rgba == 0) {
            continue;
          }
          const Vec3 center{
              volume.bounds.minimum.x + (x + .5F) * volume.cellSize,
              volume.bounds.minimum.y + (y + .5F) * volume.cellSize,
              volume.bounds.minimum.z + (z + .5F) * volume.cellSize};
          builder.add(point(instance.transform, center), linearColor(rgba));
        }
      }
    }
  }
  builder.volume.geometricError += inheritedError;
  return builder.finish();
}

} // namespace demi::runtime::render
