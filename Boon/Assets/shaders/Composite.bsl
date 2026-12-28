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
    Texture2D u_Depth(binding = 1);
    Texture2D u_Bloom(binding = 2);
    Texture2D u_DiffuseData(binding = 3);
    Texture2D u_SunData(binding = 4);
    Texture2D u_Shadow(binding = 6);
    Texture2D u_Indirect(binding = 7);
    Texture2D u_Volume(binding = 8);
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
    };
    Uniform Film(binding = 13)
    {
        vec4 Lens;
        vec4 Style;
        vec4 Shadows;
        vec4 Highlights;
    };
    Texture2D u_Sky(binding = 5);
    vec3 encodeSRGB(vec3 c)
    {
        c = max(c,vec3(0));
        return mix(12.92*c,1.055*pow(c,vec3(1.0/2.4))-0.055,greaterThan(c,vec3(0.0031308)));
    }
    vec3 environment(vec3 dir)
    {
        vec2 uv = vec2(atan(dir.z,dir.x) * 0.15915494, asin(clamp(dir.y,-1.0,1.0)) * 0.31830989) + 0.5;
        float halfRow = 0.5/float(textureSize(u_Sky,0).y);
        uv.y = clamp(uv.y,halfRow,1.0-halfRow);
        return textureLod(u_Sky,uv,0.0).rgb * Atmosphere.Sky.rgb * Atmosphere.Sky.w;
    }

    vec3 worldPosition(vec2 uv, float depth)
    {
        vec4 p = Atmosphere.InverseVP * vec4(vec3(uv,depth)*2.0-1.0,1.0);
        return p.xyz / p.w;
    }

    // Distances are stored in metres. Reject neighbours across silhouettes.
    vec3 gatherIndirect(vec2 uv, float distanceToSurface)
    {
        ivec2 extent = textureSize(u_Indirect,0);
        vec2 center = uv*vec2(extent)-0.5;
        ivec2 pixel = ivec2(round(center));
        vec3 sum = vec3(0);
        float total = 0.0;
        float tolerance = 0.025 + 0.012*distanceToSurface;
        for (int y=-1; y<=1; ++y)
            for (int x=-1; x<=1; ++x)
            {
                ivec2 q = pixel+ivec2(x,y);
                vec4 tap = texelFetch(u_Indirect,clamp(q,ivec2(0),extent-1),0);
                if (tap.a <= 0.0) continue;
                vec2 d = vec2(q)-center;
                float delta = (tap.a-distanceToSurface)/tolerance;
                float weight = exp2(-dot(d,d)-delta*delta);
                sum += tap.rgb*weight;
                total += weight;
            }
        return sum/max(total,0.01);
    }

    // Only occluders between the camera and a ray sample can shadow that sample.
    // Reject the receiver plane and fade uncertain hits near the end of the ray.
    float contactOcclusion(vec3 p, vec3 n, vec3 direction, float reach)
    {
        if (dot(n,direction) <= 0.0) return 0.0;
        vec2 size = vec2(textureSize(u_Depth,0));
        float thickness = clamp(0.35*reach,0.012,0.12);
        float bias = max(0.001,0.0004*length(p-Atmosphere.Eye.xyz));
        float occluded = 0.0;
        for (int i=1; i<=12; ++i)
        {
            float t = float(i)/12.0;
            vec3 q = p+direction*(reach*t)+n*bias;
            vec4 clip = Atmosphere.ProjectionView*vec4(q,1);
            if (clip.w <= 0.0) break;
            vec3 ndc = clip.xyz/clip.w;
            if (any(greaterThanEqual(abs(ndc),vec3(1)))) break;
            vec2 uv = (floor((ndc.xy*0.5+0.5)*size)+0.5)/size;
            float depth = texture(u_Depth,uv).r;
            if (depth >= ndc.z*0.5+0.5) continue;
            vec3 samplePoint = worldPosition(uv,depth);
            if (dot(samplePoint-p,n) <= bias) continue;
            float gap = dot(q-samplePoint,Lighting.Forward.xyz);
            float hit = smoothstep(0.0,bias*2.0,gap)*(1.0-smoothstep(thickness*0.6,thickness,gap));
            occluded = max(occluded,hit*(1.0-smoothstep(0.65,1.0,t)));
            if (occluded >= 1.0) break;
        }
        return occluded;
    }

    // Horizon estimate in world units. Reject samples beyond the local radius.
    float occlusion(vec2 uv, vec3 p, vec3 n)
    {
        float radius = Atmosphere.Effects.w;
        if (radius < 0.0001) return 1.0;
        vec2 texel = 1.0/vec2(textureSize(u_Depth,0));
        float pixelSpan = length(worldPosition(uv+vec2(texel.x,0),texture(u_Depth,uv).r)-p);
        float extent = clamp(radius/max(pixelSpan,0.00001),2.0,48.0);
        float sum = 0.0;
        for (int i = 0; i < 12; ++i)
        {
            float angle = float(i)*2.399963;
            vec2 offset = round(vec2(cos(angle),sin(angle)) * (1.0+extent*(float(i)+0.5)/12.0));
            vec2 sampleUV = uv + texel * offset;
            vec3 delta = worldPosition(sampleUV,texture(u_Depth,sampleUV).r) - p;
            float distanceToSample = max(length(delta),0.0001);
            sum += max(dot(n,delta)/distanceToSample-0.05,0.0) * max(1.0-distanceToSample/radius,0.0);
        }
        return clamp(1.0 - sum * Atmosphere.Effects.z * 0.25,0.0,1.0);
    }

    vec4 sampleVolume(vec2 uv, float dist)
    {
        if (Atmosphere.Flags.z == 0.0) return vec4(0,0,0,1);
        if (Atmosphere.Flags.z == 1.0) return texture(u_Volume,uv);
        // Recreate each half-resolution ray's exact full-resolution depth
        // sample. This keeps foreground silhouettes clear of distant haze.
        ivec2 extent = textureSize(u_Volume,0);
        vec2 size = vec2(textureSize(u_Depth,0));
        vec2 center = uv*vec2(extent)-0.5;
        ivec2 pixel = ivec2(floor(center));
        vec4 sum = vec4(0);
        float total = 0.0;
        for (int y=0; y<2; ++y)
            for (int x=0; x<2; ++x)
            {
                ivec2 q = clamp(pixel+ivec2(x,y),ivec2(0),extent-1);
                vec2 tap = (vec2(q)+0.5)/vec2(extent);
                vec2 sampleUV = (floor(tap*size)+0.5)/size;
                float depth = texture(u_Depth,sampleUV).r;
                float d = length(worldPosition(sampleUV,depth)-Atmosphere.Eye.xyz);
                vec2 w = 1.0-abs(vec2(q)-center);
                float diff = abs(d-dist)/max(0.03,0.025*dist);
                float weight = w.x*w.y/(1.0+diff*diff);
                vec4 value = texelFetch(u_Volume,q,0);
                if (diff > 2.0 && d > dist)
                {
                    float t = pow(max(value.a,0.00001),dist/d);
                    value.rgb *= (1.0-t)/max(1.0-value.a,0.00001);
                    value.a = t;
                }
                sum += value*weight;
                total += weight;
            }
        return sum/max(total,0.00000001);
    }

    vec3 grade(vec3 color, vec2 uv)
    {
        color *= exp2(Atmosphere.Tone.x) * Atmosphere.Tint.rgb;
        if (Atmosphere.Tone.w > 0.5)
            color = (color * (2.51 * color + 0.03)) /
                (color * (2.43 * color + 0.59) + 0.14);
        color = mix(vec3(dot(color,vec3(0.2126,0.7152,0.0722))),color,Atmosphere.Tone.z);
        color = (color - 0.18) * Atmosphere.Tone.y + 0.18;
        float luma = clamp(dot(color,vec3(0.2126,0.7152,0.0722)),0.0,1.0);
        color *= mix(Film.Shadows.rgb,Film.Highlights.rgb,smoothstep(.04,.85,luma));
        color *= exp2(Film.Style.z*vec3(.32,.02,-.40));
        color *= 1.0-Film.Style.x*smoothstep(.18,.72,length(uv-0.5));
        vec3 encoded = encodeSRGB(color);
        if (Film.Style.y > 0.0)
        {
            vec2 seed = gl_FragCoord.xy+Film.Shadows.w*vec2(17,29);
            float noise = fract(52.982*fract(dot(seed,vec2(.06711056,.00583715))));
            encoded += (noise-0.5)*Film.Style.y*(1.0-abs(2.0*luma-1.0)*.7);
        }
        return max(encoded,vec3(0));
    }

    float focusDepth(vec2 uv, float depth)
    {
        return max(.001,dot(worldPosition(uv,depth)-Atmosphere.Eye.xyz,Lighting.Forward.xyz));
    }

    vec3 lens(vec3 color, vec2 uv, float z)
    {
        vec2 pixel = 1.0/vec2(textureSize(u_Color,0));
        float depth = focusDepth(uv,z);
        float defocus = max(abs(depth-Film.Lens.x)-Film.Lens.y,0.0);
        float radius = Film.Lens.z*min(defocus/depth,1.0);
        if (radius > 0.5)
        {
            vec3 sum = color;
            float total = 1.0;
            for (int i=0; i<16; ++i)
            {
                float angle = float(i)*2.399963;
                vec2 q = uv+pixel*vec2(cos(angle),sin(angle))*radius*sqrt((float(i)+.5)/16.0);
                float d = focusDepth(q,texture(u_Depth,q).r);
                float w = 1.0-smoothstep(.05,.25,abs(d-depth)/depth);
                sum += texture(u_Color,q).rgb*w;
                total += w;
            }
            return sum/total;
        }
        if (Film.Lens.w > 0.0)
        {
            vec3 a = texture(u_Color,uv+vec2(pixel.x,0)).rgb;
            vec3 b = texture(u_Color,uv-vec2(pixel.x,0)).rgb;
            vec3 c = texture(u_Color,uv+vec2(0,pixel.y)).rgb;
            vec3 d = texture(u_Color,uv-vec2(0,pixel.y)).rgb;
            vec3 limit = .25*color+.005;
            color += Film.Lens.w*clamp(color-.25*(a+b+c+d),-limit,limit);
        }
        return max(color,vec3(0));
    }

    void main()
    {
        vec2 uv = Fragment.UV;
        int filmMode = int(Film.Style.w);
        vec3 color = texture(u_Color,uv).rgb;
        float z = texture(u_Depth,uv).r;
        if (filmMode == 2)
        {
            if (Atmosphere.Flags.y < 15.0) color = grade(lens(color,uv,z),uv);
            Output.Color = vec4(color,1);
            return;
        }
        vec3 p = worldPosition(uv,z);
        vec3 n = normalize(cross(dFdx(p),dFdy(p)));
        vec3 delta = p-Atmosphere.Eye.xyz;
        float dist = max(length(delta),0.00001);
        vec3 ray = delta/dist;
        vec3 indirect = vec3(0);
        if (Atmosphere.Bounce.x > 0.0 && z < 1.0)
            indirect = gatherIndirect(uv,dist)*texture(u_DiffuseData,uv).rgb*Atmosphere.Bounce.x;
        float contactDarkening = 0.0;
        if (Atmosphere.Bounce.z > 0.0 && z < 1.0)
        {
            vec3 sun = texture(u_SunData,uv).rgb;
            if (any(greaterThan(sun,vec3(0.0001))))
            {
                for (int i=0; i<int(Lighting.Info.x); ++i)
                {
                    if (Lighting.PositionType[i].w != 0.0 || Lighting.Views[i].y < 1.0) continue;
                    contactDarkening = contactOcclusion(p,n,-Lighting.DirectionCone[i].xyz,Atmosphere.Bounce.w);
                    color = max(vec3(0),color-sun*(contactDarkening*Atmosphere.Bounce.z));
                    break;
                }
            }
        }
        int debug = int(Atmosphere.Flags.y);
        vec3 bloom = Atmosphere.Effects.x > 0.0 ? texture(u_Bloom,uv).rgb : vec3(0);
        float ao = z < 1.0 && Atmosphere.Effects.z > 0.0 ? occlusion(uv,p,n) : 1.0;
        vec4 volume = sampleVolume(uv,dist);
        if (debug != 0 && debug < 15)
        {
            if (debug == 2) color = vec3(clamp(dot(delta,Lighting.Forward.xyz)/max(Atmosphere.Eye.w,0.01),0.0,1.0));
            if (debug == 7) color = Lighting.Info.y > 0.0 ? vec3(texture(u_Shadow,uv).r) : vec3(0);
            if (debug == 8) color = vec3(ao);
            if (debug == 9) color = bloom;
            if (debug == 11) color = encodeSRGB(4.0*indirect);
            if (debug == 12) color = vec3(contactDarkening);
            if (debug == 13) color = encodeSRGB(volume.rgb);
            if (debug == 14) color = vec3(1.0-volume.a);
            Output.Color = vec4(color,1);
            return;
        }
        if (z >= 1.0 && Atmosphere.Sky.w > 0.0) color = environment(ray);
        color = (color+indirect)*ao;
        color = color*volume.a + volume.rgb;
        color = max(vec3(0),color + bloom*Atmosphere.Effects.x);
        Output.Color = vec4(filmMode == 1 ? min(color,vec3(65000)) : grade(color,uv),1.0);
    }
};
