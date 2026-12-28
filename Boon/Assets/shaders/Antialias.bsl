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
    void main()
    {
        vec2 texel = 1.0 / vec2(textureSize(u_Color, 0));
        vec3 rgbNW = texture(u_Color, Fragment.UV + vec2(-1.0, -1.0) * texel).rgb;
        vec3 rgbNE = texture(u_Color, Fragment.UV + vec2( 1.0, -1.0) * texel).rgb;
        vec3 rgbSW = texture(u_Color, Fragment.UV + vec2(-1.0,  1.0) * texel).rgb;
        vec3 rgbSE = texture(u_Color, Fragment.UV + vec2( 1.0,  1.0) * texel).rgb;
        vec3 rgbM = texture(u_Color, Fragment.UV).rgb;
        vec3 luma = vec3(0.299, 0.587, 0.114);
        float lNW = dot(rgbNW, luma), lNE = dot(rgbNE, luma);
        float lSW = dot(rgbSW, luma), lSE = dot(rgbSE, luma), lM = dot(rgbM, luma);
        float range = max(max(max(lNW, lNE), max(lSW, lSE)), lM) -
                      min(min(min(lNW, lNE), min(lSW, lSE)), lM);
        if (range < max(0.0312, max(max(lNW,lNE), max(lSW,lSE)) * 0.125))
        { Output.Color = texture(u_Color, Fragment.UV); return; }
        vec2 dir = vec2(-(lNW + lNE) + (lSW + lSE), (lNW + lSW) - (lNE + lSE));
        float reduce = max((lNW + lNE + lSW + lSE) * 0.25 * 0.0312, 0.001);
        float reciprocal = 1.0 / (min(abs(dir.x), abs(dir.y)) + reduce);
        dir = clamp(dir * reciprocal, vec2(-8.0), vec2(8.0)) * texel;
        vec3 blend = 0.5 * (texture(u_Color, Fragment.UV + dir * (1.0 / 3.0 - 0.5)).rgb +
                            texture(u_Color, Fragment.UV + dir * (2.0 / 3.0 - 0.5)).rgb);
        vec3 result = 0.5 * blend + (0.25 * (
            texture(u_Color, Fragment.UV + dir * -0.5).rgb + texture(u_Color, Fragment.UV + dir * 0.5).rgb));
        float lResult = dot(result, luma);
        float low = min(lM, min(min(lNW,lNE), min(lSW,lSE)));
        float high = max(lM, max(max(lNW,lNE), max(lSW,lSE)));
        Output.Color = vec4((lResult < low || lResult > high) ? blend : result, texture(u_Color, Fragment.UV).a);
    }
};
