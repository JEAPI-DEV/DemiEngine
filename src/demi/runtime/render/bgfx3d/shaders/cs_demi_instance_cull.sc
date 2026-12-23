#include "bgfx_compute.sh"

// Source records are 80 bytes: mat4 model + vec4 bounds(xyz center, w radius).
// Visible records are 64 bytes: mat4 model.
BUFFER_RO(sourceRecords, vec4, 0);
BUFFER_WO(indirectDraws, uvec4, 1);
BUFFER_WO(visibleRecords, vec4, 2);
BUFFER_RW(instanceCounter, uint, 3);

// x: source count, y: index count, z: first index, w: vertex offset.
uniform vec4 u_cullParams;
// Six frustum planes in world space: xyz normal, w distance.
// A negative bounds radius skips all plane tests.
uniform vec4 u_cullPlanes[6];

SHARED uint s_visibleCount;

NUM_THREADS(64, 1, 1)
void main()
{
	int thread = int(gl_LocalInvocationIndex);
	if (thread == 0)
	{
		s_visibleCount = 0u;
	}
	barrier();

	int sourceCount = int(u_cullParams.x);
	for (int base = 0; base < sourceCount; base += 64)
	{
		int index = base + thread;
		if (index < sourceCount)
		{
			int source = index * 5;
			vec4 bounds = sourceRecords[source + 4];
			bool visible = true;
			if (bounds.w >= 0.0)
			{
				for (int planeIndex = 0; planeIndex < 6 && visible; ++planeIndex)
				{
					vec4 plane = u_cullPlanes[planeIndex];
					float distance = dot(plane.xyz, bounds.xyz) + plane.w;
					if (distance < -bounds.w)
					{
						visible = false;
					}
				}
			}
			if (visible)
			{
				uint slot;
				atomicFetchAndAdd(s_visibleCount, 1u, slot);
				int target = int(slot) * 4;
				visibleRecords[target + 0] = sourceRecords[source + 0];
				visibleRecords[target + 1] = sourceRecords[source + 1];
				visibleRecords[target + 2] = sourceRecords[source + 2];
				visibleRecords[target + 3] = sourceRecords[source + 3];
			}
		}
	}
	barrier();

	if (thread == 0)
	{
		uint count = s_visibleCount;
		instanceCounter[0] = count;
		drawIndexedIndirect(
			indirectDraws,
			0u,
			uint(u_cullParams.y),
			count,
			uint(u_cullParams.z),
			uint(u_cullParams.w),
			0u);
	}
}
