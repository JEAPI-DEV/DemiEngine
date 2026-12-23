#include "bgfx_shader.sh"
#include "demi_performance_debug.sh"

#ifdef DEMI_ANALYTIC_DEPTH_OUTPUT
#define gl_FragColor gl_FragData[0]
#endif

#if BGFX_SHADER_LANGUAGE_ESSL == 100
// GLES 2 fragment floats need explicit highp for narrow GGX peaks.
precision highp float;
#define DEMI_GGX_PRECISION highp
#else
#define DEMI_GGX_PRECISION
#endif

#ifndef DEMI_TERRAIN
SAMPLER2D(s_texColor, 0);
#endif
SAMPLER2D(s_shadowMap, 1);
uniform vec4 u_shadowX[4];
uniform vec4 u_shadowY[4];
uniform vec4 u_shadowZ[4];
// Per cascade: normalized bias, nominal near depth, far depth, world texel size.
uniform vec4 u_shadowParams[4];
// Phase (off/receive/cast), active cast index, cascade count, blend fraction.
uniform vec4 u_shadowConfig;
// Atlas columns/rows, signed texel size (negative = hard), local flip V.
uniform vec4 u_shadowAtlas;
uniform vec4 u_shadowSplits;
uniform vec4 u_shadowCamera;
uniform vec4 u_lightDirection;
uniform vec4 u_lightColor;
uniform vec4 u_ambientColor;
uniform vec4 u_fogColor;
// Start distance, inverse span, enabled, reserved.
uniform vec4 u_fogRange;
uniform vec4 u_tint;
uniform vec4 u_alphaCutoff;
uniform vec4 u_debugMode;
uniform vec4 u_viewPosition;
// x metallic, y roughness; opacity is applied to u_tint alpha on the CPU.
uniform vec4 u_metalRough;
#ifndef DEMI_DIRECTIONAL_ONLY
SAMPLER2D(s_lightData, 2);
// Number of records, texture width and height. Four RGBA texels per record.
uniform vec4 u_lightData;
vec4 readLightTexel(float index)
{
    vec2 coordinate = vec2(mod(index, u_lightData.y), floor(index / u_lightData.y));
    return texture2DLod(s_lightData, (coordinate + vec2(0.5)) / u_lightData.yz, 0.0);
}
#endif

// Base-color textures and authored colors use display sRGB. The 3D target is
// an ordinary UNORM target (also used by the editor), so transfer conversion
// belongs here, not on the backbuffer where it would affect HUD colors too.
vec3 decodeColor(vec3 color)
{
    color = max(color, vec3(0.0));
    return mix(color / 12.92, pow((color + 0.055) / 1.055, vec3(2.4)),
               step(vec3(0.04045), color));
}

vec3 encodeColor(vec3 color)
{
    color = max(color, vec3(0.0));
    return mix(color * 12.92, 1.055 * pow(color, vec3(1.0 / 2.4)) - 0.055,
               step(vec3(0.0031308), color));
}

// Ordered screen-space threshold in [0, 1) for dithered LOD crossfades.
float orderedDitherThreshold(vec2 position)
{
    vec2 cell = floor(position);
    float coarse = fract(cell.x * 0.5 + cell.y * cell.y * 0.75);
    vec2 halfCell = floor(cell * 0.5);
    float fine = fract(halfCell.x * 0.5 + halfCell.y * halfCell.y * 0.75);
    return fine * 0.25 + coarse;
}

#ifdef DEMI_TERRAIN
// Palette colours use the same transfer functions as ordinary mesh materials.
#include "demi_terrain_material.sh"
#endif
#ifdef DEMI_MESH_PBR
#include "demi_pbr_material.sh"
#endif

// Direct Cook-Torrance lighting: GGX distribution, height-correlated Smith
// visibility and Schlick Fresnel, following Filament's standard model:
// https://google.github.io/filament/main/filament.html#material-system/standard-model
// There is no environment lighting or reflection probe here.
DEMI_GGX_PRECISION vec3 directSurfaceLight(
    DEMI_GGX_PRECISION vec3 baseColor, DEMI_GGX_PRECISION vec3 normal,
    DEMI_GGX_PRECISION vec3 viewDirection,
    DEMI_GGX_PRECISION vec3 lightDirection, DEMI_GGX_PRECISION float metallic,
    DEMI_GGX_PRECISION float roughness)
{
    DEMI_GGX_PRECISION float nl = max(dot(normal, lightDirection), 0.0);
    DEMI_GGX_PRECISION float nv = dot(normal, viewDirection);
    if (nl <= 0.0 || nv <= 0.0) return vec3(0.0);
    DEMI_GGX_PRECISION vec3 halfway = viewDirection + lightDirection;
    DEMI_GGX_PRECISION vec3 halfVector = halfway / max(length(halfway), 0.000001);
    DEMI_GGX_PRECISION float nh = max(dot(normal, halfVector), 0.0);
    DEMI_GGX_PRECISION float vh = max(dot(viewDirection, halfVector), 0.0);
    DEMI_GGX_PRECISION float alpha = roughness * roughness;
    DEMI_GGX_PRECISION float alpha2 = alpha * alpha;
    // The cross product avoids cancellation in 1 - NoH^2 at highlight peaks.
    // At roughness .04 and NoH=1 the denominator is 2.56e-6, so a broad
    // 1e-4 clamp would erase the highlight. ESSL 100 uses highp here.
    DEMI_GGX_PRECISION vec3 normalCrossHalf = cross(normal, halfVector);
    DEMI_GGX_PRECISION float ggxDenominator = dot(normalCrossHalf, normalCrossHalf) + nh * nh * alpha2;
    DEMI_GGX_PRECISION float ggxRatio = alpha / max(ggxDenominator, 0.00000001);
    DEMI_GGX_PRECISION float distribution = ggxRatio * ggxRatio / 3.14159265;
    nv = max(nv, 0.0001);
    DEMI_GGX_PRECISION float correlatedView = nl * sqrt(nv * nv * (1.0 - alpha2) + alpha2);
    DEMI_GGX_PRECISION float correlatedLight = nv * sqrt(nl * nl * (1.0 - alpha2) + alpha2);
    DEMI_GGX_PRECISION float visibility = 0.5 / max(correlatedView + correlatedLight, 0.0001);
    DEMI_GGX_PRECISION vec3 f0 = mix(vec3(0.04), baseColor, metallic);
    DEMI_GGX_PRECISION vec3 fresnel = f0 + (vec3(1.0) - f0) * pow(1.0 - vh, 5.0);
    DEMI_GGX_PRECISION vec3 specular = distribution * visibility * fresnel;
    DEMI_GGX_PRECISION vec3 diffuse = (vec3(1.0) - fresnel) * (1.0 - metallic) * baseColor / 3.14159265;
    return (diffuse + specular) * nl;
}

float compareShadowTap(int cascade, vec2 tap, float receiverDepth)
{
    float texel = abs(u_shadowAtlas.z);
    tap = clamp(tap, vec2(texel * 0.5), vec2(1.0 - texel * 0.5));
    vec2 tile = vec2(mod(float(cascade), u_shadowAtlas.x), floor(float(cascade) / u_shadowAtlas.x));
    if (u_shadowAtlas.w < 0.5)
        tile.y = u_shadowAtlas.y - 1.0 - tile.y;
    vec2 atlasUv = (tile + tap) / u_shadowAtlas.xy;
    // Shadow targets have one mip level. Explicit LOD avoids requesting quad
    // derivatives after cutout rejection, without changing their filtering.
    vec4 encoded = texture2DLod(s_shadowMap, atlasUv, 0.0);
    float stored = dot(encoded, vec4(1.0, 1.0/255.0, 1.0/65025.0, 1.0/16581375.0));
    return step(receiverDepth, stored);
}

#include "demi_shadow_receiver.sh"

float cascadeVisibility(int cascade, vec4 worldPosition, vec3 worldDx,
                        vec3 worldDy, vec3 normal, float diffuse)
{
    // Sampling can cross onto a neighboring facet. Bound normal offset by
    // the nominal filter half-width: 0.5 texels for hard, 1.5 for 3x3 PCF.
    // Freeze this offset across the receiver's taps: it translates the local
    // plane without changing the geometric depth gradient below.
    float filterRadius = u_shadowAtlas.z < 0.0 ? 0.5 : 1.5;
    float normalDistance = receiverNormalOffsetDistance(
        u_shadowParams[cascade].w, diffuse, filterRadius);
    vec4 receiver = vec4(worldPosition.xyz + normal * normalDistance, 1.0);
    vec2 uv = vec2(dot(u_shadowX[cascade], receiver), dot(u_shadowY[cascade], receiver));
    if (u_shadowAtlas.w > 0.5) uv.y = 1.0 - uv.y;
    float depth = dot(u_shadowZ[cascade], receiver);
    // Receiver-plane correction prevents broad PCF footprints self-shadowing
    // sloped surfaces. Compute derivatives before coverage branches.
    vec2 uvDx = vec2(dot(u_shadowX[cascade].xyz, worldDx), dot(u_shadowY[cascade].xyz, worldDx));
    vec2 uvDy = vec2(dot(u_shadowX[cascade].xyz, worldDy), dot(u_shadowY[cascade].xyz, worldDy));
    if (u_shadowAtlas.w > 0.5)
    {
        uvDx.y = -uvDx.y;
        uvDy.y = -uvDy.y;
    }
    vec2 dz = vec2(dot(u_shadowZ[cascade].xyz, worldDx), dot(u_shadowZ[cascade].xyz, worldDy));
    vec2 gradient = receiverPlaneDepthGradient(uvDx, uvDy, dz);
    if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0 || depth < 0.0 || depth > 1.0)
    {
        return 1.0;
    }
    float texel = abs(u_shadowAtlas.z);
    float compareDepth = depth - u_shadowParams[cascade].x * (2.0 - diffuse);
    if (u_shadowAtlas.z < 0.0)
    {
        vec2 tap = (floor(uv / texel) + 0.5) * texel;
        return compareShadowTap(cascade, tap, compareDepth + dot(gradient, tap - uv));
    }
    // Continuous 3x3 bilinear PCF, regrouped as 16 weighted comparisons.
    // Never interpolate packed depth bytes themselves or sample another tile.
    vec2 position = uv / texel - 0.5;
    vec2 base = floor(position);
    vec2 fraction = fract(position);
    vec4 weightsX = vec4(1.0 - fraction.x, 1.0, 1.0, fraction.x);
    vec4 weightsY = vec4(1.0 - fraction.y, 1.0, 1.0, fraction.y);
    float visibility = 0.0;
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 4; ++x)
        {
            vec2 tap = clamp((base + vec2(float(x - 1), float(y - 1)) + 0.5) * texel,
                             vec2(texel * 0.5), vec2(1.0 - texel * 0.5));
            visibility += weightsX[x] * weightsY[y] * compareShadowTap(cascade, tap,
                compareDepth + dot(gradient, tap - uv)) / 9.0;
        }
    return visibility;
}

vec4 encodedShadowDepth(vec4 worldPosition)
{
    float depth = dot(u_shadowZ[int(u_shadowConfig.y)], worldPosition);
    vec4 packedDepth = fract(clamp(depth, 0.0, 0.999999) *
                        vec4(1.0, 255.0, 65025.0, 16581375.0));
    return packedDepth - packedDepth.yzww * vec4(1.0/255.0, 1.0/255.0, 1.0/255.0, 0.0);
}

vec4 capturedLinearDepth(vec3 worldPosition)
{
    // Internal optical capture: YZW is the camera forward direction,
    // viewPosition.W is inverse far clip. Public debug modes remain 0..7.
    // Authored target offsets encode a direction and may have any length.
    // Optical consumers reconstruct eye-space metres with a unit forward.
    vec3 forward = u_debugMode.yzw / max(length(u_debugMode.yzw), 0.0001);
    float depth = dot(worldPosition - u_viewPosition.xyz, forward);
    return vec4(clamp(depth * u_viewPosition.w, 0.0, 1.0), 0.0, 0.0, 1.0);
}

#ifdef DEMI_FOLIAGE_VOLUME
#include "demi_foliage_volume.sh"
#endif

void main()
{
    vec3 surfaceWorldPosition = v_worldPos;
    vec3 surfaceRelativePosition = v_relativePos;
    vec3 surfaceVertexNormal = v_normal;
#ifdef DEMI_FOLIAGE_VOLUME
    float volumeDepth;
    vec4 volumeAlbedo = traceFoliageVolume(v_localNormal, v_localPos,
        v_voxelX, v_voxelY, v_voxelZ, v_voxelRoot,
        surfaceWorldPosition, surfaceVertexNormal, volumeDepth);
    gl_FragDepth = volumeDepth;
    surfaceRelativePosition = surfaceWorldPosition - u_viewPosition.xyz;
#endif
#ifdef DEMI_ANALYTIC_DEPTH_OUTPUT
    // The same discard paths below control color and analytic depth coverage.
    gl_FragData[1] = capturedLinearDepth(surfaceWorldPosition);
#endif
    // Receiver-plane derivatives require the complete fragment quad. Capture
    // them before per-pixel material culling or alpha cutout discards lanes.
    vec4 worldPosition = vec4(surfaceWorldPosition, 1.0);
#ifdef DEMI_TERRAIN_OPAQUE
    // Uniform opaque coverage is enforced by raster culling. A shadow caster
    // needs no material lookups or normal-frame derivatives. This branch is
    // draw-uniform, so receiving fragments still have complete derivative quads.
    if (u_debugMode.x > 7.5)
    {
        gl_FragColor = capturedLinearDepth(surfaceWorldPosition);
        return;
    }
    if (u_shadowConfig.x < -0.5)
    {
        gl_FragColor = encodedShadowDepth(worldPosition);
        return;
    }
#endif
    // Subtract the view origin before interpolation, not here: absolute-world
    // interpolation loses the small pixel differences on translated scenes.
    vec3 worldDx = dFdx(surfaceRelativePosition);
    vec3 worldDy = dFdy(surfaceRelativePosition);
#ifdef DEMI_TERRAIN
    vec4 surfaceParameters;
    vec3 receiverNormal = normalize(surfaceVertexNormal);
    vec3 lightingNormal;
    float occlusion;
    vec3 emissive;
    vec3 localDx = dFdx(v_localPos);
    vec3 localDy = dFdy(v_localPos);
    vec4 albedo = terrainSurface(v_texcoord0, gl_FrontFacing, v_terrainBlend,
        localDx, localDy, worldDx, worldDy, receiverNormal, v_localPos, v_localNormal,
        length(surfaceRelativePosition), surfaceParameters, lightingNormal, occlusion, emissive);
#elif defined(DEMI_MESH_PBR)
    vec4 surfaceParameters = u_metalRough;
    vec3 receiverNormal = pbrNormalize(surfaceVertexNormal, vec3(0.0, 1.0, 0.0));
    // Thin foliage has two visible sides. Orient its shading frame toward the
    // viewer before evaluating reflected and transmitted light.
    if (u_pbrFoliage.x > 0.0 && dot(receiverNormal, u_viewPosition.xyz - surfaceWorldPosition) < 0.0)
    {
        receiverNormal = -receiverNormal;
    }
    vec3 lightingNormal = receiverNormal;
    float occlusion = 1.0;
    vec3 emissive = vec3(0.0);
    PbrSamplingCoordinates materialCoordinates = pbrSamplingCoordinates(
        v_texcoord0, v_localPos, v_localNormal);
    vec4 mappedAlbedo = pbrSampleMap(s_texColor, u_metalRough.w > 0.5, materialCoordinates);
    vec4 albedo = vec4(mappedAlbedo.rgb * decodeColor(u_tint.rgb) * decodeColor(v_color0.rgb),
                      mappedAlbedo.a * u_tint.a * v_color0.a);
    // Derivatives were captured with the complete quad. Reject coverage before
    // normal/scalar maps and lighting; later reads use explicit gradients.
    if (albedo.a < u_alphaCutoff.x)
    {
        discard;
    }
    // Casting and depth capture need only the same albedo coverage.

    if (u_shadowConfig.x >= -0.5 && u_debugMode.x < 7.5)
    {
        lightingNormal = pbrSurfaceNormal(receiverNormal, worldDx, worldDy, materialCoordinates);
        if (u_pbrMapFlags.y > 0.5)
            surfaceParameters.y = pbrSampleMap(s_pbrRoughness, false, materialCoordinates).r;
        if (u_pbrMapFlags.z > 0.5)
            surfaceParameters.x = pbrSampleMap(s_pbrMetallic, false, materialCoordinates).r;
        if (u_pbrMapFlags.w > 0.5)
            occlusion = mix(1.0, clamp(pbrSampleMap(s_pbrOcclusion, false, materialCoordinates).r, 0.0, 1.0), u_pbrFoliage.y);
        if (u_pbrMapFlags2.y > 0.5)
            emissive = pbrSampleMap(s_pbrEmissive, u_pbrMapFlags2.w > 0.5, materialCoordinates).rgb;
    }
#else
    vec4 surfaceParameters = u_metalRough;
#ifdef DEMI_FOLIAGE_VOLUME
    vec4 sampledAlbedo = volumeAlbedo;
#else
    vec4 sampledAlbedo = texture2D(s_texColor, v_texcoord0);
#endif
    // Color image variants decode before hardware filtering. Presentation
    // RenderTargets retain display-sRGB contents and need one shader decode.
    vec3 imageColor = u_metalRough.w > 0.5
                   ? decodeColor(sampledAlbedo.rgb) : sampledAlbedo.rgb;
    vec4 albedo = vec4(imageColor * decodeColor(v_color0.rgb) * decodeColor(u_tint.rgb),
                      sampledAlbedo.a * v_color0.a * u_tint.a);
#endif
#if !defined(DEMI_TERRAIN_OPAQUE) && !defined(DEMI_MESH_PBR)
    if (albedo.a < u_alphaCutoff.x)
    {
        discard;
    }
#endif
    // Optional dithered LOD crossfade. u_alphaCutoff.z enables the test;
    // positive y keeps the low threshold fraction, negative y keeps the high
    // fraction. Zero disables it, matching ordinary draws.
    if (u_alphaCutoff.z > 0.5)
    {
        float threshold = orderedDitherThreshold(gl_FragCoord.xy);
        if (u_alphaCutoff.y > 0.0)
        {
            if (threshold >= u_alphaCutoff.y)
                discard;
        }
        else if (threshold < 1.0 + u_alphaCutoff.y)
        {
            discard;
        }
    }

    if (u_debugMode.x > 7.5)
    {
        // Ordinary cutouts and mixed terrain culling already established
        // coverage; no lighting, normal maps or shadow filtering is required.
        gl_FragColor = capturedLinearDepth(surfaceWorldPosition);
        return;
    }
    if (u_shadowConfig.x < -0.5)
    {
        gl_FragColor = encodedShadowDepth(worldPosition);
        return;
    }

#if defined(DEMI_MESH_PBR) || defined(DEMI_TERRAIN)
    vec3 normal = lightingNormal;
#else
    float normalLength = length(surfaceVertexNormal);
    vec3 normal = surfaceVertexNormal / max(normalLength, 0.0001);
    vec3 receiverNormal = normal;
#endif
    vec3 directionalVector = -u_lightDirection.xyz;
    vec3 directionalDirection = directionalVector /
                                max(length(directionalVector), 0.0001);
    float diffuse = max(dot(normal, directionalDirection), 0.0);
    float receiverDiffuse = max(dot(receiverNormal, directionalDirection), 0.0);
    float visibility = 1.0;
#if !(DEMI_PERFORMANCE_DEBUG && DEMI_PERFORMANCE_DEBUG_DISABLE_SHADOW_RECEIVE)
    if (u_shadowConfig.x > 0.5)
    {
        float viewDepth = dot(u_shadowCamera, worldPosition);
        int cascade = 0;
        if (viewDepth > u_shadowSplits.x && u_shadowConfig.z > 1.5) cascade = 1;
        if (viewDepth > u_shadowSplits.y && u_shadowConfig.z > 2.5) cascade = 2;
        if (viewDepth > u_shadowSplits.z && u_shadowConfig.z > 3.5) cascade = 3;
        visibility = cascadeVisibility(cascade, worldPosition, worldDx, worldDy, receiverNormal, receiverDiffuse);
        float farDepth = u_shadowParams[cascade].z;
        float blendWidth = max((farDepth - u_shadowParams[cascade].y) * u_shadowConfig.w, 0.00001);
        float blend = smoothstep(farDepth - blendWidth, farDepth, viewDepth);
        if (cascade + 1 < int(u_shadowConfig.z))
        {
            if (blend > 0.0)
                visibility = mix(visibility, cascadeVisibility(cascade + 1, worldPosition, worldDx, worldDy, receiverNormal, receiverDiffuse), blend);
        }
        else
            visibility = mix(visibility, 1.0, blend);
        if (viewDepth < 0.0 || viewDepth > farDepth) visibility = 1.0;
    }
#endif
    DEMI_GGX_PRECISION vec3 baseColor = albedo.rgb;
    DEMI_GGX_PRECISION float metallic = clamp(surfaceParameters.x, 0.0, 1.0);
    DEMI_GGX_PRECISION float roughness = clamp(surfaceParameters.y, 0.04, 1.0);
    DEMI_GGX_PRECISION vec3 toView = u_viewPosition.xyz - surfaceWorldPosition;
    DEMI_GGX_PRECISION vec3 viewDirection = toView / max(length(toView), 0.0001);
    vec3 lighting = u_ambientColor.rgb +
                    u_lightColor.rgb * u_lightDirection.w * diffuse * visibility;
    vec3 shadedColor = baseColor * u_ambientColor.rgb * (1.0 - metallic);
#if defined(DEMI_MESH_PBR) || defined(DEMI_TERRAIN)
    shadedColor *= occlusion;
#endif
    shadedColor += u_lightColor.rgb * u_lightDirection.w * visibility *
                   directSurfaceLight(baseColor, normal, viewDirection,
                                      directionalDirection, metallic, roughness);
#ifdef DEMI_MESH_PBR
    shadedColor += u_lightColor.rgb * u_lightDirection.w * visibility *
                   pbrFoliageLight(baseColor, normal, viewDirection, directionalDirection, metallic);
#endif
#ifndef DEMI_DIRECTIONAL_ONLY
#ifdef DEMI_TERRAIN
    if (surfaceParameters.z < 1.0)
#else
    if (surfaceParameters.z < 0.5)
#endif
    for (int ii = 0; ii < int(u_lightData.x); ++ii)
    {
        float offset = float(ii) * 4.0;
        vec4 positionRange = readLightTexel(offset);
        vec4 colorIntensity = readLightTexel(offset + 1.0);
        vec4 directionOuter = readLightTexel(offset + 2.0);
        vec4 coneType = readLightTexel(offset + 3.0);
        vec3 lightDirection;
        float attenuation = 1.0;
        if (coneType.y > 1.5)
        {
            lightDirection = -directionOuter.xyz / max(length(directionOuter.xyz), 0.0001);
        }
        else
        {
            vec3 toLight = positionRange.xyz - surfaceWorldPosition;
            float distanceToLight = length(toLight);
            if (distanceToLight >= positionRange.w)
                continue;
            lightDirection = toLight / max(distanceToLight, 0.0001);
            attenuation = max(1.0 - distanceToLight / max(positionRange.w, 0.0001), 0.0);
            attenuation *= attenuation;
            if (coneType.y > 0.5)
            {
                vec3 spotDirection = directionOuter.xyz / max(length(directionOuter.xyz), 0.0001);
                float cone = dot(-lightDirection, spotDirection);
                attenuation *= smoothstep(directionOuter.w, coneType.x, cone);
            }
        }
        vec3 irradiance = colorIntensity.rgb * colorIntensity.w * attenuation;
        lighting += irradiance * max(dot(normal, lightDirection), 0.0);
        shadedColor += irradiance * directSurfaceLight(
            baseColor, normal, viewDirection, lightDirection, metallic, roughness);
#ifdef DEMI_MESH_PBR
        shadedColor += irradiance * pbrFoliageLight(baseColor, normal, viewDirection, lightDirection, metallic);
#endif
    }
#endif
#ifdef DEMI_TERRAIN
    shadedColor = mix(shadedColor, baseColor,
                      clamp(surfaceParameters.z, 0.0, 1.0));
#else
    if (surfaceParameters.z > 0.5)
        shadedColor = baseColor;
#endif
#if defined(DEMI_MESH_PBR) || defined(DEMI_TERRAIN)
    shadedColor += emissive;
#endif
    if (u_debugMode.x > 0.5 && u_debugMode.x < 1.5)
    {
        gl_FragColor = vec4(normal * 0.5 + 0.5, 1.0);
    }
    else if (u_debugMode.x > 1.5 && u_debugMode.x < 2.5)
    {
        vec2 cell = floor(fract(v_texcoord0) * 10.0);
        float checker = mod(cell.x + cell.y, 2.0);
        vec3 uvColor = mix(vec3(0.08), vec3(0.92), checker);
        if (v_texcoord0.x < 0.0 || v_texcoord0.y < 0.0 ||
            v_texcoord0.x > 1.0 || v_texcoord0.y > 1.0)
            uvColor = vec3(1.0, 0.1, 0.1);
        gl_FragColor = vec4(uvColor, 1.0);
    }
    else if (u_debugMode.x > 2.5 && u_debugMode.x < 3.5)
    {
        gl_FragColor = vec4(vec3(albedo.a), 1.0);
    }
    else if (u_debugMode.x > 3.5 && u_debugMode.x < 4.5)
    {
        gl_FragColor = vec4(lighting, 1.0);
    }
    else if (u_debugMode.x > 4.5 && u_debugMode.x < 5.5)
    {
        gl_FragColor = vec4(0.12, 0.015, 0.0, 0.12);
    }
    else if (u_debugMode.x > 5.5)
    {
        gl_FragColor = u_debugMode.y > 0.5
            ? vec4(0.1, 0.9, 0.2, 1.0)
            : vec4(0.95, 0.15, 0.1, 1.0);
    }
    else
    {
        float fogAmount = clamp((length(toView) - u_fogRange.x) * u_fogRange.y, 0.0, 1.0);
        fogAmount = fogAmount * fogAmount * (3.0 - 2.0 * fogAmount) * u_fogRange.z;
        gl_FragColor = vec4(encodeColor(mix(shadedColor, u_fogColor.rgb, fogAmount)), albedo.a);
    }
}
