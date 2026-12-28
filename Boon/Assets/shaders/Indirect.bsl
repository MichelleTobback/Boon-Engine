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
        Output.Position = vec4(a_Position,0.0,1.0);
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
    Texture2D u_Depth(binding = 1);
    Texture2D u_DiffuseData(binding = 3);
    Texture2D u_SunData(binding = 4);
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
        vec4 Bounce;
        mat4 ProjectionView;
    };
    vec3 normalAt(vec2 uv)
    {
        vec2 xy = vec2(texture(u_DiffuseData,uv).a,texture(u_SunData,uv).a)*2.0-1.0;
        vec3 n = vec3(xy,1.0-abs(xy.x)-abs(xy.y));
        if (n.z < 0.0) n.xy = (1.0-abs(xy.yx))*vec2(xy.x<0.0 ? -1.0 : 1.0,xy.y<0.0 ? -1.0 : 1.0);
        return normalize(n);
    }

    vec3 worldPosition(vec2 uv, float z)
    {
        vec4 p = Atmosphere.InverseVP*vec4(vec3(uv,z)*2.0-1.0,1.0);
        return p.xyz/p.w;
    }

    void main()
    {
        vec2 size = vec2(textureSize(u_Depth,0));
        vec2 uv = (floor(Fragment.UV*size)+0.5)/size;
        float depth = texture(u_Depth,uv).r;
        if (depth >= 1.0) { Output.Color = vec4(0); return; }
        vec3 p = worldPosition(uv,depth);
        vec3 n = normalAt(uv);
        float span = length(worldPosition(uv+vec2(1.0/size.x,0),depth)-p);
        float radius = Atmosphere.Bounce.y;
        float pixels = clamp(radius/max(span,0.0001),1.0,96.0);
        vec3 sum = vec3(0);
        // Keep the sample pattern fixed so static cameras never shimmer.
        // Clamping the source limits speckle from small, very bright highlights.
        for (int i=0; i<20; ++i)
        {
            float fi = float(i)+0.5;
            float angle = fi*2.399963;
            vec2 offset = round(vec2(cos(angle),sin(angle))*(fi/20.0)*pixels);
            vec2 tap = uv+offset/size;
            if (any(lessThan(tap,vec2(0))) || any(greaterThanEqual(tap,vec2(1)))) continue;
            float z = texture(u_Depth,tap).r;
            if (z >= 1.0) continue;
            vec3 source = worldPosition(tap,z);
            vec3 delta = source-p;
            float dist = length(delta);
            if (dist < 0.01 || dist >= radius) continue;
            vec3 dir = delta/dist;
            float weight = max(dot(n,dir),0.0)*max(dot(normalAt(tap),-dir),0.0);
            if (weight <= 0.0) continue;
            // A surface behind the segment is harmless. Reject a nearer blocker.
            vec3 mid = (source+p)*0.5;
            vec4 clip = Atmosphere.ProjectionView*vec4(mid,1.0);
            vec2 screen = clip.xy/clip.w*0.5+0.5;
            float sceneZ = texture(u_Depth,screen).r;
            vec3 eye = Atmosphere.Eye.xyz;
            if (length(worldPosition(screen,sceneZ)-eye)+max(0.02,2.0*span) < length(mid-eye)) continue;
            weight *= (1.0-dist/radius)/(1.0+dist*dist);
            sum += min(texture(u_Color,tap).rgb,vec3(2))*weight;
        }
        Output.Color = vec4(sum*(3.0/20.0),length(p-Atmosphere.Eye.xyz));
    }
};
