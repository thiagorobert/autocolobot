/*
 * Autocolobot (GPLv3, as the engine): post-processing, separable 9-tap gaussian (5 bilinear fetches).
 */

// FRAGMENT SHADER - POST BLUR
#version 330 core

uniform sampler2D uni_Scene;
uniform vec4 uni_Params;      // xy = step (texel size along the blur direction)

in vec2 v_uv;
out vec4 out_FragColor;

void main()
{
    vec2 d = uni_Params.xy;
    vec3 c = texture(uni_Scene, v_uv).rgb * 0.227027f;
    c += (texture(uni_Scene, v_uv + d * 1.384615f).rgb + texture(uni_Scene, v_uv - d * 1.384615f).rgb) * 0.316216f;
    c += (texture(uni_Scene, v_uv + d * 3.230769f).rgb + texture(uni_Scene, v_uv - d * 3.230769f).rgb) * 0.070270f;
    out_FragColor = vec4(c, 1.0f);
}
