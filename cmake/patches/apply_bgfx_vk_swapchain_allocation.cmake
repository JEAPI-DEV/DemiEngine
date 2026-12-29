# Retire old swapchain allocations before replacements, retry memory pressure
# with progressively fewer samples, and never acquire an incomplete framebuffer.
if(NOT DEFINED SOURCE_DIR)
  message(FATAL_ERROR "SOURCE_DIR is required")
endif()
set(target_file "${SOURCE_DIR}/bgfx/src/renderer_vk.cpp")
file(READ "${target_file}" source)
function(replace_exact original replacement)
  string(FIND "${source}" "${replacement}" patched)
  if(NOT patched EQUAL -1)
    return()
  endif()
  string(REPLACE "${original}" "" probe "${source}")
  string(LENGTH "${source}" before)
  string(LENGTH "${probe}" after)
  string(LENGTH "${original}" width)
  math(EXPR removed "${before} - ${after}")
  if(NOT removed EQUAL width)
    message(FATAL_ERROR "Pinned bgfx swapchain allocation code changed; review the patch")
  endif()
  string(REPLACE "${original}" "${replacement}" source "${source}")
  set(source "${source}" PARENT_SCOPE)
endfunction()
set(original "\t\t\tVK_CHECK(createAttachments(_commandBuffer) );\n\t\t\tVK_CHECK(createFrameBuffer() );")
set(replacement [=[
			// Demi swapchain allocation recovery: old attachments are GPU-retired
			// before replacing them. Their cached memory can still occupy VRAM.
			s_renderVK->kick(true);
			_commandBuffer = s_renderVK->m_commandBuffer;
			VkResult attachmentResult = createAttachments(_commandBuffer);
			bool cacheRetried = false;
			while (attachmentResult == VK_ERROR_OUT_OF_DEVICE_MEMORY)
			{
				releaseAttachments();
				s_renderVK->kick(true);
				s_renderVK->m_memoryLru.evictAll();
				s_renderVK->kick(true);
				_commandBuffer = s_renderVK->m_commandBuffer;
				if (cacheRetried)
				{
					const uint32_t samples = (m_resolution.reset & BGFX_RESET_MSAA_MASK) >> BGFX_RESET_MSAA_SHIFT;
					if (samples == 0)
					{
						break;
					}
					m_resolution.reset = (m_resolution.reset & ~BGFX_RESET_MSAA_MASK)
						| ((samples - 1) << BGFX_RESET_MSAA_SHIFT);
					BX_TRACE("Swapchain memory pressure: retrying with fewer MSAA samples.");
				}
				cacheRetried = true;
				attachmentResult = createAttachments(_commandBuffer);
			}
			if (attachmentResult != VK_SUCCESS)
			{
				releaseAttachments();
				m_needPresent = false;
				m_needToRecreateSwapchain = true;
				return;
			}
			const VkResult framebufferResult = createFrameBuffer();
			if (framebufferResult != VK_SUCCESS)
			{
				releaseFrameBuffer();
				releaseAttachments();
				m_needPresent = false;
				m_needToRecreateSwapchain = true;
			}
]=])
string(STRIP "${replacement}" replacement)
# STRIP removes indentation at the first line; restore the pinned tabs.
set(replacement "\t\t\t${replacement}")
replace_exact("${original}" "${replacement}")
replace_exact(
  "\t\tconst bool acquired = m_swapChain.acquire(_commandBuffer, _block);"
  "\t\t// Demi incomplete swapchain guard: retry on a later reset, never submit null attachments.\n\t\tif (VK_NULL_HANDLE == m_swapChain.m_backBufferFrameBuffer[0])\n\t\t{\n\t\t\tm_needPresent = false;\n\t\t\treturn false;\n\t\t}\n\n\t\tconst bool acquired = m_swapChain.acquire(_commandBuffer, _block);")
# A failed swapchain creation must not fall through to attachment creation.
replace_exact(
  "\t\t\t\tVK_CHECK(createSwapChain() );"
  "\t\t\t\tconst VkResult swapchainResult = createSwapChain();\n\t\t\t\tif (swapchainResult != VK_SUCCESS)\n\t\t\t\t{\n\t\t\t\t\tm_needPresent = false;\n\t\t\t\t\tm_needToRecreateSwapchain = true;\n\t\t\t\t\treturn;\n\t\t\t\t}")
# Failed allocation may leave the output handle untouched. A reused TextureVK
# must not retain an allocation which its previous destroy already recycled.
replace_exact(
  "\t\t\t\ts_renderVK->recycleMemory(m_textureDeviceMem);"
  "\t\t\t\t// Demi allocation ownership: recycle exactly once, including partial creation.\n\t\t\t\tif (VK_NULL_HANDLE != m_textureDeviceMem.mem)\n\t\t\t\t{\n\t\t\t\t\ts_renderVK->recycleMemory(m_textureDeviceMem);\n\t\t\t\t}\n\t\t\t\tm_textureDeviceMem = {};")
replace_exact(
  "\t\t\ts_renderVK->recycleMemory(m_singleMsaaDeviceMem);"
  "\t\t\tif (VK_NULL_HANDLE != m_singleMsaaDeviceMem.mem)\n\t\t\t{\n\t\t\t\ts_renderVK->recycleMemory(m_singleMsaaDeviceMem);\n\t\t\t}\n\t\t\tm_singleMsaaDeviceMem = {};")
file(READ "${target_file}" previous)
if(NOT source STREQUAL previous)
  file(WRITE "${target_file}" "${source}")
endif()
