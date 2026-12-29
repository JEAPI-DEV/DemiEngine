"""Execute the pinned backend's allocation recovery with deterministic Vulkan failures."""
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
PATCH = ROOT / "cmake/patches/apply_bgfx_vk_swapchain_allocation.cmake"
source_path = Path(sys.argv[1])
source = source_path.read_text()
start = source.index('\t\t\t// Demi swapchain allocation recovery:')
end = source.index('\n\t\t}\n\t}\n', start)
recovery = source[start:end]
original_block = '\t\t\tVK_CHECK(createAttachments(_commandBuffer) );\n\t\t\tVK_CHECK(createFrameBuffer() );'
guard_start = source.index('\t\t// Demi incomplete swapchain guard:')
guard_end = source.index('\t\tconst bool acquired =', guard_start)
guard = source[guard_start:guard_end]
swap_start = source.index('\t\t\t\tconst VkResult swapchainResult = createSwapChain();')
swap_end = source.index('\n\t\t\t}', swap_start)
swap = source[swap_start:swap_end]
original = source.replace(recovery, original_block).replace(guard, '').replace(swap, '\t\t\t\tVK_CHECK(createSwapChain() );')
primary_start = source.index('\t\t\t\t// Demi allocation ownership:')
primary_end = source.index('\t\t\t\tm_textureDeviceMem = {};', primary_start) + len('\t\t\t\tm_textureDeviceMem = {};')
primary = source[primary_start:primary_end]
resolve_start = source.index('\t\t\tif (VK_NULL_HANDLE != m_singleMsaaDeviceMem.mem)')
resolve_end = source.index('\t\t\tm_singleMsaaDeviceMem = {};', resolve_start) + len('\t\t\tm_singleMsaaDeviceMem = {};')
resolve = source[resolve_start:resolve_end]
original = original.replace(primary, '\t\t\t\ts_renderVK->recycleMemory(m_textureDeviceMem);').replace(resolve, '\t\t\ts_renderVK->recycleMemory(m_singleMsaaDeviceMem);')


PREFIX = r'''
#include <cassert>
#include <cstdint>
#include <vector>
using VkResult = int;
using VkCommandBuffer = int;
constexpr int VK_SUCCESS = 0, VK_ERROR_OUT_OF_DEVICE_MEMORY = -2;
constexpr uint32_t BGFX_RESET_MSAA_MASK = 7, BGFX_RESET_MSAA_SHIFT = 0;
#define VK_CHECK(call) call
#define BX_TRACE(...) (void)0
struct Cache { int evictions = 0; void evictAll() { ++evictions; } };
struct Renderer {
    int kicks = 0;
    int m_commandBuffer = 1;
    Cache m_memoryLru;
    void kick(bool wait) { assert(wait); ++kicks; ++m_commandBuffer; }
} renderer;
Renderer* s_renderVK = &renderer;
struct SwapChain {
    struct { uint32_t reset = 2; } m_resolution;
    std::vector<int> failures;
    std::vector<unsigned> samples;
    unsigned cursor = 0;
    int framebuffers = 0, releases = 0;
    int framebufferResult = VK_SUCCESS;
    bool complete = false, m_needPresent = true, m_needToRecreateSwapchain = false;
    VkResult createAttachments(VkCommandBuffer command) {
        assert(command == s_renderVK->m_commandBuffer);
        samples.push_back(m_resolution.reset & BGFX_RESET_MSAA_MASK);
        int result = cursor < failures.size() ? failures[cursor++] : VK_SUCCESS;
        complete = result == VK_SUCCESS;
        return result;
    }
    void releaseAttachments() { ++releases; complete = false; }
    VkResult createFrameBuffer() {
        ++framebuffers;
        return framebufferResult;
    }
    void releaseFrameBuffer() {}
    void update() {
        VkCommandBuffer _commandBuffer = s_renderVK->m_commandBuffer;
'''
SUFFIX = r'''
    }
};
int main() {
    SwapChain normal;
    normal.update();
    if (!normal.complete || normal.framebuffers != 1 || normal.samples != std::vector<unsigned>{2}) return 1;
    SwapChain cache;
    cache.failures = {-2, 0};
    cache.update();
    if (!cache.complete || cache.framebuffers != 1 || cache.samples != std::vector<unsigned>{2, 2}) return 2;
    SwapChain downgrade;
    downgrade.failures = {-2, -2, 0};
    downgrade.update();
    if (!downgrade.complete || downgrade.samples != std::vector<unsigned>{2, 2, 1}) return 3;
    SwapChain exhausted;
    exhausted.failures = {-2, -2, -2, -2};
    exhausted.update();
    if (exhausted.framebuffers || exhausted.complete || exhausted.m_needPresent || !exhausted.m_needToRecreateSwapchain) return 4;
    exhausted.update();
    if (!exhausted.complete || exhausted.framebuffers != 1) return 5;
    SwapChain otherError;
    otherError.failures = {-7};
    otherError.update();
    if (otherError.framebuffers || !otherError.m_needToRecreateSwapchain) return 6;
    SwapChain invalidFramebuffer;
    invalidFramebuffer.framebufferResult = -2;
    invalidFramebuffer.update();
    if (invalidFramebuffer.complete || invalidFramebuffer.m_needPresent || !invalidFramebuffer.m_needToRecreateSwapchain) return 7;
    return 0;
}
'''
with tempfile.TemporaryDirectory(prefix='demi-swapchain-allocation-') as directory:
    root = Path(directory)
    target = root / 'bgfx/src/renderer_vk.cpp'
    target.parent.mkdir(parents=True)
    target.write_text(original)
    command = ['cmake', '-DSOURCE_DIR=' + str(root), '-P', str(PATCH)]
    subprocess.run(command, check=True, capture_output=True)
    assert target.read_text() == source, 'Patch modified unrelated source'
    subprocess.run(command, check=True, capture_output=True)
    assert target.read_text() == source, 'Patch is not idempotent'
    for name, body in [('before', original_block), ('after', recovery)]:
        (root / (name + '.cpp')).write_text(PREFIX + body + SUFFIX)
    memory_prefix = r'''
#include <cstdint>
#include <vector>
constexpr int VK_NULL_HANDLE = 0, VK_IMAGE_ASPECT_NONE = 0, VK_IMAGE_LAYOUT_UNDEFINED = 0;
constexpr int BGFX_SAMPLER_INTERNAL_SHARED = 1, kColorResource = 0;
#define BGFX_PROFILER_SCOPE(...) (void)0
void videoDecoderDestroy(void*) {}
struct Memory { int mem = 0; };
struct TextureVK;
struct Handle { uint16_t idx; };
struct Renderer {
    struct { void removeExternal(Handle) {} } m_cmd;
    TextureVK* m_textures = nullptr;
    std::vector<int> recycled;
    void release(int& handle) { handle = 0; }
    void recycleMemory(Memory allocation) { recycled.push_back(allocation.mem); }
} renderer;
Renderer* s_renderVK = &renderer;
struct TextureVK {
    void* m_videoDecoder = nullptr;
    struct { void destroy() {} } m_readback;
    int m_flags = 0, m_textureImage = 0, m_singleMsaaImage = 0;
    int m_aspectFlags = 0, m_currentImageLayout = 0, m_currentSingleMsaaImageLayout = 0;
    Memory m_textureDeviceMem, m_singleMsaaDeviceMem;
    void destroy() {
'''
    memory_suffix = r'''
    }
};
int main() {
    TextureVK texture;
    texture.m_textureImage = 5;
    texture.m_textureDeviceMem.mem = 101;
    texture.m_singleMsaaImage = 6;
    texture.m_singleMsaaDeviceMem.mem = 102;
    texture.destroy();
    if (texture.m_textureDeviceMem.mem || texture.m_singleMsaaDeviceMem.mem) return 1;
    // vkCreateImage succeeded, vkAllocateMemory failed without writing its output.
    texture.m_textureImage = 7;
    texture.destroy();
    if (renderer.recycled != std::vector<int>{101, 102}) return 2;
    texture.m_textureImage = 8;
    texture.m_textureDeviceMem.mem = 103;
    texture.destroy();
    texture.destroy();
    return renderer.recycled == std::vector<int>{101, 102, 103} ? 0 : 3;
}
'''
    for name, text in [('memory_before', original), ('memory_after', source)]:
        begin = text.index('void TextureVK::destroy()')
        begin = text.index('{', begin) + 1
        finish = text.index('\n\t}\n', begin)
        (root / (name + '.cpp')).write_text(memory_prefix + text[begin:finish] + memory_suffix)
    (root / 'CMakeLists.txt').write_text('cmake_minimum_required(VERSION 3.20)\nproject(SwapchainRegression LANGUAGES CXX)\nset(CMAKE_CXX_STANDARD 20)\nadd_executable(before before.cpp)\nadd_executable(after after.cpp)\nadd_executable(memory_before memory_before.cpp)\nadd_executable(memory_after memory_after.cpp)\n')
    build = root / 'build'
    subprocess.run(['cmake', '-S', str(root), '-B', str(build), '-DCMAKE_CXX_COMPILER=' + sys.argv[2]], check=True, capture_output=True)
    subprocess.run(['cmake', '--build', str(build)], check=True, capture_output=True)
    suffix = '.exe' if sys.platform == 'win32' else ''
    assert subprocess.run([str(build / ('before' + suffix))], capture_output=True).returncode != 0, 'Unpatched code unexpectedly handled allocation failures'
    subprocess.run([str(build / ('after' + suffix))], check=True)
    assert subprocess.run([str(build / ('memory_before' + suffix))]).returncode != 0
    subprocess.run([str(build / ('memory_after' + suffix))], check=True)
    drifted = original.replace(original_block, original_block.replace('createAttachments', 'changedAttachments'))
    target.write_text(drifted)
    assert subprocess.run(command, capture_output=True).returncode != 0
    assert target.read_text() == drifted, 'Patch partially wrote drifted upstream source'
print('Vulkan swapchain allocation recovery passed')
