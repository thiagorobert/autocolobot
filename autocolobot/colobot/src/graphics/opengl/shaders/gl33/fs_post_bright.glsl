/*
 * Autocolobot (GPLv3, as the engine): post-processing, bright pass (the scene downsampled 4x, what is above the
 * threshold kept, with a soft knee).
 */

// FRAGMENT SHADER - POST BRIGHT PASS
#version 330 core

uniform sampler2D uni_Scene;
uniform vec4 uni_Params;      // xy = source texel size, z = threshold, w = knee
uniform vec4 uni_Hdr;         // x = 1: the scene holds light above white, y = exposure

in vec2 v_uv;
out vec4 out_FragColor;

void main()
{
    vec2 t = uni_Params.xy;
    vec3 c;
    if (uni_Hdr.x > 0.5f)
    {
        // HDR: each tap weighted by 1 / (1 + its brightness) (B. Karis), so one glinting pixel does not become a
        // flickering blob of glow; values capped (and a NaN dropped) before they spread
        vec3 a = texture(uni_Scene, v_uv + t * vec2(-1.0f, -1.0f)).rgb, b = texture(uni_Scene, v_uv + t * vec2(1.0f, -1.0f)).rgb;
        vec3 d = texture(uni_Scene, v_uv + t * vec2(-1.0f, 1.0f)).rgb, e = texture(uni_Scene, v_uv + t * vec2(1.0f, 1.0f)).rgb;
        vec4 w = 1.0f / (1.0f + vec4(max(a.r, max(a.g, a.b)), max(b.r, max(b.g, b.b)), max(d.r, max(d.g, d.b)), max(e.r, max(e.g, e.b))));
        c = (a * w.x + b * w.y + d * w.z + e * w.w) / (w.x + w.y + w.z + w.w);
        c = clamp(c * uni_Hdr.y, vec3(0.0f), vec3(8.0f));
    }
    else
        c = (texture(uni_Scene, v_uv + t * vec2(-1.0f, -1.0f)).rgb + texture(uni_Scene, v_uv + t * vec2(1.0f, -1.0f)).rgb
           + texture(uni_Scene, v_uv + t * vec2(-1.0f, 1.0f)).rgb + texture(uni_Scene, v_uv + t * vec2(1.0f, 1.0f)).rgb) * 0.25f;
    float b = max(c.r, max(c.g, c.b));
    float soft = clamp((b - uni_Params.z + uni_Params.w) / (2.0f * uni_Params.w + 0.0001f), 0.0f, 1.0f);
    float k = max(soft * soft * uni_Params.w, b - uni_Params.z) / max(b, 0.0001f);
    out_FragColor = vec4(c * k, 1.0f);
}
