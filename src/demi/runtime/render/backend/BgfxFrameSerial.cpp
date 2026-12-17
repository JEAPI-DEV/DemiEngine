#include "demi/runtime/render/backend/BgfxFrameSerial.h"
#include "demi/runtime/render/backend/GpuResources.h"
#include <algorithm>
namespace demi::runtime::render {
namespace {
std::uint64_t submissionSerial = 0;
std::uint64_t contextSerial = 0;
bool contextActive = false;
std::size_t clearPaletteUsed = 0;
std::vector<std::shared_ptr<TextureReadback>> pendingReadbacks;
} // namespace
void retainBgfxReadback(std::shared_ptr<TextureReadback> readback) {
  pendingReadbacks.push_back(std::move(readback));
}
void completeBgfxReadbacks(std::uint32_t completedFrame) {
  std::erase_if(pendingReadbacks, [completedFrame](const auto &readback) {
    if (static_cast<std::int32_t>(completedFrame - readback->readyFrame) < 0) {
      return false;
    }
    readback->status = TextureReadbackStatus::Ready;
    return true;
  });
}
std::uint64_t bgfxSubmissionSerial() { return submissionSerial; }
void advanceBgfxSubmissionSerial() {
  ++submissionSerial;
  clearPaletteUsed = 0;
}
std::uint64_t bgfxContextSerial() { return contextSerial; }
bool bgfxSubmissionContextActive() { return contextActive; }
void beginBgfxSubmissionContext() {
  ++contextSerial;
  contextActive = true;
  clearPaletteUsed = 0;
}
void endBgfxSubmissionContext() {
  // Called after bgfx::shutdown joins native rendering; no destination buffer
  // can still be written when the context releases these final references.
  for (const auto &readback : pendingReadbacks) {
    readback->status = TextureReadbackStatus::Cancelled;
  }
  pendingReadbacks.clear();
  contextActive = false;
  clearPaletteUsed = 0;
}
std::optional<std::uint8_t> reserveBgfxClearPalette(std::size_t count) {
  if (!contextActive || count > UINT8_MAX - clearPaletteUsed) {
    return std::nullopt;
  }
  const auto first = static_cast<std::uint8_t>(clearPaletteUsed);
  clearPaletteUsed += count;
  return first;
}
} // namespace demi::runtime::render
