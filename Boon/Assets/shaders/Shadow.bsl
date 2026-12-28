stage Vertex
{
input:
    vec3 a_Position;
    vec3 a_Normal;
    vec2 a_TexCoord;
    vec4 a_Tangent;
    vec4 a_Joints;
    vec4 a_Weights;
output:
    vec2 UV;
public:
    Uniform Lighting(binding = 4)
    {
        mat4 LightVP;
    };
    Uniform Object(binding = 1)
    {
        mat4 World;
        int ID;
        int HasNormals;
        int Skinned;
        int TextureMask;
        vec4 Tint;
        vec4 Surface;
        vec4 Emission;
    };

    Uniform Instances(binding = 6)
    {
        mat4 Worlds[128];
        vec4 Tints[128];
        ivec4 IDs[128];
    };
    Uniform Skin(binding = 5)
    {
        mat4 Bones[128];
    };

    void main()
    {
        mat4 model = Object.World;
        if (Object.Skinned == 2) model = Instances.Worlds[gl_InstanceID];
        if (Object.Skinned == 1)
        {
            ivec4 joints = ivec4(a_Joints);
            mat4 pose = Skin.Bones[joints.x] * a_Weights.x + Skin.Bones[joints.y] * a_Weights.y
                      + Skin.Bones[joints.z] * a_Weights.z + Skin.Bones[joints.w] * a_Weights.w;
            model = model * pose;
        }
        Fragment.UV = a_TexCoord;
        Output.Position = Lighting.LightVP * model * vec4(a_Position, 1.0);
    }
};
stage Fragment
{
input:
    vec2 UV;
public:
    Texture2D u_Albedo(binding = 0);
    Uniform Object(binding = 1)
    {
        mat4 World;
        int ID;
        int HasNormals;
        int Skinned;
        int TextureMask;
        vec4 Tint;
        vec4 Surface;
        vec4 Emission;
    };

    void main()
    {
        if (Object.Surface.z > 0.5 && Object.Emission.w >= 0.0)
        {
            float alpha = Object.Tint.a;
            if ((Object.TextureMask & 1) != 0) alpha *= texture(u_Albedo, Fragment.UV).a;
            if (alpha < Object.Emission.w) discard;
        }
    }
};
