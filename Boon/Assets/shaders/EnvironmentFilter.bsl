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
    Texture2D u_PosX(binding = 0);
    Texture2D u_NegX(binding = 1);
    Texture2D u_PosY(binding = 2);
    Texture2D u_NegY(binding = 3);
    Texture2D u_PosZ(binding = 4);
    Texture2D u_NegZ(binding = 5);
    Uniform Filter(binding = 10)
    {
        vec4 Params;
    };

    // The panorama occupies the last face slot when filtering a global sky.
    vec4 incoming(vec3 d, bool localMap, float lod)
    {
        if (!localMap)
        {
            vec2 uv = vec2(atan(d.z,d.x)*0.15915494, asin(clamp(d.y,-1.0,1.0))*0.31830989)+0.5;
            // Equirectangular panoramas wrap horizontally only.
            float halfRow = min(0.5,0.5*exp2(ceil(lod))/float(textureSize(u_NegZ,0).y));
            uv.y = clamp(uv.y,halfRow,1.0-halfRow);
            return vec4(textureLod(u_NegZ,uv,lod).rgb,1);
        }
        vec3 a = abs(d);
        if (a.x >= max(a.y,a.z))
        {
            if (d.x > 0.0) return textureLod(u_PosX,0.5-0.5*d.zy/a.x,0.0);
            return textureLod(u_NegX,0.5+0.5*vec2(d.z,-d.y)/a.x,0.0);
        }
        if (a.y >= a.z)
        {
            if (d.y > 0.0) return textureLod(u_PosY,0.5+0.5*d.xz/a.y,0.0);
            return textureLod(u_NegY,0.5+0.5*vec2(d.x,-d.z)/a.y,0.0);
        }
        if (d.z > 0.0) return textureLod(u_PosZ,0.5+0.5*vec2(d.x,-d.y)/a.z,0.0);
        return textureLod(u_NegZ,0.5-0.5*d.xy/a.z,0.0);
    }

    // Hammersley samples of the GGX half-vector or a cosine-weighted hemisphere.
    vec3 hemisphere(int i, float a2, bool diffuse)
    {
        float phi = 6.28318531 * float(i)/128.0;
        float u = float(bitfieldReverse(uint(i))) * 2.3283064365386963e-10;
        float z = sqrt(diffuse ? 1.0-u : (1.0-u)/(1.0-u+a2*u));
        float r = sqrt(max(1.0-z*z,0.0));
        return vec3(r*cos(phi),r*sin(phi),z);
    }

    vec2 integrateBRDF(float nv, float rough)
    {
        vec3 v = vec3(sqrt(1.0-nv*nv),0,nv);
        float a2 = rough*rough*rough*rough;
        vec2 sum = vec2(0);
        for (int i=0; i<128; ++i)
        {
            vec3 h = hemisphere(i,a2,false);
            float vh = max(dot(v,h),0.0);
            float nl = 2.0*vh*h.z-nv;
            if (nl <= 0.0) continue;
            float gv = nl*sqrt(nv*nv*(1.0-a2)+a2);
            float gl = nv*sqrt(nl*nl*(1.0-a2)+a2);
            float weight = 2.0*nl*vh/max(h.z*(gv+gl),0.000001);
            float fc = pow(clamp(1.0-vh,0.0,1.0),5.0);
            sum += vec2(1.0-fc,fc)*weight;
        }
        return sum/128.0;
    }

    void main()
    {
        int mode = int(Filter.Params.x);
        vec2 uv = Fragment.UV;
        if (mode == 0)
        {
            Output.Color = vec4(integrateBRDF(uv.x,uv.y),0,1);
            return;
        }
        bool localMap = mode >= 3;
        bool diffuse = mode == 2 || mode == 4;
        float rough = Filter.Params.y;
        float lon = (uv.x-0.5)*6.28318531;
        float lat = (uv.y-0.5)*3.14159265;
        vec3 n = vec3(cos(lat)*cos(lon),sin(lat),cos(lat)*sin(lon));
        if (rough == 0.0)
        {
            Output.Color = incoming(n,localMap,0.0);
            return;
        }
        vec3 t = normalize(cross(n,abs(n.y)<0.99 ? vec3(0,1,0) : vec3(1,0,0)));
        mat3 basis = mat3(t,cross(n,t),n);
        // RGB is premultiplied by coverage. Uncovered rays retain the global sky.
        vec4 sum = vec4(0);
        float total = 0.0;
        float a2 = rough*rough*rough*rough;
        vec2 extent = vec2(textureSize(u_NegZ,0));
        for (int i=0; i<128; ++i)
        {
            vec3 h = hemisphere(i,a2,diffuse);
            vec3 l = diffuse ? h : 2.0*h.z*h-vec3(0,0,1);
            if (l.z <= 0.0) continue;
            float w = diffuse ? 1.0 : l.z;
            float d = h.z*h.z*(a2-1.0)+1.0;
            float pdf = diffuse ? l.z/3.14159265 : a2/(12.5663706*d*d);
            float lod = max(0.0,0.5*log2(extent.x*extent.y/(12.5663706*128.0*pdf)));
            sum += w*incoming(basis*l,localMap,lod);
            total += w;
        }
        Output.Color = sum/max(total,0.00001);
    }
};
