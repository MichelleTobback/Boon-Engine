stage Vertex
{
input:
    vec3 a_Position;
    vec4 a_Color;
    vec2 a_TexCoord;

output:
    vec4 Color;
    vec2 TexCoord;

public:
    Uniform Camera(binding = 0)
    {
        mat4 ViewProjection;
    };

    Uniform Object(binding = 1)
    {
        mat4 World;
        int ID;
    };

    void main()
    {
        Fragment.Color = a_Color;
        Fragment.TexCoord = a_TexCoord;

        Output.Position = Camera.ViewProjection * Object.World * vec4(a_Position, 1.0);
    }
};

stage Fragment
{
input:
    vec4 Color;
    vec2 TexCoord;

output:
    vec4 Color;
    int ID;

public:
    Texture2D u_Texture(binding = 0);

    Uniform Object(binding = 1)
    {
        mat4 World;
        int ID;
    };

    void main()
    {
        vec4 texColor = Fragment.Color * texture(u_Texture, Fragment.TexCoord);

        if (texColor.a == 0.0)
            discard;

        Output.Color = texColor;
        Output.ID = Object.ID;
    }
};