#ifndef DEMI_FOLIAGE_VOLUME_TRACE
#define DEMI_FOLIAGE_VOLUME_TRACE
uniform vec4 u_foliageGrid;
uniform vec4 u_foliageAtlas;
// Exact voxel-boundary traversal; no fixed world-distance step or hardware RT.
vec4 traceFoliageVolume(vec3 origin, vec3 target, vec3 axisX, vec3 axisY,
    vec3 axisZ, vec3 root, out vec3 world, out vec3 normal, out float deviceDepth)
{
    world = vec3(0.0);
    normal = vec3(0.0, 1.0, 0.0);
    deviceDepth = 1.0;
    vec3 ray = normalize(target - origin);
    vec3 directionSign = mix(vec3(-1.0), vec3(1.0), step(vec3(0.0), ray));
    vec3 inverseRay = directionSign / max(abs(ray), vec3(0.000001));
    vec3 a = -origin * inverseRay;
    vec3 b = (vec3(1.0) - origin) * inverseRay;
    vec3 entering = min(a, b);
    vec3 leaving = max(a, b);
    float start = max(max(entering.x, entering.y), entering.z);
    float end = min(min(leaving.x, leaving.y), leaving.z);
    if (end < max(start, 0.0))
        discard;
    float distance = max(start, 0.0);
    vec3 position = clamp(origin + ray * (distance + 0.000001), vec3(0.0), vec3(0.999999));
    vec3 cell = floor(position * u_foliageGrid.xyz);
    vec3 delta = abs(inverseRay) / u_foliageGrid.xyz;
    vec3 nextBoundary = (cell + step(vec3(0.0), ray)) / u_foliageGrid.xyz;
    vec3 nextDistance = (nextBoundary - origin) * inverseRay;
    // If the first cell is occupied, the hit is on the entry slab. Using
    // -ray here made that cell's lighting follow the camera as it moved.
    vec3 localNormal = entering.x >= entering.y && entering.x >= entering.z
        ? vec3(-directionSign.x, 0.0, 0.0)
        : (entering.y >= entering.z ? vec3(0.0, -directionSign.y, 0.0)
                                   : vec3(0.0, 0.0, -directionSign.z));
    // At most Nx+Ny+Nz cells can be crossed in a brick (each axis <= 64).
    for (int iteration = 0; iteration < 192; ++iteration)
    {
        vec2 uv = (vec2(cell.x + 0.5, cell.z * u_foliageGrid.y + cell.y + 0.5) +
                   u_foliageAtlas.xy) * u_foliageAtlas.zw;
        vec4 voxelColor = texture2DLod(s_texColor, uv, 0.0);
        if (voxelColor.a > 0.5)
        {
            vec3 hit = origin + ray * distance;
            world = root + axisX * hit.x + axisY * hit.y + axisZ * hit.z;
            vec3 nx = cross(axisY, axisZ);
            vec3 ny = cross(axisZ, axisX);
            vec3 nz = cross(axisX, axisY);
            float handedness = dot(axisX, nx) < 0.0 ? -1.0 : 1.0;
            normal = normalize(handedness * (nx * localNormal.x + ny * localNormal.y + nz * localNormal.z));
            vec4 clip = mul(u_viewProj, vec4(world, 1.0));
            float depth = clip.z / clip.w;
            deviceDepth = u_foliageGrid.w > 0.5 ? depth * 0.5 + 0.5 : depth;
            return voxelColor;
        }
        if (nextDistance.x <= nextDistance.y && nextDistance.x <= nextDistance.z)
        {
            distance = nextDistance.x;
            nextDistance.x += delta.x;
            cell.x += directionSign.x;
            localNormal = vec3(-directionSign.x, 0.0, 0.0);
        }
        else if (nextDistance.y <= nextDistance.z)
        {
            distance = nextDistance.y;
            nextDistance.y += delta.y;
            cell.y += directionSign.y;
            localNormal = vec3(0.0, -directionSign.y, 0.0);
        }
        else
        {
            distance = nextDistance.z;
            nextDistance.z += delta.z;
            cell.z += directionSign.z;
            localNormal = vec3(0.0, 0.0, -directionSign.z);
        }
        if (distance > end || any(lessThan(cell, vec3(0.0))) || any(greaterThanEqual(cell, u_foliageGrid.xyz)))
            break;
    }
    discard;
    return vec4(0.0);
}
#endif
