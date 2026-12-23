vec4 v_color0    : COLOR0;
vec3 v_normal    : NORMAL;
vec2 v_texcoord0 : TEXCOORD0;
vec3 v_worldPos  : TEXCOORD1;
vec3 v_relativePos : TEXCOORD2;
float v_terrainBlend : TEXCOORD5;
vec3 v_localPos : TEXCOORD3;
vec3 v_localNormal : TEXCOORD4;

vec3 a_position  : POSITION;
vec3 a_normal    : NORMAL;
vec4 a_color0    : COLOR0;
vec2 a_texcoord0 : TEXCOORD0;
vec4 a_indices   : BLENDINDICES;
vec4 a_weight    : BLENDWEIGHT;
vec4 i_data0     : TEXCOORD4;
vec4 i_data1     : TEXCOORD5;
vec4 i_data2     : TEXCOORD6;
vec4 i_data3     : TEXCOORD7;
vec4 i_data4     : TEXCOORD3;

vec3 v_voxelX : TEXCOORD6;
vec3 v_voxelY : TEXCOORD7;
vec3 v_voxelZ : TEXCOORD8;
vec3 v_voxelRoot : TEXCOORD9;
