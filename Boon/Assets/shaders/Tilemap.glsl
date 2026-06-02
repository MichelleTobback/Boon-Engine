#vert

#version 300 es
precision highp float;
precision highp int;

// @vertex vec3 a_Position
// @vertex vec4 a_Color
// @vertex vec2 a_TexCoord

// @ubo Camera 0
// @ubo Object 1

layout(location = 0) in vec3 a_Position;
layout(location = 1) in vec4 a_Color;
layout(location = 2) in vec2 a_TexCoord;

out vec4 v_Color;
out vec2 v_TexCoord;

layout(std140) uniform Camera
{
    mat4 u_ViewProjection;
};

layout(std140) uniform Object
{
    mat4 u_world;
    int u_ID;
};

void main()
{
    v_Color = a_Color;
    v_TexCoord = a_TexCoord;

    gl_Position = u_ViewProjection * u_world * vec4(a_Position, 1.0);
}

#frag

#version 300 es
precision highp float;
precision highp int;

// @texture u_Texture 0

#include "Boon/SpriteSingleFrag.glsl"

void main()
{
    vec4 texColor = Boon_SampleSpriteTexture();
    Boon_OutputSprite(texColor);
}