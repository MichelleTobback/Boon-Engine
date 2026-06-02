stage Vertex
{
input:
    vec3 a_Position;
    vec4 a_Color;
    vec2 a_TexCoord;
    float a_TexIndex;
    float a_TilingFactor;
    int a_ID;

output:
    vec4 Color;
    vec2 TexCoord;
    float TilingFactor;
    flat float TexIndex;
    flat int ID;

public:
    Uniform Camera(binding = 0)
    {
        mat4 ViewProjection;
    };

    void main()
    {
        Fragment.Color = a_Color;
        Fragment.TexCoord = a_TexCoord;
        Fragment.TilingFactor = a_TilingFactor;
        Fragment.TexIndex = a_TexIndex;
        Fragment.ID = a_ID;

        Output.Position = Camera.ViewProjection * vec4(a_Position, 1.0);
    }
};

stage Fragment
{
input:
    vec4 Color;
    vec2 TexCoord;
    float TilingFactor;
    flat float TexIndex;
    flat int ID;

output:
    vec4 Color;
    int ID;

public:
    Texture2DArray u_Textures(binding = 0, count = 16);

    void main()
    {
        vec4 texColor = Fragment.Color;

        switch (int(Fragment.TexIndex))
        {
            case  0: texColor *= texture(u_Textures[ 0], Fragment.TexCoord * Fragment.TilingFactor); break;
            case  1: texColor *= texture(u_Textures[ 1], Fragment.TexCoord * Fragment.TilingFactor); break;
            case  2: texColor *= texture(u_Textures[ 2], Fragment.TexCoord * Fragment.TilingFactor); break;
            case  3: texColor *= texture(u_Textures[ 3], Fragment.TexCoord * Fragment.TilingFactor); break;
            case  4: texColor *= texture(u_Textures[ 4], Fragment.TexCoord * Fragment.TilingFactor); break;
            case  5: texColor *= texture(u_Textures[ 5], Fragment.TexCoord * Fragment.TilingFactor); break;
            case  6: texColor *= texture(u_Textures[ 6], Fragment.TexCoord * Fragment.TilingFactor); break;
            case  7: texColor *= texture(u_Textures[ 7], Fragment.TexCoord * Fragment.TilingFactor); break;
            case  8: texColor *= texture(u_Textures[ 8], Fragment.TexCoord * Fragment.TilingFactor); break;
            case  9: texColor *= texture(u_Textures[ 9], Fragment.TexCoord * Fragment.TilingFactor); break;
            case 10: texColor *= texture(u_Textures[10], Fragment.TexCoord * Fragment.TilingFactor); break;
            case 11: texColor *= texture(u_Textures[11], Fragment.TexCoord * Fragment.TilingFactor); break;
            case 12: texColor *= texture(u_Textures[12], Fragment.TexCoord * Fragment.TilingFactor); break;
            case 13: texColor *= texture(u_Textures[13], Fragment.TexCoord * Fragment.TilingFactor); break;
            case 14: texColor *= texture(u_Textures[14], Fragment.TexCoord * Fragment.TilingFactor); break;
            case 15: texColor *= texture(u_Textures[15], Fragment.TexCoord * Fragment.TilingFactor); break;
        }

        if (texColor.a == 0.0)
            discard;

        Output.Color = texColor;
        Output.ID = Fragment.ID;
    }
};