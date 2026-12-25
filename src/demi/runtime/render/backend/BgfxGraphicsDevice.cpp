#include "demi/runtime/render/backend/BgfxGraphicsDevice.h"
#include "demi/runtime/render/backend/BgfxFrameSerial.h"

#include "demi/runtime/diagnostics/DeviceLog.h"
#include "demi/runtime/profiling/RuntimeProfiler.h"
#include "demi/runtime/render/PerformanceDebug.h"
#include "demi/runtime/render/backend/BgfxProfileCallback.h"

#include <bgfx/bgfx.h>

#include <chrono>
#include <limits>
#include <ratio>
#include <string>
#include <thread>

#if defined(__ANDROID__)
extern "C" bool DemiAndroidSurfaceAvailable(void);
#endif

namespace demi::runtime::render {

namespace {

constexpr bgfx::ViewId MainView = 0;

bgfx::RendererType::Enum rendererType(const GraphicsApi api) {
  switch (api) {
  case GraphicsApi::Automatic:
    return bgfx::RendererType::Count;
  case GraphicsApi::Vulkan:
    return bgfx::RendererType::Vulkan;
  case GraphicsApi::OpenGL:
    return bgfx::RendererType::OpenGL;
  case GraphicsApi::OpenGLES:
    return bgfx::RendererType::OpenGLES;
  case GraphicsApi::Noop:
    return bgfx::RendererType::Noop;
  }
  return bgfx::RendererType::Count;
}

bgfx::NativeWindowHandleType::Enum
nativeWindowType(const NativeWindowKind kind) {
  switch (kind) {
  case NativeWindowKind::Default:
    return bgfx::NativeWindowHandleType::Default;
  case NativeWindowKind::Wayland:
    return bgfx::NativeWindowHandleType::Wayland;
  }
  return bgfx::NativeWindowHandleType::Default;
}

bool validDimensions(const std::uint32_t width, const std::uint32_t height) {
  return width > 0 && height > 0 &&
         width <= std::numeric_limits<std::uint16_t>::max() &&
         height <= std::numeric_limits<std::uint16_t>::max();
}

} // namespace

BgfxGraphicsDevice::BgfxGraphicsDevice() = default;
BgfxGraphicsDevice::~BgfxGraphicsDevice() { shutdown(); }

bool BgfxGraphicsDevice::initialize(const GraphicsDeviceConfig &config,
                                    std::string &error) {
  if (initialized_) {
    error = "The bgfx graphics device is already initialized.";
    return false;
  }
  if (!validDimensions(config.width, config.height)) {
    error = "Graphics dimensions must be between 1 and 65535.";
    return false;
  }
  if (bgfxSubmissionContextActive()) {
    error = "A bgfx submission context is already active in this process.";
    return false;
  }
  if (config.offscreen && (config.api == GraphicsApi::Noop ||
                           config.nativeWindow.window != nullptr)) {
    error =
        "Offscreen GPU rendering requires a real backend and no native window.";
    return false;
  }
  if (!config.offscreen && config.api != GraphicsApi::Noop &&
      config.nativeWindow.window == nullptr) {
    error = "A native window handle is required for a visible bgfx renderer.";
    return false;
  }

#if defined(__ANDROID__)
  // Android destroys ANativeWindow surfaces asynchronously. Running bgfx on
  // the SDL thread prevents queued frames from targeting an abandoned surface.
  (void)bgfx::renderFrame();
#endif
  bgfx::Init init;
  if (config.profile) {
    profileCallback_ = makeBgfxProfileCallback();
    init.callback = profileCallback_.get();
  }
  init.profile = config.profile;
  init.type = rendererType(config.api);
  // bgfx headless devices have no backbuffer; offscreen framebuffer targets
  // retain their own dimensions independently of this required zero extent.
  init.resolution.width = config.offscreen ? 0 : config.width;
  init.resolution.height = config.offscreen ? 0 : config.height;
  // The device ceiling only affects textures that explicitly request
  // anisotropic sampling; ordinary linear/nearest samplers retain their policy.
  init.resolution.reset = BGFX_RESET_MAXANISOTROPY |
                          (config.vsync ? BGFX_RESET_VSYNC : BGFX_RESET_NONE);
#if defined(__ANDROID__)
  // Android 15 Mali drivers reject BGRA8 swapchains when they validate
  // AHardwareBuffer-backed allocations, which surfaces as
  // VK_ERROR_SURFACE_LOST_KHR. RGBA8 is the native window format on Android.
  init.resolution.formatColor = bgfx::TextureFormat::RGBA8;
#endif
  init.platformData.ndt = config.nativeWindow.display;
  init.platformData.nwh = config.nativeWindow.window;
  init.platformData.context = config.nativeWindow.context;
  init.platformData.backBuffer = config.nativeWindow.backBuffer;
  init.platformData.backBufferDS = config.nativeWindow.backBufferDepthStencil;
  init.platformData.type = nativeWindowType(config.nativeWindow.kind);

  // Android destroys ANativeWindow surfaces asynchronously, so an init can
  // race the window lifecycle (VK_ERROR_SURFACE_LOST_KHR). bgfx also falls
  // back to a lower-scored renderer when the requested one fails, which would
  // silently trade the backend away. Both are treated as attempt failures and
  // retried with a delay; only a matching backend counts as initialized.
#if defined(__ANDROID__)
  constexpr int kInitAttempts = 5;
#else
  constexpr int kInitAttempts = 1;
#endif
  const bgfx::RendererType::Enum requested = init.type;
  bool ready = false;
  std::string lastError;
  for (int attempt = 1; attempt <= kInitAttempts && !ready; ++attempt) {
    if (attempt > 1) {
      deviceLog(deviceLogMessage(
          "render", "Retrying bgfx init (attempt " + std::to_string(attempt) +
                        " of " + std::to_string(kInitAttempts) + ")."));
      std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    if (!bgfx::init(init)) {
      lastError = "bgfx initialization failed for the requested " +
                  std::string(graphicsApiName(config.api)) + " renderer.";
      deviceLogError(deviceLogMessage(
          "render", lastError + " Attempt " + std::to_string(attempt) + "."));
      continue;
    }
    const bgfx::RendererType::Enum actual = bgfx::getRendererType();
    if (requested != bgfx::RendererType::Count && actual != requested) {
      lastError = std::string("bgfx silently fell back from the requested ") +
                  std::string(graphicsApiName(config.api)) + " renderer to " +
                  std::string(bgfx::getRendererName(actual)) + ".";
      deviceLogError(deviceLogMessage(
          "render", lastError + " Attempt " + std::to_string(attempt) + "."));
      bgfx::shutdown();
      continue;
    }
    ready = true;
  }
  if (!ready) {
    error = lastError.empty()
                ? "bgfx initialization failed for the requested " +
                      std::string(graphicsApiName(config.api)) + " renderer."
                : lastError;
    return false;
  }

  beginBgfxSubmissionContext();
  initialized_ = true;
  profile_ = config.profile;
  timings_ = {};
  gpuSamples_.reset();
  lastCpuEnd_ = 0;
  vsync_ = config.vsync;
  msaaSamples_ = 1;
  width_ = config.width;
  height_ = config.height;
  rendererName_ = bgfx::getRendererName(bgfx::getRendererType());
  noop_ = bgfx::getRendererType() == bgfx::RendererType::Noop;
  const std::uint32_t debugFlags =
      (config.debug ? BGFX_DEBUG_TEXT : BGFX_DEBUG_NONE) |
      (config.profile ? BGFX_DEBUG_PROFILER : BGFX_DEBUG_NONE);
  // Per-view timestamps are collected only with the profiler flag; this does
  // not enable the on-screen debug statistics overlay.
  bgfx::setDebug(debugFlags);
  deviceLog(deviceLogMessage(
      "render", "bgfx initialized: requested " +
                    std::string(graphicsApiName(config.api)) + ", backend " +
                    std::string(rendererName_) + ", " +
                    std::to_string(config.width) + "x" +
                    std::to_string(config.height) + ", native window " +
                    devicePointerText(config.nativeWindow.window) + "."));
#if DEMI_PERFORMANCE_DEBUG
  deviceLog(deviceLogMessage(
      "render",
      "PERFORMANCE_DEBUG diagnostic build: disabled stages [" +
          std::string(DEMI_PERFORMANCE_DEBUG_DISABLED_NAMES) + "], mask " +
          std::to_string(DEMI_PERFORMANCE_DEBUG_DISABLED_MASK) + "."));
#endif
  return true;
}

bool BgfxGraphicsDevice::updateNativeWindow(const NativeWindowHandle handle,
                                            std::string &error) {
  if (!initialized_ || noop_) {
    error = "Cannot update the native window of an unavailable renderer.";
    return false;
  }
  if (handle.window == nullptr) {
    error = "A valid native window is required before rendering resumes.";
    return false;
  }
  deviceLog(deviceLogMessage("render", "Rebinding bgfx to native window " +
                                           devicePointerText(handle.window) +
                                           "."));
  bgfx::PlatformData data;
  data.ndt = handle.display;
  data.nwh = handle.window;
  data.context = handle.context;
  data.backBuffer = handle.backBuffer;
  data.backBufferDS = handle.backBufferDepthStencil;
  data.type = nativeWindowType(handle.kind);
  bgfx::setPlatformData(data);
  return true;
}

void BgfxGraphicsDevice::shutdown() {
  timings_ = {};
  gpuSamples_.reset();
  lastCpuEnd_ = 0;
  profile_ = false;
  if (!initialized_)
    return;
  bgfx::shutdown();
  endBgfxSubmissionContext();
  initialized_ = false;
  noop_ = false;
  rendererName_.clear();
}

bool BgfxGraphicsDevice::resize(const std::uint32_t width,
                                const std::uint32_t height,
                                std::string &error) {
  if (!initialized_) {
    error = "Cannot resize an uninitialized bgfx graphics device.";
    return false;
  }
  if (!validDimensions(width, height)) {
    error = "Graphics dimensions must be between 1 and 65535.";
    return false;
  }
  if (width == width_ && height == height_)
    return true;

  width_ = width;
  height_ = height;
  // The Noop backend deliberately has no back buffer and asserts if reset is
  // asked to recreate one. It still tracks logical dimensions so headless
  // render-command tests exercise the same device contract.
  if (!noop_)
    bgfx::reset(width_, height_, resetFlags());
  return true;
}

void BgfxGraphicsDevice::beginFrame(const std::uint32_t rgba) {
  if (!initialized_)
    return;
  bgfx::setViewRect(MainView, 0, 0, bgfx::BackbufferRatio::Equal);
  bgfx::setViewFrameBuffer(MainView, BGFX_INVALID_HANDLE);
  bgfx::setViewClear(MainView, BGFX_CLEAR_COLOR | BGFX_CLEAR_DEPTH, rgba, 1.0F,
                     0);
  bgfx::touch(MainView);
}

std::uint32_t BgfxGraphicsDevice::endFrame() {
  timings_ = {};
  if (!initialized_)
    return 0;
#if defined(__ANDROID__)
  // Diagnostics-only rate limiter: the flag suppresses a log per transition;
  // endFrame runs on the single render thread, so one slot per device is safe.
  static bool surfaceSkipLogged = false;
  if (!DemiAndroidSurfaceAvailable()) {
    if (!surfaceSkipLogged) {
      surfaceSkipLogged = true;
      deviceLogError(deviceLogMessage(
          "render",
          "bgfx::frame skipped because the Android surface is unavailable."));
    }
    return 0;
  }
  surfaceSkipLogged = false;
#endif
  const auto advanceFrame = [] {
    ProfileScope scope("Backend.frame_advance_wait");
    return bgfx::frame();
  };
  if (!profile_) {
    const auto frame = advanceFrame();
    advanceBgfxSubmissionSerial();
    completeBgfxReadbacks(frame);
    return frame;
  }
  const auto start = std::chrono::steady_clock::now();
  const auto frame = advanceFrame();
  advanceBgfxSubmissionSerial();
  completeBgfxReadbacks(frame);
  timings_.advanceMilliseconds = std::chrono::duration<double, std::milli>(
                                     std::chrono::steady_clock::now() - start)
                                     .count();
  timings_.submittedFrame = frame;
  const auto pipeline = takeBgfxPipelineStatistics(profileCallback_.get());
  if (pipeline.preparations > 0) {
    RuntimeProfiler::record("Graphics.pipeline_prepare",
                            pipeline.totalMilliseconds);
  }
  RuntimeProfiler::setGauge("Graphics.pipeline_preparations",
                            pipeline.preparations);
  RuntimeProfiler::setGauge("Graphics.pipeline_prepare_max_ms",
                            pipeline.maximumMilliseconds);
  timings_.width = width_;
  timings_.height = height_;
  timings_.vendorId = bgfx::getCaps()->vendorId;
  timings_.deviceId = bgfx::getCaps()->deviceId;
  const auto *stats = bgfx::getStats();
  if (!stats)
    return frame;
  timings_.gpuTimerAvailable = !noop_ && stats->gpuTimerFreq > 0 &&
                               stats->gpuTimeBegin >= 0 &&
                               stats->gpuTimeEnd > stats->gpuTimeBegin;
  if (stats->cpuTimeEnd > 0 && stats->cpuTimeEnd != lastCpuEnd_) {
    timings_.renderThreadMilliseconds = intervalMilliseconds(
        stats->cpuTimeBegin, stats->cpuTimeEnd, stats->cpuTimerFreq);
    timings_.waitRenderMilliseconds =
        ticksToMilliseconds(stats->waitRender, stats->cpuTimerFreq);
    timings_.waitSubmitMilliseconds =
        ticksToMilliseconds(stats->waitSubmit, stats->cpuTimerFreq);
    if (timings_.renderThreadMilliseconds)
      lastCpuEnd_ = stats->cpuTimeEnd;
  }
  if (timings_.gpuTimerAvailable) {
    timings_.gpuMilliseconds =
        gpuSamples_.consume(stats->gpuFrameNum, stats->gpuTimeBegin,
                            stats->gpuTimeEnd, stats->gpuTimerFreq);
    if (timings_.gpuMilliseconds) {
      timings_.gpuFrame = stats->gpuFrameNum;
      if (stats->viewStats != nullptr) {
        timings_.gpuViews.reserve(stats->numViews);
        for (std::uint16_t index = 0; index < stats->numViews; ++index) {
          const auto &view = stats->viewStats[index];
          auto timing = makeGraphicsGpuViewTiming(
              view.view, view.name, view.gpuFrameNum, stats->gpuFrameNum,
              view.gpuTimeBegin, view.gpuTimeEnd, stats->gpuTimerFreq,
              stats->gpuTimeBegin);
          if (timing) {
            timings_.gpuViews.push_back(std::move(*timing));
          }
        }
      }
    }
  }
  return frame;
}

bool BgfxGraphicsDevice::setMsaaSamples(int samples,std::string &error) {
  if(!initialized_) {error="Graphics device is not initialized";return false;}
  if(samples==0)samples=1;
  if(samples!=1 && samples!=2 && samples!=4 && samples!=8 && samples!=16) {
    error="Unsupported MSAA sample count";return false;
  }
  if(msaaSamples_!=samples) {
    msaaSamples_=samples;
    if(!noop_)bgfx::reset(width_,height_,resetFlags());
  }
  error.clear();return true;
}

std::uint32_t BgfxGraphicsDevice::resetFlags() const {
  auto flags = BGFX_RESET_MAXANISOTROPY |
               (vsync_ ? BGFX_RESET_VSYNC : BGFX_RESET_NONE);
  switch(msaaSamples_) {
  case 2: flags|=BGFX_RESET_MSAA_X2;break;
  case 4: flags|=BGFX_RESET_MSAA_X4;break;
  case 8: flags|=BGFX_RESET_MSAA_X8;break;
  case 16: flags|=BGFX_RESET_MSAA_X16;break;
  default: break;
  }
  return flags;
}

} // namespace demi::runtime::render
