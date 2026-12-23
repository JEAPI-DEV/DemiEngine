#ifndef DEMI_MESH_WIND_SH
#define DEMI_MESH_WIND_SH

// Strength is a world-space displacement bound. The low-frequency gust is
// spatially coherent across a tree or grass patch, while the smaller detail
// term keeps neighboring instances from moving as a rigid sheet. All built-in
// static passes share this function, including shadow and depth.
uniform vec4 u_meshWind;
uniform vec4 u_meshWindShape;

vec3 demiMeshWind(vec3 worldPosition, vec3 root, float localHeight,
                  vec2 localUv, vec3 localNormal)
{
    float heightWeight = clamp(localHeight / max(u_meshWind.z, 0.000001), 0.0, 1.0);
    if (u_meshWind.x <= 0.0 || heightWeight <= 0.0)
        return worldPosition;

    float time = u_meshWind.w * u_meshWind.y * 6.28318530718;
    float rootPhase = dot(root.xz, vec2(0.173, 0.317));
    float gustPhase = dot(worldPosition.xz, vec2(0.021, 0.017)) + time * 0.75;
    float gust = 0.55 + 0.45 * sin(gustPhase);
    float detailPhase = dot(worldPosition.xz, vec2(0.19, 0.23)) + time * 2.7;
    float detail = sin(detailPhase + rootPhase * 1.7);
    float bend = u_meshWind.x * heightWeight * heightWeight *
                 (u_meshWindShape.x * gust * sin(rootPhase + time) +
                  u_meshWindShape.y * detail);
    vec2 direction = vec2(0.8, 0.6);
    direction += 0.18 * vec2(sin(gustPhase * 0.7), cos(gustPhase * 0.9));
    direction = direction / max(length(direction), 0.000001);
    vec2 leafPhase = localUv * vec2(17.0, 31.0) + root.xz * 0.11;
    float leafTime = time * u_meshWindShape.w;
    float leafFlutter = sin(leafPhase.x + leafTime) *
                        cos(leafPhase.y - leafTime * 0.68);
    vec2 leafNormal = localNormal.xz;
    float leafNormalLength = length(leafNormal);
    if (leafNormalLength > 0.000001)
        leafNormal /= leafNormalLength;
    else
        leafNormal = direction;
    float flutter = u_meshWind.x * heightWeight *
                    (u_meshWindShape.z * leafFlutter +
                     0.6 * u_meshWindShape.z * detail);
    vec3 displacement = vec3(direction.x, 0.0, direction.y) * bend +
                        vec3(leafNormal.x, 0.35 * leafFlutter, leafNormal.y) * flutter;
    // Visibility expands bounds by wind_strength. Shape controls must never
    // displace vertices outside that bound, including combined bend/flutter.
    float displacementLength = length(displacement);
    displacement *= min(1.0, u_meshWind.x / max(displacementLength, 0.000001));
    return worldPosition + displacement;
}

#endif
