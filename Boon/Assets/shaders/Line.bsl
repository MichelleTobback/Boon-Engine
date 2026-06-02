stage Vertex
{
input:
    vec3 a_Position;
    vec4 a_Color;

output:
    vec4 Color;

public:
    Uniform Camera(binding = 0)
    {
        mat4 ViewProjection;
    };

    void main()
    {
        Fragment.Color = a_Color;
        Output.Position = Camera.ViewProjection * vec4(a_Position, 1.0);
    }
};

stage Fragment
{
input:
    vec4 Color;

output:
    vec4 Color;
    int ID;

    void main()
    {
        Output.Color = Fragment.Color;
        Output.ID = -1;
    }
};