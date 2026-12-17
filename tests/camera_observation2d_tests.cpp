#include "demi/runtime/app/CameraObservationHost2D.h"
#include "demi/runtime/render/BgfxRenderer2D.h"
#include "demi/runtime/render/CameraObservation2D.h"
#include "demi/runtime/render/backend/BgfxGraphicsDevice.h"
#include "demi/runtime/render/backend/GpuResources.h"
#include "demi/runtime/render/backend/RenderCommands.h"
#include "demi/runtime/scene/components/EngineComponents.h"
#include "demi/runtime/scene/model/World.h"

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <cstdlib>
#include <iostream>

using namespace demi::runtime;
using namespace demi::runtime::render;

namespace {
void expectColor(const CameraObservationImage2D &image, std::size_t x,
                 std::size_t y, int red, int green, int blue) {
  const auto index = 3 * (y * image.width + x);
  assert(std::abs(int(image.rgb[index]) - red) <= 2);
  assert(std::abs(int(image.rgb[index + 1]) - green) <= 2);
  assert(std::abs(int(image.rgb[index + 2]) - blue) <= 2);
}

World scene() {
  World world;
  Entity parent;
  parent.id = "camera_parent";
  parent.setComponent(Transform2DComponent{.position = {10, 0}});
  world.entities.push_back(std::move(parent));
  Entity camera;
  camera.id = "camera";
  camera.setComponent(Transform2DComponent{.parent = "camera_parent"});
  camera.setComponent(
      Camera2DComponent{.clearColor = {0, 0, 0, 1}, .orthographicSize = 1});
  world.entities.push_back(std::move(camera));
  for (const bool red : {true, false}) {
    Entity sprite;
    sprite.id = red ? "red" : "green";
    sprite.setComponent(Transform2DComponent{
        .position = red ? Vec2{9.5F, 0.5F} : Vec2{10.5F, -0.5F}});
    sprite.setComponent(
        SpriteComponent{.size = {0.4F, 0.4F},
                        .color = red ? Color{1, 0, 0, 1} : Color{0, 1, 0, 1}});
    world.entities.push_back(std::move(sprite));
  }
  Entity debug;
  debug.id = "debug-collider";
  debug.setComponent(Transform2DComponent{.position = {10, 0}});
  debug.setComponent(
      BoxCollider2DComponent{.size = {2, 2}, .debugVisible = true});
  world.entities.push_back(std::move(debug));
  world.debug.grid = true;
  world.debug.colliders = true;
  world.ui.canvasSize = {64, 64};
  world.ui.nodes.push_back({.id = "hud",
                            .type = "panel",
                            .resolved = {0, 0, 64, 64},
                            .color = {0, 0, 1, 1}});
  return world;
}
} // namespace

int main() {
  std::string error;
  CameraObservationImage2D retained;
  {
    CameraObservationHost2D host;
    if (!host.initialize({.width = 64, .height = 64}, error)) {
      std::cerr << "Actual offscreen Vulkan capture failed: " << error << '\n';
      return 1;
    }
    auto world = scene();
    const auto image = host.capture(world, "camera", 77, error);
    if (!image) {
      std::cerr << error << '\n';
      return 1;
    }
    assert(image->fixedTick == 77 && image->width == 64 && image->height == 64);
    assert(image->rgb.size() == 64 * 64 * 3);
    expectColor(*image, 16, 16, 255, 0, 0);
    expectColor(*image, 48, 48, 0, 255, 0);
    expectColor(*image, 32, 32, 0, 0, 0);
    expectColor(*image, 2, 2, 0, 0, 0);
    // Camera capture must neither advance world state nor return a prior frame.
    assert(world.entities[2].component<Transform2DComponent>()->position.x ==
           9.5F);
    world.entities[2].updateComponent<Transform2DComponent>(
        [](auto &transform) { transform.position.y = -0.5F; });
    const auto moved = host.capture(world, "camera", 78, error);
    assert(moved && moved->fixedTick == 78);
    expectColor(*moved, 16, 16, 0, 0, 0);
    expectColor(*moved, 16, 48, 255, 0, 0);
    world.entities[3].enabled = false;
    const auto disabledSprite = host.capture(world, "camera", 79, error);
    assert(disabledSprite);
    expectColor(*disabledSprite, 48, 48, 0, 0, 0);
    world.entities[3].updateComponent<Transform2DComponent>(
        [](auto &transform) { transform.position = {10.5F, 0.5F}; });
    world.entities[3].enabled = true;
    const auto enabledSprite = host.capture(world, "camera", 79, error);
    assert(enabledSprite);
    expectColor(*enabledSprite, 48, 48, 0, 0, 0);
    expectColor(*enabledSprite, 48, 16, 0, 255, 0);
    assert(!host.capture(world, "missing-camera", 79, error));
    assert(!error.empty());
    Entity emitter;
    emitter.id = "animated-observation-particle";
    emitter.setComponent(Transform2DComponent{.position = {10, 0}});
    ParticleEmitter2DComponent particle;
    particle.rate = 0;
    particle.burst = 1;
    particle.loop = false;
    particle.lifetime = 10;
    particle.velocityMin = {1, 0};
    particle.velocityMax = {1, 0};
    particle.gravity = {0, 0};
    particle.sizeStart = 0.2F;
    particle.sizeEnd = 0.2F;
    particle.colorStart = {1, 1, 0, 1};
    particle.colorEnd = {1, 1, 0, 1};
    emitter.setComponent(particle);
    world.entities.push_back(std::move(emitter));
    const auto initialParticle = host.capture(world, "camera", 80, error);
    assert(initialParticle);
    expectColor(*initialParticle, 32, 32, 255, 255, 0);
    const auto repeatedParticle = host.capture(world, "camera", 80, error);
    assert(repeatedParticle && repeatedParticle->rgb == initialParticle->rgb);
    const auto advancedParticle =
        host.capture(world, "camera", 110, error, 0.5F);
    assert(advancedParticle);
    expectColor(*advancedParticle, 32, 32, 0, 0, 0);
    expectColor(*advancedParticle, 48, 32, 255, 255, 0);
    host.resetVisualSimulation();
    const auto resetParticle = host.capture(world, "camera", 0, error);
    assert(resetParticle && resetParticle->rgb == initialParticle->rgb);
    retained = *image;
    CameraObservationHost2D second;
    assert(!second.initialize({}, error));
  }
  expectColor(retained, 16, 16, 255, 0, 0);
  {
    CameraObservationHost2D host;
    assert(host.initialize({.width = 96, .height = 96}, error));
    auto world = scene();
    const auto image = host.capture(world, "camera", 9, error);
    assert(image && image->rgb.size() == 96 * 96 * 3);
    expectColor(*image, 24, 24, 255, 0, 0);
    expectColor(*image, 72, 72, 0, 255, 0);
  }
  {
    BgfxGraphicsDevice device;
    assert(device.initialize({.api = GraphicsApi::Vulkan,
                              .width = 64,
                              .height = 64,
                              .vsync = false,
                              .offscreen = true},
                             error));
    std::weak_ptr<TextureReadback> abandoned;
    std::shared_ptr<TextureReadback> retired;
    {
      auto resources = createBgfxGpuResources();
      auto commands = createBgfxRenderCommands(*resources, {}, &error);
      {
        BgfxRenderer2D renderer(*resources, *commands);
        assert(renderer.initialize(error));
        auto world = scene();
        CameraObservation2D observation(*resources, *commands, renderer);
        assert(observation.initialize({}, error));
        assert(observation.request(world, "camera", 44, error));
        assert(!observation.request(world, "camera", 45, error));
        std::optional<CameraObservationImage2D> image;
        for (int frame = 0; frame < 32 && !image; ++frame) {
          static_cast<void>(device.endFrame());
          image = observation.take(error);
          assert(error.empty());
        }
        assert(image && image->fixedTick == 44);
        expectColor(*image, 16, 16, 255, 0, 0);
      }
      TextureCreateInfo staging;
      staging.width = 4;
      staging.height = 4;
      staging.blitDestination = true;
      staging.readback = true;
      const auto texture = resources->createTexture(staging, error);
      assert(texture);
      auto pending = resources->readTexture(texture, error);
      assert(pending && pending->status == TextureReadbackStatus::Pending);
      abandoned = pending;
      pending.reset();
      assert(!abandoned.expired());
      retired = resources->readTexture(texture, error);
      assert(retired);
    }
    // Native context retains raw-pointer destinations after resource/caller
    // retirement; shutdown joins rendering before releasing them.
    assert(!abandoned.expired());
    device.shutdown();
    assert(abandoned.expired());
    assert(retired->status == TextureReadbackStatus::Cancelled);
  }
  {
    BgfxGraphicsDevice device;
    assert(device.initialize(
        {.api = GraphicsApi::Noop, .width = 32, .height = 32}, error));
    auto resources = createBgfxGpuResources();
    auto commands = createBgfxRenderCommands(*resources, {}, &error);
    BgfxRenderer2D renderer(*resources, *commands);
    assert(renderer.initialize(error));
    CameraObservation2D observation(*resources, *commands, renderer);
    assert(!observation.initialize({}, error));
    assert(!error.empty());
  }
  std::cout << "Real Vulkan camera RGB capture: pass (64x64,96x96; HUD/debug "
               "excluded)\n";
}
