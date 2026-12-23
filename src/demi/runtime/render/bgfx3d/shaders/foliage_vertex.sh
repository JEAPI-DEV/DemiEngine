#include "bgfx_shader.sh"
uniform vec4 u_viewPosition;
uniform vec4 u_foliageRay;
void main()
{
#ifdef DEMI_FOLIAGE_INSTANCED
    mat4 model = mtxFromCols(i_data0, i_data1, i_data2, i_data3);
#else
    mat4 model = u_model[0];
#endif
    // Matrix indexing changes meaning across GLSL/HLSL backends. Transform
    // basis vectors explicitly, including the translation, to keep bricks at
    // their authored positions for both ordinary and instanced submission.
    vec3 x = mul(model, vec4(1.0, 0.0, 0.0, 0.0)).xyz;
    vec3 y = mul(model, vec4(0.0, 1.0, 0.0, 0.0)).xyz;
    vec3 z = mul(model, vec4(0.0, 0.0, 1.0, 0.0)).xyz;
    vec3 root = mul(model, vec4(0.0, 0.0, 0.0, 1.0)).xyz - (x + y + z) * 0.5;
    vec3 position = a_position + vec3(0.5);
    vec3 world = root + x * position.x + y * position.y + z * position.z;
    vec3 cx = cross(y, z);
    vec3 cy = cross(z, x);
    vec3 cz = cross(x, y);
    float determinant = dot(x, cx);
    vec3 toCamera = u_viewPosition.xyz - root;
    vec3 camera = vec3(dot(cx, toCamera), dot(cy, toCamera), dot(cz, toCamera)) / determinant;
    if (u_foliageRay.w > 0.5)
    {
        vec3 direction = vec3(dot(cx, u_foliageRay.xyz), dot(cy, u_foliageRay.xyz), dot(cz, u_foliageRay.xyz)) / determinant;
        camera = position - normalize(direction) * 4.0;
    }
    v_localPos = position;
    v_localNormal = camera;
    v_voxelX = x;
    v_voxelY = y;
    v_voxelZ = z;
    v_voxelRoot = root;
    v_worldPos = world;
    v_relativePos = world - u_viewPosition.xyz;
    v_normal = a_normal;
    v_texcoord0 = vec2(0.0);
    v_color0 = vec4(1.0);
    gl_Position = mul(u_viewProj, vec4(world, 1.0));
}
