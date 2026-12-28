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
    vec3 WorldPosition;
    vec3 WorldNormal;
    vec4 WorldTangent;
    vec2 TexCoord;
    flat int PickID;
    flat vec4 BaseTint;
    vec4 PreviousClip;
    vec3 CurrentClip;
public:
    Uniform Camera(binding = 0)
    {
        mat4 ViewProjection;
        vec4 Eye;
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
    Uniform Motion(binding = 11)
    {
        vec4 Jitter;
        mat4 Previous[128];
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
        vec4 world = model * vec4(a_Position, 1.0);
        Fragment.WorldPosition = world.xyz;
        Fragment.WorldNormal = transpose(inverse(mat3(model))) * a_Normal;
        Fragment.WorldTangent = vec4(mat3(model) * a_Tangent.xyz, a_Tangent.w * sign(determinant(mat3(model))));
        Fragment.TexCoord = a_TexCoord;
        Fragment.PickID = Object.Skinned == 2 ? Instances.IDs[gl_InstanceID].x : Object.ID;
        Fragment.BaseTint = Object.Skinned == 2 ? Instances.Tints[gl_InstanceID] : Object.Tint;
        vec4 clip = Camera.ViewProjection * world;
        Output.Position = clip;
        Fragment.CurrentClip = vec3(clip.xy-Motion.Jitter.xy*clip.w,clip.w);
        Fragment.PreviousClip = vec4(0);
        if (Motion.Jitter.z > 0.0)
        {
            mat4 previous = Motion.Previous[gl_InstanceID];
            if (Object.Skinned == 1)
            {
                ivec4 joints = ivec4(a_Joints);
                previous = Motion.Previous[joints.x]*a_Weights.x + Motion.Previous[joints.y]*a_Weights.y
                         + Motion.Previous[joints.z]*a_Weights.z + Motion.Previous[joints.w]*a_Weights.w;
            }
            Fragment.PreviousClip = previous*vec4(a_Position,1);
        }
    }
};
stage Fragment
{
input:
    vec3 WorldPosition;
    vec3 WorldNormal;
    vec4 WorldTangent;
    vec2 TexCoord;
    flat int PickID;
    flat vec4 BaseTint;
    vec4 PreviousClip;
    vec3 CurrentClip;
output:
    vec4 Color;
    int ID;
    vec4 DiffuseData;
    vec4 SunData;
    vec4 Velocity;
public:
    Uniform Camera(binding = 0)
    {
        mat4 ViewProjection;
        vec4 Eye;
    };
    Texture2D u_Albedo(binding = 0);
    Texture2D u_Normal(binding = 1);
    Texture2D u_MetallicRoughness(binding = 2);
    Texture2D u_Occlusion(binding = 3);
    Texture2D u_Emissive(binding = 4);
    Texture2D u_Shadow(binding = 6);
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
    };
    Texture2D u_Global(binding = 7);
    Texture2D u_Brdf(binding = 8);
    Texture2D u_LocalA(binding = 9);
    Texture2D u_LocalB(binding = 10);
    Uniform Reflections(binding = 9)
    {
        vec4 Flags;
        vec4 Center[2];
        vec4 Half[2];
        vec4 Diffuse;
    };
    vec3 encodeSRGB(vec3 c)
    {
        c = max(c,vec3(0));
        return mix(12.92*c,1.055*pow(c,vec3(1.0/2.4))-0.055,greaterThan(c,vec3(0.0031308)));
    }
    // Keep filtering inside each atlas rectangle, wrapping across the longitude seam.
    vec4 atlasSample(sampler2D atlas, vec3 dir, vec2 origin, float width)
    {
        vec2 uv = vec2(atan(dir.z,dir.x)*0.15915494,asin(clamp(dir.y,-1.0,1.0))*0.31830989)+0.5;
        vec2 extent = vec2(width,width*0.5);
        vec2 pixel = uv*extent;
        vec2 coord = clamp(pixel,vec2(0.5),extent-0.5);
        vec4 result = textureLod(atlas,(origin+coord)/512.0,0.0);
        if (coord.x != pixel.x)
        {
            vec2 opposite = vec2(width-coord.x,coord.y);
            result = mix(result,textureLod(atlas,(origin+opposite)/512.0,0.0),abs(coord.x-pixel.x));
        }
        return result;
    }

    vec4 prefiltered(sampler2D atlas, vec3 dir, float rough)
    {
        float level = rough*5.0;
        float width = 512.0*exp2(-floor(level));
        float nextWidth = max(16.0,width*0.5);
        vec4 a = atlasSample(atlas,dir,vec2(0,512.0-width),width);
        vec4 b = atlasSample(atlas,dir,vec2(0,512.0-nextWidth),nextWidth);
        return mix(a,b,fract(level));
    }

    vec3 indirectLight(vec3 p, vec3 n, vec3 v, vec3 base, float metal, float rough)
    {
        vec3 r = reflect(-v,n);
        vec4 reflected = vec4(0);
        vec4 irradiance = vec4(0);
        float sum = 0.0;
        for (int i=0; i<int(Reflections.Flags.y); ++i)
        {
            vec3 rel = p-Reflections.Center[i].xyz;
            vec3 extent = Reflections.Half[i].xyz;
            vec3 margin = extent-abs(rel);
            float edge = min(min(margin.x,margin.y),margin.z);
            if (edge <= 0.0) continue;
            float weight = smoothstep(0.0,Reflections.Half[i].w,edge);
            sum += weight;
            vec3 exitDist = (extent-sign(r)*rel)/max(abs(r),vec3(0.000001));
            vec3 corrected = normalize(rel+r*min(min(exitDist.x,exitDist.y),exitDist.z));
            vec4 gain = vec4(vec3(Reflections.Center[i].w),1)*weight;
            if (i == 0)
            {
                reflected += gain*prefiltered(u_LocalA,corrected,rough);
                irradiance += gain*vec4(vec3(Reflections.Diffuse[i]),1)*atlasSample(u_LocalA,n,vec2(256),64.0);
            }
            else
            {
                reflected += gain*prefiltered(u_LocalB,corrected,rough);
                irradiance += gain*vec4(vec3(Reflections.Diffuse[i]),1)*atlasSample(u_LocalB,n,vec2(256),64.0);
            }
        }
        reflected /= max(sum,1.0);
        irradiance /= max(sum,1.0);
        // A probe that sees through a doorway must preserve the uncovered sky.
        // Coverage blends independently of the artist's probe intensity.
        if (Reflections.Flags.x > 0.0)
        {
            vec3 sky = Atmosphere.Sky.rgb*Atmosphere.Sky.w;
            reflected.rgb += sky*(1.0-reflected.a)*prefiltered(u_Global,r,rough).rgb;
            irradiance.rgb += sky*(1.0-irradiance.a)*atlasSample(u_Global,n,vec2(256),64.0).rgb;
        }
        vec2 brdfScale = textureLod(u_Brdf,vec2(max(dot(n,v),0.0),rough),0.0).rg;
        vec3 f0 = mix(vec3(0.04),base,metal);
        vec3 spec = f0*brdfScale.x + brdfScale.y;
        return (1.0-spec)*(1.0-metal)*base*irradiance.rgb + reflected.rgb*spec;
    }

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
            float depth = dot(position - Camera.Eye.xyz, Lighting.Forward.xyz);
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

    float visibilityTile(int i, vec3 position, vec3 face, float cosine, int tile)
    {
        if (tile < 0) return 1.0;
        vec4 clip = Lighting.Matrices[tile] * vec4(position,1.0);
        if (clip.w <= 0.0) return 1.0;
        vec3 uvz = clip.xyz / clip.w * 0.5 + 0.5;
        if (any(lessThan(uvz, vec3(0.0))) || any(greaterThan(uvz, vec3(1.0)))) return 1.0;
        float slope = sqrt(max(1.0 - cosine*cosine, 0.0)) / max(cosine, 0.15);
        float size = Lighting.ShadowParams.z;
        int r = int(Lighting.ShadowParams.y);
        float bias = Lighting.ShadowParams.x * (0.25 + (float(r)+0.15)*slope) / size;
        vec2 gradient = vec2(0);
        if (Lighting.PositionType[i].w > 0.5) bias *= 0.09 / max(clip.w,0.05);
        else
        {
            // On an orthographic shadow map the receiver is a plane in UVZ.
            // Evaluate that plane at each texel center, including fractional offsets.
            mat3 axes = transpose(mat3(Lighting.Matrices[tile]));
            vec3 normal = vec3(dot(face,axes[0])/dot(axes[0],axes[0]),
                               dot(face,axes[1])/dot(axes[1],axes[1]),
                               dot(face,axes[2])/dot(axes[2],axes[2]));
            if (abs(normal.z) > 0.0001)
            {
                gradient = clamp(-normal.xy / normal.z,vec2(-4),vec2(4));
                bias = Lighting.ShadowParams.x * 0.065 / size;
            }
        }
        int cols = int(Lighting.Info.z);
        vec2 origin = vec2(tile % cols, tile / cols);
        vec2 texel = uvz.xy*size - 0.5;
        // Find blockers in the directional map. Orthographic matrix row
        // lengths convert the depth gap into a penumbra radius in texels.
        float kernel = float(r);
        if (Lighting.PositionType[i].w == 0.0 && Lighting.Physical[i].w > 0.0)
        {
            float gap = 0.0;
            float blockers = 0.0;
            for (int y=-1; y<=1; ++y)
                for (int x=-1; x<=1; ++x)
                {
                    vec2 local = (clamp(floor(uvz.xy*size)+vec2(x,y)*2.0,vec2(0),vec2(size-1.0))+0.5)/size;
                    float z = uvz.z + dot(gradient,local-uvz.xy);
                    float delta = z-texture(u_Shadow,(origin+local)/Lighting.Info.zw).r;
                    if (delta > bias)
                    {
                        blockers += 1.0;
                        gap += delta;
                    }
                }
            if (blockers > 0.0)
            {
                mat3 rows = transpose(mat3(Lighting.Matrices[tile]));
                float scale = size*length(rows[0])/max(length(rows[2]),0.000001);
                float penumbra = tan(Lighting.Physical[i].w)*scale*gap/blockers;
                kernel = clamp(penumbra,kernel,3.0);
                r = int(ceil(kernel));
            }
        }
        float sum = 0.0;
        float total = 0.0;
        if (r == 0)
        {
            vec2 sampleUV = (min(floor(uvz.xy*size),vec2(size-1.0))+0.5)/size;
            float z = uvz.z + dot(gradient,sampleUV-uvz.xy);
            return step(z-bias,texture(u_Shadow,(origin+sampleUV)/Lighting.Info.zw).r);
        }
        for (int x = -r; x <= r+1; ++x)
            for (int y = -r; y <= r+1; ++y)
            {
                vec2 offset = vec2(x,y) - fract(texel);
                vec2 weight = clamp(vec2(kernel+1.0)-abs(offset),vec2(0),vec2(1));
                total += weight.x*weight.y;
                vec2 local = clamp(uvz.xy + offset/size,vec2(0.5/size),vec2(1.0-0.5/size));
                float z = uvz.z + dot(gradient,local-uvz.xy);
                sum += weight.x*weight.y*step(z-bias,texture(u_Shadow,(origin+local)/Lighting.Info.zw).r);
            }
        return sum / max(total,0.0001);
    }

    float visibility(int i, vec3 position, vec3 face, float cosine)
    {
        int tile = shadowTile(i,position);
        if (tile < 0) return 1.0;
        if (Lighting.PositionType[i].w != 0.0 || Lighting.Physical[i].z <= 0.0)
            return visibilityTile(i,position,face,cosine,tile);
        float depth = dot(position-Camera.Eye.xyz,Lighting.Forward.xyz);
        float blend = Lighting.Physical[i].z;
        float result = visibilityTile(i,position,face,cosine,tile);
        int cascade = tile-int(Lighting.Views[i].x);
        float split = Lighting.Splits[cascade];
        float t = smoothstep(split*(1.0-blend),split,depth);
        if (t <= 0.0) return result;
        float next = cascade+1 < int(Lighting.Views[i].y) ? visibilityTile(i,position,face,cosine,tile+1) : 1.0;
        return mix(result,next,t);
    }

    // Cook-Torrance with GGX distribution and height-correlated Smith masking.
    vec3 brdf(vec3 n, vec3 v, vec3 l, vec3 base, float metal, float rough)
    {
        vec3 h = (l + v) / max(length(l + v), 0.00001);
        float nv = max(dot(n,v), 0.001);
        float nl = max(dot(n,l), 0.0);
        float nh = max(dot(n,h), 0.0);
        float a2 = rough * rough * rough * rough;
        float d = nh * nh * (a2 - 1.0) + 1.0;
        float distribution = a2 / (3.14159265 * d * d);
        // Height-correlated Smith visibility, including the 1/(4 N.L N.V) term.
        float gv = nl * sqrt(nv*nv*(1.0-a2)+a2);
        float gl = nv * sqrt(nl*nl*(1.0-a2)+a2);
        float visibilityTerm = 0.5/max(gv+gl,0.000001);
        vec3 f0 = mix(vec3(0.04), base, metal);
        vec3 f = f0 + (1.0 - f0) * pow(clamp(1.0 - dot(h,v), 0.0, 1.0), 5.0);
        vec3 diffuse = (1.0 - f) * (1.0 - metal) * base / 3.14159265;
        return diffuse + f * distribution * visibilityTerm;
    }

    void main()
    {
        vec3 p = Fragment.WorldPosition;
        vec3 faceNormal = normalize(cross(dFdx(p), dFdy(p)));
        vec3 normal = Fragment.WorldNormal;
        vec3 n = normalize(Object.HasNormals != 0 && dot(normal,normal) > 0.000001 ? normal : faceNormal);
        vec2 uv = Fragment.TexCoord;
        int maps = Object.TextureMask;
        bool pbr = Object.Surface.z > 0.5;
        vec4 base = Fragment.BaseTint;
        if ((maps & 1) != 0)
        {
            vec4 texel = texture(u_Albedo, uv);
            base *= texel;
        }
        float metal = Object.Surface.x;
        float rough = Object.Surface.y;
        vec3 emission = Object.Emission.rgb;
        float ao = 1.0;
        if (pbr)
        {
            vec3 t = Fragment.WorldTangent.xyz;
            t -= n * dot(t,n);
            if ((maps & 2) != 0 && dot(t,t) > 0.000001)
            {
                t = normalize(t);
                vec3 b = cross(n,t) * Fragment.WorldTangent.w;
                vec3 tangentNormal = texture(u_Normal, uv).rgb * 2.0 - 1.0;
                tangentNormal.xy *= Object.Surface.w;
                if (dot(tangentNormal,tangentNormal) > 0.000001)
                    n = normalize(mat3(t,b,n) * tangentNormal);
            }
            if ((maps & 4) != 0)
            {
                vec2 mr = texture(u_MetallicRoughness, uv).bg;
                metal *= mr.x;
                rough *= mr.y;
            }
            // Broaden sub-pixel specular highlights using screen-space normal variance.
            vec3 dx = dFdx(n);
            vec3 dy = dFdy(n);
            float variance = min(0.16,0.25*(dot(dx,dx)+dot(dy,dy)));
            rough = clamp(sqrt(rough*rough+variance),0.045,1.0);
            if ((maps & 8) != 0) ao = texture(u_Occlusion, uv).r;
            if ((maps & 16) != 0) emission *= texture(u_Emissive, uv).rgb;
        }
        if (pbr && Object.Emission.w >= 0.0 && base.a < Object.Emission.w) discard;
        vec3 v = normalize(Camera.Eye.xyz - p);
        float ambient = Lighting.ShadowParams.w >= 0.0 ? Lighting.ShadowParams.w : (Lighting.Info.x == 0.0 ? 0.8 : 0.045);
        vec3 radiance = base.rgb * (pbr ? 1.0-metal : 1.0) * ambient * ao + emission;
        if (Reflections.Flags.x + Reflections.Flags.y > 0.0)
            radiance += indirectLight(p,n,v,base.rgb,pbr ? metal : 0.0,pbr ? rough : 0.65)*ao;
        float shadow = 1.0;
        vec3 direct = vec3(0.0);
        vec3 sunDirect = vec3(0.0);
        int cascade = -1;
        for (int i = 0; i < int(Lighting.Info.x); ++i)
        {
            vec4 source = Lighting.PositionType[i];
            vec4 aim = Lighting.DirectionCone[i];
            vec4 power = Lighting.PowerRange[i];
            vec3 L = -aim.xyz;
            float weight = 1.0;
            if (source.w > 0.5)
            {
                vec3 delta = source.xyz - p;
                float dist = max(length(delta), 0.0001);
                L = delta / dist;
                weight = attenuation(i,dist,power.w);
                if (source.w > 1.5)
                    weight *= smoothstep(aim.w, mix(aim.w, 1.0, 0.4), dot(-L, aim.xyz));
            }
            float cosine = max(dot(n,L), 0.0);
            if (weight > 0.0 && cosine > 0.0)
            {
                float lit = visibility(i,p,faceNormal,cosine);
                weight *= lit;
                shadow = min(shadow,lit);
                if (source.w == 0.0 && Lighting.Views[i].y > 0.0)
                    cascade = shadowTile(i,p) - int(Lighting.Views[i].x);
            }
            direct += power.rgb * weight * cosine;
            vec3 response = pbr ? brdf(n,v,L,base.rgb,metal,rough) : base.rgb;
            vec3 contribution = response * power.rgb * weight * cosine;
            if (source.w == 0.0 && Lighting.Views[i].y > 0.0) sunDirect = contribution;
            radiance += contribution;
        }
        int debug = Reflections.Flags.z > 0.0 ? 0 : int(Atmosphere.Flags.y);
        if (debug == 1) radiance = n*0.5+0.5;
        if (debug == 3) radiance = vec3(rough);
        if (debug == 4) radiance = vec3(metal);
        if (debug == 5) radiance = direct;
        if (debug == 6) radiance = vec3(shadow);
        if (debug == 10) radiance = cascade < 0 ? vec3(0) : cascade == 0 ? vec3(0.2,0.8,0.4) :
            cascade == 1 ? vec3(0.25,0.5,1) : vec3(1,0.45,0.2);
        if (Atmosphere.Flags.x == 0.0 && Reflections.Flags.z == 0.0) radiance = encodeSRGB(radiance);
        Output.Color = vec4(radiance,pbr && Reflections.Flags.z == 0.0 ? base.a : 1.0);
        Output.ID = Fragment.PickID;
        vec3 oct = n / max(abs(n.x)+abs(n.y)+abs(n.z),0.000001);
        oct.xy = oct.z >= 0.0 ? oct.xy : (1.0-abs(oct.yx))*vec2(oct.x < 0.0 ? -1.0 : 1.0,oct.y < 0.0 ? -1.0 : 1.0);
        vec2 packedNormal = oct.xy*0.5+0.5;
        Output.DiffuseData = vec4(pbr ? base.rgb*(1.0-metal)*ao : base.rgb,packedNormal.x);
        Output.SunData = vec4(sunDirect,packedNormal.y);
        vec4 prev = Fragment.PreviousClip;
        vec3 curr = Fragment.CurrentClip;
        vec2 deltaUV = prev.w > 0.0001 ? (prev.xy/prev.w-curr.xy/curr.z)*0.5 : vec2(0);
        Output.Velocity = vec4(clamp(deltaUV,vec2(-2),vec2(2)),clamp(prev.w,0.0,65000.0),min(curr.z,65000.0));
    }
};
