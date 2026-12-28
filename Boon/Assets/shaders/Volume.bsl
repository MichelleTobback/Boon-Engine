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
    Texture2D u_Depth(binding = 1);
    Texture2D u_Shadow(binding = 6);
    Uniform Lighting(binding = 4)
    {
        mat4 LightVP;
        vec4 Info;
        vec4 PositionType[16];
        vec4 DirectionCone[16];
        vec4 PowerRange[16];
        vec4 Views[16];
        mat4 Matrices[12];
        vec4 Splits;
        vec4 Forward;
        vec4 ShadowParams;
        vec4 Physical[16];
    };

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
        vec4 Volume;
        mat4 WorldToBox[4];
        vec4 BoxColor[4];
        vec4 BoxEdge;
    };
    float attenuation(int i, float dist, float reach)
    {
        float x = min(dist/reach,1.0);
        if (Lighting.Physical[i].y < 0.5) return (1.0-x)*(1.0-x);
        float radius = Lighting.Physical[i].x;
        float window = 1.0-x*x*x*x;
        return window*window/max(dist*dist,radius*radius);
    }

    int shadowTile(int i, vec3 position)
    {
        vec4 views = Lighting.Views[i];
        if (views.y < 1.0 || Lighting.Info.y == 0.0) return -1;
        int tile = int(views.x);
        if (Lighting.PositionType[i].w == 0.0)
        {
            float depth = dot(position - Atmosphere.Eye.xyz, Lighting.Forward.xyz);
            for (int j = 0; j < int(views.y); ++j)
                if (depth <= Lighting.Splits[j]) return tile + j;
            return -1;
        }
        if (views.y == 6.0)
        {
            vec3 d = position - Lighting.PositionType[i].xyz;
            vec3 a = abs(d);
            int k = a.x >= max(a.y,a.z) ? 0 : (a.y >= a.z ? 1 : 2);
            tile += 2*k + (d[k] < 0.0 ? 1 : 0);
        }
        return tile;
    }

    vec3 worldPosition(vec2 uv, float depth)
    {
        vec4 p = Atmosphere.InverseVP * vec4(vec3(uv,depth)*2.0-1.0,1.0);
        return p.xyz / p.w;
    }

    float tileVisibility(int tile, vec3 p)
    {
        if (tile < 0) return 1.0;
        vec4 clip = Lighting.Matrices[tile] * vec4(p,1.0);
        if (clip.w <= 0.0) return 1.0;
        vec3 q = clip.xyz/clip.w*0.5+0.5;
        if (any(lessThan(q,vec3(0))) || any(greaterThanEqual(q,vec3(1)))) return 1.0;
        int cols = int(Lighting.Info.z);
        vec2 uv = (vec2(tile % cols,tile / cols)+q.xy)/Lighting.Info.zw;
        return step(q.z - 0.0001, texture(u_Shadow,uv).r);
    }

    float beamVisibility(int i, vec3 p)
    {
        int tile = shadowTile(i,p);
        float visibility = tileVisibility(tile,p);
        if (tile < 0 || Lighting.PositionType[i].w != 0.0 || Lighting.Physical[i].z <= 0.0)
            return visibility;
        int cascade = tile-int(Lighting.Views[i].x);
        float split = Lighting.Splits[cascade];
        float depth = dot(p-Atmosphere.Eye.xyz,Lighting.Forward.xyz);
        float t = smoothstep(split*(1.0-Lighting.Physical[i].z),split,depth);
        if (t <= 0.0) return visibility;
        float next = cascade+1 < int(Lighting.Views[i].y) ? tileVisibility(tile+1,p) : 1.0;
        return mix(visibility,next,t);
    }

    // Henyey-Greenstein phase relative to the isotropic response at g = 0.
    float phase(float cosine)
    {
        float g = Atmosphere.Volume.x;
        float d = max(1.0+g*g-2.0*g*cosine,0.0001);
        return (1.0-g*g)/(d*sqrt(d));
    }

    vec3 incoming(vec3 p, vec3 ray)
    {
        vec3 incident = vec3(0);
        for (int i=0; i<int(Lighting.Info.x); ++i)
        {
            float strength = Lighting.Views[i].w;
            if (strength <= 0.0) continue;
            vec4 source = Lighting.PositionType[i];
            vec4 power = Lighting.PowerRange[i];
            vec4 aim = Lighting.DirectionCone[i];
            vec3 toward = -aim.xyz;
            float w = 1.0;
            if (source.w > 0.5)
            {
                vec3 delta = source.xyz-p;
                float dist = max(length(delta),0.0001);
                if (dist >= power.w) continue;
                toward = delta/dist;
                w = attenuation(i,dist,power.w);
                if (source.w > 1.5)
                    w *= smoothstep(aim.w,mix(aim.w,1.0,0.4),dot(-toward,aim.xyz));
            }
            if (w > 0.0)
                incident += strength*w*power.rgb*beamVisibility(i,p)*phase(dot(ray,toward));
        }
        return incident;
    }

    // RGB stores extinction-weighted fog color. A stores extinction per metre.
    vec4 medium(vec3 p)
    {
        float density = Atmosphere.Fog.w*exp(clamp((Atmosphere.Height.x-p.y)*Atmosphere.Height.y,-12.0,4.0));
        vec4 result = vec4(Atmosphere.Fog.rgb,1)*density;
        for (int i=0; i<int(Atmosphere.Volume.w); ++i)
        {
            vec3 q = abs((Atmosphere.WorldToBox[i]*vec4(p,1)).xyz);
            float edge = 1.0-max(max(q.x,q.y),q.z);
            float coverage = smoothstep(0.0,max(0.0001,Atmosphere.BoxEdge[i]),edge);
            vec4 box = Atmosphere.BoxColor[i];
            result += vec4(box.rgb,1)*(box.a*coverage);
        }
        return result;
    }

    void main()
    {
        vec2 size = vec2(textureSize(u_Depth,0));
        vec2 uv = (floor(Fragment.UV*size)+0.5)/size;
        vec3 delta = worldPosition(uv,texture(u_Depth,uv).r)-Atmosphere.Eye.xyz;
        float distanceToSurface = max(length(delta),0.00001);
        vec3 ray = delta/distanceToSurface;
        float limit = Atmosphere.Volume.z;
        if (limit > 0.0) distanceToSurface = min(distanceToSurface,limit);
        int steps = int(Atmosphere.Height.w);
        float ds = distanceToSurface/float(steps);
        // Fixed interleaved gradient noise avoids animated grain and history trails.
        float noise = fract(52.982*fract(dot(gl_FragCoord.xy,vec2(0.06711056,0.00583715))));
        float offset = mix(0.5,noise,Atmosphere.Volume.y);
        float transmission = 1.0;
        vec3 scatter = vec3(0);
        for (int j=0; j<steps; ++j)
        {
            vec3 p = Atmosphere.Eye.xyz+ray*((float(j)+offset)*ds);
            vec4 fog = medium(p);
            if (fog.a <= 0.0) continue;
            float segment = exp(-fog.a*ds);
            vec3 light = fog.rgb/fog.a;
            if (Atmosphere.Height.z > 0.0) light += incoming(p,ray)*Atmosphere.Height.z;
            scatter += transmission*(1.0-segment)*light;
            transmission *= segment;
            if (transmission < 0.0001) break;
        }
        Output.Color = vec4(min(scatter,vec3(65000)),transmission);
    }
};
