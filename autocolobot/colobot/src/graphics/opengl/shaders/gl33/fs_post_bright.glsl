/*
 * Autocolobot (GPLv3, as the engine): post-processing, bright pass (the scene downsampled 4x, what is above the
 * threshold kept, with a soft knee).
 */

// FRAGMENT SHADER - POST BRIGHT PASS
#version 330 core

uniform sampler2D uni_Scene;
uniform vec4 uni_Params;      // xy = source texel size, z = threshold, w = knee

in vec2 v_uv;
out vec4 out_FragColor;

void main()
{
    vec2 t = uni_Params.xy;
    vec3 c = (texture(uni_Scene, v_uv + t * vec2(-1.0f, -1.0f)).rgb + texture(uni_Scene, v_uv + t * vec2(1.0f, -1.0f)).rgb
            + texture(uni_Scene, v_uv + t * vec2(-1.0f, 1.0f)).rgb + texture(uni_Scene, v_uv + t * vec2(1.0f, 1.0f)).rgb) * 0.25f;
    float b = max(c.r, max(c.g, c.b));
    float soft = clamp((b - uni_Params.z + uni_Params.w) / (2.0f * uni_Params.w + 0.0001f), 0.0f, 1.0f);
    float k = max(soft * soft * uni_Params.w, b - uni_Params.z) / max(b, 0.0001f);
    out_FragColor = vec4(c * k, 1.0f);
}
