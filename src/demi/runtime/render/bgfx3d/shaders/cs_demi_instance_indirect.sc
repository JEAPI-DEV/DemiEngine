#include "bgfx_compute.sh"

// Count read-only at compute stage 0, indirect command write-only at stage 1.
BUFFER_RO(instanceCount, uint, 0);
BUFFER_WO(indirectDraws, uvec4, 1);

// x: index count, y: first index, z: vertex offset, w: first instance.
uniform vec4 u_drawParams;

NUM_THREADS(1, 1, 1)
void main()
{
	uint count = instanceCount[0];
	drawIndexedIndirect(
		indirectDraws,
		0u,
		uint(u_drawParams.x),
		count,
		uint(u_drawParams.y),
		uint(u_drawParams.z),
		uint(u_drawParams.w));
}
