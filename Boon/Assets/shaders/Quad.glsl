#vert

#version 300 es
precision highp float;
precision highp int;

// @vertex vec3 a_Position
// @vertex vec4 a_Color
// @vertex vec2 a_TexCoord
// @vertex float a_TexIndex
// @vertex float a_TilingFactor
// @vertex int a_ID

// @ubo Camera 0

layout(location = 0) in vec3 a_Position;
layout(location = 1) in vec4 a_Color;
layout(location = 2) in vec2 a_TexCoord;
layout(location = 3) in float a_TexIndex;
layout(location = 4) in float a_TilingFactor;
layout(location = 5) in int a_ID;

out vec4 v_Color;
out vec2 v_TexCoord;
out float v_TilingFactor;
flat out float v_TexIndex;
flat out int v_ID;

layout(std140) uniform Camera
{
    mat4 u_ViewProjection;
};

void main()
{
    v_Color = a_Color;
    v_TexCoord = a_TexCoord;
    v_TilingFactor = a_TilingFactor;
    v_TexIndex = a_TexIndex;
    v_ID = a_ID;

    gl_Position = u_ViewProjection * vec4(a_Position, 1.0);
}

#frag

#version 300 es
precision highp float;
precision highp int;

// @texture_array u_Textures 0 32

#include "Boon/SpriteBatchFrag.glsl"

void main()
{
    vec4 texColor = Boon_SampleSpriteTexture();
    Boon_OutputSprite(texColor);
}