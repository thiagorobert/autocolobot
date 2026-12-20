/*
 * Autocolobot (GPLv3, as the engine): post-processing, the final pass to the screen: FXAA, bloom, grade
 * (contrast curve, split toning, saturation), vignette, dither.
 */

// FRAGMENT SHADER - POST FINAL
#version 330 core

uniform sampler2D uni_Scene;
uniform sampler2D uni_Bloom;
uniform sampler2D uni_BloomWide;
uniform vec4 uni_Params;      // xy = scene texel size, z = bloom strength, w = FXAA on
uniform vec4 uni_Grade;       // x = contrast, y = saturation, z = vignette, w = split toning

in vec2 v_uv;
out vec4 out_FragColor;

float Luma(vec3 c) { return dot(c, vec3(0.299f, 0.587f, 0.114f)); }

// FXAA (the compact "console" variant of T. Lottes' FXAA 3)
vec3 Fxaa(vec2 uv)
{
    vec2 t = uni_Params.xy;
    vec3 rgbNW = texture(uni_Scene, uv + vec2(-1.0f, -1.0f) * t).rgb;
    vec3 rgbNE = texture(uni_Scene, uv + vec2(1.0f, -1.0f) * t).rgb;
    vec3 rgbSW = texture(uni_Scene, uv + vec2(-1.0f, 1.0f) * t).rgb;
    vec3 rgbSE = texture(uni_Scene, uv + vec2(1.0f, 1.0f) * t).rgb;
    vec3 rgbM = texture(uni_Scene, uv).rgb;
    float lumaNW = Luma(rgbNW), lumaNE = Luma(rgbNE), lumaSW = Luma(rgbSW), lumaSE = Luma(rgbSE), lumaM = Luma(rgbM);
    float lumaMin = min(lumaM, min(min(lumaNW, lumaNE), min(lumaSW, lumaSE)));
    float lumaMax = max(lumaM, max(max(lumaNW, lumaNE), max(lumaSW, lumaSE)));
    if (lumaMax - lumaMin < max(0.03f, lumaMax * 0.10f)) return rgbM;
    vec2 dir = vec2(-((lumaNW + lumaNE) - (lumaSW + lumaSE)), (lumaNW + lumaSW) - (lumaNE + lumaSE));
    float dirReduce = max((lumaNW + lumaNE + lumaSW + lumaSE) * 0.03125f, 0.0078125f);
    float rcpDirMin = 1.0f / (min(abs(dir.x), abs(dir.y)) + dirReduce);
    dir = clamp(dir * rcpDirMin, vec2(-8.0f), vec2(8.0f)) * t;
    vec3 rgbA = 0.5f * (texture(uni_Scene, uv + dir * (1.0f / 3.0f - 0.5f)).rgb + texture(uni_Scene, uv + dir * (2.0f / 3.0f - 0.5f)).rgb);
    vec3 rgbB = rgbA * 0.5f + 0.25f * (texture(uni_Scene, uv + dir * -0.5f).rgb + texture(uni_Scene, uv + dir * 0.5f).rgb);
    float lumaB = Luma(rgbB);
    return (lumaB < lumaMin || lumaB > lumaMax) ? rgbA : rgbB;
}

void main()
{
    vec3 c = (uni_Params.w > 0.5f) ? Fxaa(v_uv) : texture(uni_Scene, v_uv).rgb;

    // bloom: a tight and a wide glow, added (screen-like, so whites don't clip hard)
    vec3 bloom = texture(uni_Bloom, v_uv).rgb * 0.6f + texture(uni_BloomWide, v_uv).rgb * 0.7f;
    c = c + bloom * uni_Params.z * (1.0f - 0.35f * c);

    // grade: an S curve for contrast, warm highlights / cool shadows, saturation
    float l = Luma(c);
    vec3 curve = c * c * (3.0f - 2.0f * c);
    c = mix(c, curve, uni_Grade.x);
    c += uni_Grade.w * mix(vec3(-0.020f, 0.004f, 0.032f), vec3(0.030f, 0.012f, -0.028f), smoothstep(0.15f, 0.85f, l));
    c = mix(vec3(Luma(c)), c, uni_Grade.y);

    // vignette
    vec2 q = v_uv - 0.5f;
    c *= 1.0f - uni_Grade.z * smoothstep(0.18f, 0.85f, dot(q, q) * 1.6f);

    // dither (hides banding in the sky and the vignette)
    float n = fract(sin(dot(gl_FragCoord.xy, vec2(12.9898f, 78.233f))) * 43758.5453f);
    c += (n - 0.5f) / 255.0f;

    out_FragColor = vec4(clamp(c, 0.0f, 1.0f), 1.0f);
}
