/*
 * Autocolobot (GPLv3, as the engine): ambient occlusion in screen space from the depth buffer alone (the
 * "Alchemy" estimator, normals from depth differences), drawn at half size. See CGL33Device::LookDepthPass.
 */

// FRAGMENT SHADER - POST AO
#version 330 core

uniform highp sampler2D uni_Depth;
uniform vec4 uni_Params;      // x = 1/near, y = 1/far, z = tan(fov x / 2), w = tan(fov y / 2)
uniform vec4 uni_Params2;     // x = radius (world units), y = strength, zw = depth texel size

in vec2 v_uv;
out vec4 out_FragColor;

vec3 Pos(vec2 uv)
{
    float z = 1.0f / mix(uni_Params.x, uni_Params.y, texture(uni_Depth, uv).r);
    return vec3((uv * 2.0f - 1.0f) * uni_Params.zw * z, z);
}

void main()
{
    float d = texture(uni_Depth, v_uv).r;
    if (d >= 0.99999f)
    {
        out_FragColor = vec4(1.0f, 1.0f, 0.0f, 1.0f);
        return;
    }
    vec3 P = Pos(v_uv);
    vec2 t = uni_Params2.zw;
    vec3 x1 = Pos(v_uv + vec2(t.x, 0.0f)) - P, x2 = P - Pos(v_uv - vec2(t.x, 0.0f));
    vec3 y1 = Pos(v_uv + vec2(0.0f, t.y)) - P, y2 = P - Pos(v_uv - vec2(0.0f, t.y));
    vec3 dx = abs(x1.z) < abs(x2.z) ? x1 : x2;
    vec3 dy = abs(y1.z) < abs(y2.z) ? y1 : y2;
    vec3 N = normalize(cross(dy, dx));
    if (N.z > 0.0f) N = -N;

    float R = uni_Params2.x;
    vec2 ruv = min(vec2(R / P.z) / (2.0f * uni_Params.zw), vec2(0.07f));
    float ang = 6.2831853f * fract(52.9829189f * fract(dot(gl_FragCoord.xy, vec2(0.06711056f, 0.00583715f))));
    float occ = 0.0f;
    for (int i = 0; i < 10; i++)
    {
        float f = (float(i) + 0.5f) / 10.0f;
        float a = ang + float(i) * 2.399963f;
        vec3 v = Pos(v_uv + vec2(cos(a), sin(a)) * ruv * f) - P;
        float vv = dot(v, v);
        float vn = dot(v, N) - 0.012f * P.z - 0.03f * R;
        occ += max(vn, 0.0f) * R / (vv + 0.02f * R * R) * max(0.0f, 1.0f - vv / (R * R));
    }
    // a second, wide ring: the broad darkening where a building or a robot meets the ground
    float R2 = R * 3.5f;
    vec2 ruv2 = min(vec2(R2 / P.z) / (2.0f * uni_Params.zw), vec2(0.14f));
    float occ2 = 0.0f;
    for (int i = 0; i < 6; i++)
    {
        float f = (float(i) + 0.5f) / 6.0f;
        float a = ang * 1.7f + float(i) * 2.399963f;
        vec3 v = Pos(v_uv + vec2(cos(a), sin(a)) * ruv2 * (0.35f + 0.65f * f)) - P;
        float vv = dot(v, v);
        float vn = dot(v, N) - 0.012f * P.z - 0.05f * R2;
        occ2 += max(vn, 0.0f) * R2 / (vv + 0.02f * R2 * R2) * max(0.0f, 1.0f - vv / (R2 * R2));
    }
    float ao = clamp(1.0f - uni_Params2.y * (occ / 10.0f + 0.75f * occ2 / 6.0f), 0.0f, 1.0f);
    // far away the radius is under a pixel: fade out instead of flickering
    ao = mix(1.0f, ao, clamp(ruv.y * 400.0f, 0.0f, 1.0f));
    // g, b: the depth as a 16-bit fraction of the far plane, for the depth-aware blur and upsampling
    float zf = clamp(P.z * uni_Params.y, 0.0f, 1.0f) * 255.0f;
    out_FragColor = vec4(ao, floor(zf) / 255.0f, fract(zf), 1.0f);
}
