$input v_color0, v_texcoord0

#include "bgfx_shader.sh"
#include "demi_underwater.sh"

SAMPLER2D(s_postColor, 0);
uniform vec4 u_colorAdjust;
uniform vec4 u_tint;
uniform vec4 u_bloomFade;
uniform vec4 u_fadeColor;

vec3 decodeDisplayColor(vec3 color)
{
    color = max(color, vec3(0.0));
    return mix(color / 12.92, pow((color + 0.055) / 1.055, vec3(2.4)),
               step(vec3(0.04045), color));
}

vec3 encodeDisplayColor(vec3 color)
{
    color = max(color, vec3(0.0));
    return mix(color * 12.92,
               1.055 * pow(color, vec3(1.0 / 2.4)) - 0.055,
               step(vec3(0.0031308), color));
}

// ACES fitted curve from the real-time approximation published by Stephen
// Hill. Grading stays in linear light, then the result is encoded once for the
// ordinary UNORM target used by the 3D renderer.
vec3 toneMapACES(vec3 color)
{
    // Explicit rows avoid matrix-constructor orientation differences between
    // shader backends. Both transforms preserve the neutral RGB axis.
    vec3 inputColor = vec3(
        dot(vec3(0.59719, 0.35458, 0.04823), color),
        dot(vec3(0.07600, 0.90834, 0.01566), color),
        dot(vec3(0.02840, 0.13383, 0.83777), color));
    vec3 numerator = inputColor * (inputColor + 0.0245786) - 0.000090537;
    vec3 denominator = inputColor * (0.983729 * inputColor + 0.4329510) + 0.238081;
    vec3 fitted = numerator / denominator;
    return max(vec3(
        dot(vec3(1.60475, -0.53108, -0.07367), fitted),
        dot(vec3(-0.10208, 1.10813, -0.00605), fitted),
        dot(vec3(-0.00327, -0.07276, 1.07602), fitted)), vec3(0.0));
}

void main()
{
    vec2 uv = v_texcoord0;
#if BGFX_SHADER_LANGUAGE_GLSL
    uv.y = 1.0 - uv.y;
#endif
    vec4 source = texture2D(s_postColor, uv) * v_color0;
    source.rgb = underwaterComposite(source.rgb, uv, v_texcoord0);
    // Presentation for MSAA or render scaling receives display colors that
    // have already been shaded. Only enabled grading applies the filmic curve.
    if (u_bloomFade.w < 0.5)
    {
        gl_FragColor = source;
        return;
    }
    vec3 color = decodeDisplayColor(source.rgb) * exp2(u_colorAdjust.x);
    float luminance = dot(color, vec3(0.2126, 0.7152, 0.0722));
    color = mix(vec3(luminance), color, u_colorAdjust.z);
    color = (color - 0.5) * u_colorAdjust.y + 0.5;
    float bloomMask = max(luminance - u_bloomFade.y, 0.0);
    color += color * bloomMask * u_bloomFade.x;
    float edge = smoothstep(0.2, 0.75, length(v_texcoord0 - vec2(0.5)));
    color *= 1.0 - edge * u_colorAdjust.w;
    color *= u_tint.rgb;
    color = mix(color, decodeDisplayColor(u_fadeColor.rgb),
                clamp(u_bloomFade.z * u_fadeColor.a, 0.0, 1.0));
    gl_FragColor = vec4(encodeDisplayColor(toneMapACES(color)), source.a);
}
