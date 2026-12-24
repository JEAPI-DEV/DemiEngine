#include "bgfx_compute.sh"

// Immutable source: four matrix columns and a world-space bounding sphere.
BUFFER_RO(sourceRecords, vec4, 0);
BUFFER_RO(selectionWords, uint, 1);
BUFFER_WO(visibleRecords, vec4, 2);
BUFFER_RW(instanceCounter, uint, 3);

// Source count, minimum squared root distance, maximum squared root distance,
// distance filter enabled. A zero maximum distance disables that limit.
uniform vec4 u_cullParams;
uniform vec4 u_cullPlanes[6];
// W selects the exact renderer projection test instead of generic planes.
uniform vec4 u_cullCamera;
// XYZ is the independent LOD origin; W enables the source ownership mask.
uniform vec4 u_cullLodPosition;
// Forward/near, right/half-width, up/half-height,
// far/perspective/horizontal-radius-scale/vertical-radius-scale.
uniform vec4 u_cullView[4];
uniform vec4 u_cullHullOrigin;
uniform vec4 u_cullHullPlanes[8];

SHARED uint s_visibleCount;
SHARED uint s_outputBase;

NUM_THREADS(64, 1, 1)
void main()
{
    uint thread = gl_LocalInvocationIndex;
    if (thread == 0u)
    {
        s_visibleCount = 0u;
    }
    barrier();

    uint index = gl_GlobalInvocationID.x;
    bool visible = index < uint(u_cullParams.x);
    if (visible && u_cullLodPosition.w > 0.5)
    {
        visible = (selectionWords[index / 32u] & (1u << (index % 32u))) != 0u;
    }
    uint source = index * 5u;
    if (visible)
    {
        vec4 bounds = sourceRecords[source + 4u];
        if (u_cullParams.w > 0.5)
        {
            vec3 delta = sourceRecords[source + 3u].xyz - u_cullLodPosition.xyz;
            float distanceSquared = dot(delta, delta);
            visible = distanceSquared >= u_cullParams.y &&
                (u_cullParams.z <= 0.0 || distanceSquared < u_cullParams.z);
        }
        if (visible && bounds.w >= 0.0)
        {
            if (u_cullCamera.w > 0.5)
            {
                vec3 relative = bounds.xyz - u_cullCamera.xyz;
                float depth = dot(relative, u_cullView[0].xyz);
                float scale = u_cullView[3].y > 0.5 ? max(depth, 0.0) : 1.0;
                visible = depth + bounds.w >= u_cullView[0].w &&
                    depth - bounds.w <= u_cullView[3].x &&
                    abs(dot(relative, u_cullView[1].xyz)) <=
                        u_cullView[1].w * scale + bounds.w * u_cullView[3].z &&
                    abs(dot(relative, u_cullView[2].xyz)) <=
                        u_cullView[2].w * scale + bounds.w * u_cullView[3].w;
            }
            else
            {
                for (int planeIndex = 0; planeIndex < 6 && visible; ++planeIndex)
                {
                    vec4 plane = u_cullPlanes[planeIndex];
                    visible = dot(plane.xyz, bounds.xyz) + plane.w >= -bounds.w;
                }
            }
            // Receiver hulls use outward camera-relative planes. Float GPU
            // arithmetic needs a conservative tolerance versus the CPU's
            // double-intermediate test, especially on translated worlds.
            for (int planeIndex = 0; planeIndex < int(u_cullHullOrigin.w) && visible; ++planeIndex)
            {
                vec4 plane = u_cullHullPlanes[planeIndex];
                vec3 relative = bounds.xyz - u_cullHullOrigin.xyz;
                float distance = dot(plane.xyz, relative);
                float radiusMargin = bounds.w * 1.0000009536743164;
                float roundoff = 0.0000009536743164 *
                    (dot(abs(plane.xyz), abs(bounds.xyz) + abs(u_cullHullOrigin.xyz)) +
                     abs(plane.w) + bounds.w + 1.0);
                visible = distance <= plane.w + radiusMargin + roundoff;
            }
        }
    }
    uint localSlot = 0u;
    if (visible)
    {
        atomicFetchAndAdd(s_visibleCount, 1u, localSlot);
    }
    barrier();
    if (thread == 0u)
    {
        s_outputBase = 0u;
        if (s_visibleCount > 0u)
        {
            atomicFetchAndAdd(instanceCounter[0], s_visibleCount, s_outputBase);
        }
    }
    barrier();
    if (visible)
    {
        uint target = (s_outputBase + localSlot) * 4u;
        visibleRecords[target + 0u] = sourceRecords[source + 0u];
        visibleRecords[target + 1u] = sourceRecords[source + 1u];
        visibleRecords[target + 2u] = sourceRecords[source + 2u];
        visibleRecords[target + 3u] = sourceRecords[source + 3u];
    }
}
