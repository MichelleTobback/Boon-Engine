stage Vertex
{
input:
    vec2 a_Position;
output:
    vec2 UV;
public:
    void main()
    {
        Fragment.UV = a_Position * 0.5 + 0.5;
        Output.Position = vec4(a_Position, 0.0, 1.0);
    }
};
stage Fragment
{
input:
    vec2 UV;
output:
    vec4 Color;
public:
    Texture2D u_Color(binding = 0);
    Uniform Atmosphere(binding = 7)
    {
        mat4 InverseVP;
        vec4 Eye;
        vec4 Sky;
        vec4 Fog;
        vec4 Height;
        vec4 Tone;
        vec4 Tint;
        vec4 Effects;
        vec4 Flags;
    };
    Uniform Filter(binding = 8)
    {
        vec4 Direction;
    };

    void main()
    {
        vec2 delta = Filter.Direction.xy / vec2(textureSize(u_Color,0));
        vec3 result = vec3(0);
        float sum = 0.0;
        for (int i = -5; i <= 5; ++i)
        {
            float weight = exp(-float(i*i)*0.1);
            vec3 c = texture(u_Color,Fragment.UV + delta*float(i)*(1.0+Filter.Direction.z)).rgb;
            if (Filter.Direction.z > 0.5)
            {
                float peak = max(max(c.r,c.g),c.b);
                c *= max(peak-Atmosphere.Effects.y,0.0)/max(peak,0.001);
            }
            result += c*weight;
            sum += weight;
        }
        Output.Color = vec4(result/sum,1);
    }
};
