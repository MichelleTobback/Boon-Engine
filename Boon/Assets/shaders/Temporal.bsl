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
    Texture2D u_Motion(binding = 1);
    Texture2D u_History(binding = 2);
    Uniform Temporal(binding = 12)
    {
        vec4 Params;
        vec4 Jitter;
    };

    vec3 toYCoCg(vec3 c)
    {
        return vec3(dot(c,vec3(.25,.5,.25)),c.r-c.b,c.g-.5*(c.r+c.b));
    }

    vec3 fromYCoCg(vec3 c)
    {
        return vec3(c.x+.5*c.y-.5*c.z,c.x+.5*c.z,c.x-.5*c.y-.5*c.z);
    }

    void main()
    {
        ivec2 size = textureSize(u_Color,0);
        ivec2 pixel = ivec2(gl_FragCoord.xy);
        vec2 uv = (vec2(pixel)+0.5)/vec2(size);
        vec4 motion = texelFetch(u_Motion,pixel,0);
        vec3 low = vec3(1e20);
        vec3 high = vec3(-1e20);
        vec3 mean = vec3(0);
        vec3 second = vec3(0);
        vec3 current = vec3(0);
        float total = 0.0;
        // Reconstruct the pixel centre from the jittered samples. Track the
        // nearest visible surface so fine silhouettes carry foreground motion
        // even on frames when the centre sample falls through a gap.
        for (int y=-1; y<=1; ++y)
            for (int x=-1; x<=1; ++x)
            {
                ivec2 q = clamp(pixel+ivec2(x,y),ivec2(0),size-1);
                vec4 candidate = texelFetch(u_Motion,q,0);
                if (candidate.w > 0.0 && (motion.w <= 0.0 || candidate.w < motion.w)) motion = candidate;
                vec3 rgb = texelFetch(u_Color,q,0).rgb;
                vec2 d = vec2(x,y)-Temporal.Jitter.xy;
                float weight = exp2(-2.2*dot(d,d));
                current += weight*rgb;
                total += weight;
                vec3 v = toYCoCg(rgb);
                low = min(low,v);
                high = max(high,v);
                mean += v;
                second += v*v;
            }
        current /= total;
        mean /= 9.0;
        vec3 now = toYCoCg(current);
        vec3 sigma = sqrt(max(second/9.0-mean*mean,vec3(0)));
        low = min(now,max(low,mean-1.6*sigma));
        high = max(now,min(high,mean+1.6*sigma));
        vec2 previous = uv+motion.xy;
        vec2 margin = 0.5/vec2(size);
        bool valid = Temporal.Params.x > 0.5 && motion.z > 0.0 && motion.w > 0.0 &&
                     all(greaterThanEqual(previous,margin)) && all(lessThanEqual(previous,1.0-margin));
        float blend = 0.0;
        vec3 result = current;
        if (valid)
        {
            // Compare against the depth predicted by the previous pose, which
            // can differ from current depth during a dolly or skeletal motion.
            float z = texelFetch(u_History,ivec2(previous*vec2(size)),0).a;
            if (z > 0.0 && abs(z-motion.z) <= max(.015,motion.z*.025))
            {
                vec3 then = toYCoCg(textureLod(u_History,previous,0).rgb);
                vec3 clipped = clamp(then,low,high);
                float change = abs(now.x-clipped.x)/max(.02,max(now.x,clipped.x));
                float speed = length(motion.xy*vec2(size));
                float reactive = clamp(change*change*.25+speed*.01,0.0,0.65);
                blend = Temporal.Params.y*(1.0-reactive);
                result = mix(current,max(fromYCoCg(clipped),vec3(0)),blend);
            }
        }
        int debug = int(Temporal.Params.z);
        if (debug == 15) result = vec3(clamp(length(motion.xy*vec2(size))*0.125,0.0,1.0));
        if (debug == 16) result = vec3(blend);
        Output.Color = vec4(result,motion.w);
    }
};
