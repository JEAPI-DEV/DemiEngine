#include "demi/runtime/render/backend/BgfxGraphicsDevice.h"
#include "demi/runtime/render/bgfx3d/GpuInstanceCompaction3D.h"
#include "demi/runtime/render/bgfx3d/MeshTransform3D.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <algorithm>
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <optional>
#include <vector>
using namespace demi::runtime;
using namespace demi::runtime::render;

namespace {
struct Buffers {
  GpuResources &resources;
  GpuBufferHandle source;
  GpuBufferHandle visible;
  GpuBufferHandle counter;
  GpuBufferHandle indirect;
  ~Buffers() {
    for (auto handle : {source, visible, counter, indirect}) {
      if (handle) {
        resources.destroyGpuBuffer(handle);
      }
    }
  }
};
} // namespace
int main(int argc, char **argv) {
  if (argc != 2) {
    std::cerr
        << "Usage: gpu-instance-compaction-benchmark BASELINE_COMPUTE_BINARY\n";
    return 2;
  }
  std::ifstream input(argv[1], std::ios::binary);
  assert(input);
  std::vector<std::byte> bytes(std::filesystem::file_size(argv[1]));
  input.read(reinterpret_cast<char *>(bytes.data()),
             std::streamsize(bytes.size()));
  std::string error;
  BgfxGraphicsDevice device;
  assert(device.initialize({.api = GraphicsApi::Vulkan,
                            .width = 64,
                            .height = 64,
                            .vsync = false,
                            .profile = true,
                            .offscreen = true},
                           error));
  auto resources = createBgfxGpuResources();
  auto commands = createBgfxRenderCommands(*resources, {}, &error);
  auto baseline = resources->createComputeProgram(
      {.shader = bytes, .debugName = "Historical single-workgroup baseline"},
      error);
  assert(baseline);
  const auto params =
      resources->createUniform("u_cullParams", UniformType::Vec4, 1, error);
  const auto planesUniform =
      resources->createUniform("u_cullPlanes", UniformType::Vec4, 6, error);
  GpuInstanceCompaction3D compaction(*resources);
  BgfxCameraFrame3D frame;
  frame.viewportWidth = frame.viewportHeight = 64;
  frame.camera.perspective = false;
  frame.camera.orthographicSize = 1;
  frame.camera.farClip = 100;
  auto target =
      resources->createRenderTarget({.width = 64, .height = 64}, error);
  assert(target.frameBuffer);
  const std::array<float, 24> planes{-1, 0, 0, .5F, 0, 0, 0, 0, 0, 0, 0, 0,
                                     0,  0, 0, 0,   0, 0, 0, 0, 0, 0, 0, 0};
  std::cout << "renderer,records,visible_fraction,implementation,gpu_median_ms,"
               "gpu_p95_ms\n";
  for (const std::size_t count : {4096U, 65536U, 262144U, 1048576U}) {
    for (const bool halfVisible : {false, true}) {
      std::vector<GpuInstanceRecord3D> records;
      records.reserve(count);
      for (std::size_t i = 0; i < count; ++i) {
        records.push_back(
            {composeMeshTransform3D({.position = {float(i), 0, 10}}, {1, 1, 1}),
             {halfVisible && (i & 1U) ? 1.F : 0.F, 0, 10, .1F}});
      }
      Buffers legacy{*resources};
      legacy.source = resources->createGpuBuffer(
          {.data = std::as_bytes(std::span(records)),
           .byteSize = std::uint32_t(count * 80),
           .elementStride = 80,
           .usage = GpuBufferUsage::vertex | GpuBufferUsage::computeRead},
          error);
      legacy.visible = resources->createGpuBuffer(
          {.byteSize = std::uint32_t(count * 64),
           .elementStride = 64,
           .usage = GpuBufferUsage::vertex | GpuBufferUsage::computeWrite},
          error);
      legacy.counter = resources->createGpuBuffer(
          {.byteSize = 16,
           .elementStride = 16,
           .usage = GpuBufferUsage::vertex | GpuBufferUsage::computeRead |
                    GpuBufferUsage::computeWrite},
          error);
      legacy.indirect = resources->createGpuBuffer(
          {.byteSize = 32,
           .elementStride = 16,
           .usage = GpuBufferUsage::indirect | GpuBufferUsage::computeWrite},
          error);
      assert(legacy.source && legacy.visible && legacy.counter &&
             legacy.indirect);
      GpuInstanceStream3D parallel(*resources);
      assert(parallel.initialize(records, error));
      for (const bool historical : {true, false}) {
        std::vector<double> samples;
        for (unsigned iteration = 0; iteration < 70; ++iteration) {
          assert(commands->configureView3D(
              {.id = 0,
               .width = 64,
               .height = 64,
               .frameBuffer = target.frameBuffer,
               .debugName = "GpuInstanceCompactionBenchmark"},
              error));
          if (historical) {
            const std::array<float, 4> oldParams{float(count), 6, 0, 0};
            const std::array<DrawUniformValue, 2> uniforms{
                {{.handle = params, .values = oldParams},
                 {.handle = planesUniform, .values = planes, .count = 6}}};
            const std::array<ComputeBufferBinding, 4> buffers{
                {{.stage = 0,
                  .buffer = legacy.source,
                  .access = ComputeAccess::Read},
                 {.stage = 1,
                  .buffer = legacy.indirect,
                  .access = ComputeAccess::Write},
                 {.stage = 2,
                  .buffer = legacy.visible,
                  .access = ComputeAccess::Write},
                 {.stage = 3,
                  .buffer = legacy.counter,
                  .access = ComputeAccess::ReadWrite}}};
            assert(commands->dispatch({.viewId = 0,
                                       .program = baseline,
                                       .uniforms = uniforms,
                                       .buffers = buffers},
                                      error));
          } else {
            assert(compaction.dispatch(*commands, parallel, frame,
                                       frame.position, 0, 0, 6, 0, error));
          }
          static_cast<void>(device.endFrame());
          const auto timing = device.frameTimings();
          if (iteration >= 20 && timing.gpuMilliseconds) {
            samples.push_back(*timing.gpuMilliseconds);
          }
        }
        if (samples.empty()) {
          std::cerr << "No fresh GPU timestamp samples available\n";
          return 1;
        }
        std::sort(samples.begin(), samples.end());
        std::cout << device.rendererName() << ',' << count << ','
                  << (halfVisible ? .5 : 1) << ','
                  << (historical ? "single-workgroup" : "parallel-three-pass")
                  << ',' << samples[samples.size() / 2] << ','
                  << samples[(samples.size() - 1) * 95 / 100] << '\n';
      }
    }
  }
  assert(resources->destroy(params));
  assert(resources->destroy(planesUniform));
  assert(resources->destroy(baseline));
  assert(resources->destroy(target.frameBuffer));
  assert(resources->destroy(target.depth));
  assert(resources->destroy(target.color));
}
