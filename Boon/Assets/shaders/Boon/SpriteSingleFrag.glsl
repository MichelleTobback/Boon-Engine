in vec4 v_Color;
in vec2 v_TexCoord;

layout(location = 0) out vec4 o_Color;
layout(location = 1) out int o_Id;

// @texture u_Texture 0
uniform sampler2D u_Texture;

// @ubo Object 1
layout(std140) uniform Object
{
    mat4 u_world;
    int u_ID;
};

vec4 Boon_SampleSpriteTexture()
{
    return v_Color * texture(u_Texture, v_TexCoord);
}

void Boon_OutputSprite(vec4 color)
{
    if (color.a == 0.0)
        discard;

    o_Color = color;
    o_Id = u_ID;
}