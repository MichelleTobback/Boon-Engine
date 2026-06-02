#vert
#version 300 es
precision highp float;
precision highp int;

layout(location = 0) in vec3 a_Position;
layout(location = 1) in vec4 a_Color;

out vec4 v_Color;

// @ubo Camera 0
layout(std140) uniform Camera
{
    mat4 u_ViewProjection;
};

void main()
{
    v_Color = a_Color;
    gl_Position = u_ViewProjection * vec4(a_Position, 1.0);
}

#frag
#version 300 es
precision highp float;
precision highp int;

in vec4 v_Color;

layout(location = 0) out vec4 o_Color;
layout(location = 1) out int o_Id;

void main()
{
    o_Color = v_Color;
    o_Id = -1;
}