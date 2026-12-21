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
uniform highp sampler2D uni_Depth;   // the opaque world's depth (look 2)
uniform vec4 uni_Dof;         // x = 1/near, y = 1/far, z = focus distance (0 = off), w = largest blur radius (pixels)
uniform vec4 uni_Grade;       // x = contrast, y = saturation, z = vignette, w = split toning

uniform vec4 uni_Hdr;         // x = 1: the scene holds light above white (a float target), y = exposure, z = shoulder

in vec2 v_uv;
out vec4 out_FragColor;

// HDR (2026-12-21): the tone curve. Values up to the shoulder pass unchanged, so the palette of everything lit
// normally stays as it is; above it they roll off towards white (Reinhard on the excess, slope 1 at the shoulder):
// 1.0 -> 0.90, 2 -> 0.97, 4 -> 0.99 at shoulder 0.8. Per channel, so a bright fire goes orange -> yellow -> white.
vec3 Tone(vec3 x)
{
    x *= uni_Hdr.y;
    float k = uni_Hdr.z;
    vec3 y = max(x - k, vec3(0.0f)) / (1.0f - k);
    return min(x, vec3(k)) + (1.0f - k) * y / (1.0f + y);
}

// The scene as the eye gets it: tone-mapped first, so FXAA and the depth of field work on display values
vec3 Scn(vec2 uv)
{
    vec3 c = texture(uni_Scene, uv).rgb;
    return (uni_Hdr.x > 0.5f) ? Tone(c) : c;
}

float Luma(vec3 c) { return dot(c, vec3(0.299f, 0.587f, 0.114f)); }

// FXAA (the compact "console" variant of T. Lottes' FXAA 3)
vec3 Fxaa(vec2 uv)
{
    vec2 t = uni_Params.xy;
    vec3 rgbNW = Scn(uv + vec2(-1.0f, -1.0f) * t);
    vec3 rgbNE = Scn(uv + vec2(1.0f, -1.0f) * t);
    vec3 rgbSW = Scn(uv + vec2(-1.0f, 1.0f) * t);
    vec3 rgbSE = Scn(uv + vec2(1.0f, 1.0f) * t);
    vec3 rgbM = Scn(uv);
    float lumaNW = Luma(rgbNW), lumaNE = Luma(rgbNE), lumaSW = Luma(rgbSW), lumaSE = Luma(rgbSE), lumaM = Luma(rgbM);
    float lumaMin = min(lumaM, min(min(lumaNW, lumaNE), min(lumaSW, lumaSE)));
    float lumaMax = max(lumaM, max(max(lumaNW, lumaNE), max(lumaSW, lumaSE)));
    if (lumaMax - lumaMin < max(0.03f, lumaMax * 0.10f)) return rgbM;
    vec2 dir = vec2(-((lumaNW + lumaNE) - (lumaSW + lumaSE)), (lumaNW + lumaSW) - (lumaNE + lumaSE));
    float dirReduce = max((lumaNW + lumaNE + lumaSW + lumaSE) * 0.03125f, 0.0078125f);
    float rcpDirMin = 1.0f / (min(abs(dir.x), abs(dir.y)) + dirReduce);
    dir = clamp(dir * rcpDirMin, vec2(-8.0f), vec2(8.0f)) * t;
    vec3 rgbA = 0.5f * (Scn(uv + dir * (1.0f / 3.0f - 0.5f)) + Scn(uv + dir * (2.0f / 3.0f - 0.5f)));
    vec3 rgbB = rgbA * 0.5f + 0.25f * (Scn(uv + dir * -0.5f) + Scn(uv + dir * 0.5f));
    float lumaB = Luma(rgbB);
    return (lumaB < lumaMin || lumaB > lumaMax) ? rgbA : rgbB;
}

// How far out of focus the background at uv is (0..1); the subject and everything nearer stay sharp
float SceneZ(vec2 uv) { return 1.0f / mix(uni_Dof.x, uni_Dof.y, texture(uni_Depth, uv).r); }

float g_focus = 1.0f;

float Coc(vec2 uv)
{
    return clamp((SceneZ(uv) - g_focus * 1.6f) / (g_focus * 5.0f), 0.0f, 1.0f);
}

void main()
{
    vec3 c = (uni_Params.w > 0.5f) ? Fxaa(v_uv) : Scn(v_uv);

    if (uni_Dof.z > 0.0f)
    {
        // focus on what the camera looks at, or on what is in the middle of the frame if that is farther (so the
        // centre of the picture is never blurred); only close shots blur at all
        g_focus = max(uni_Dof.z, min(SceneZ(vec2(0.5f, 0.5f)), SceneZ(vec2(0.5f, 0.40f))));
        float close = 1.0f - clamp((g_focus - 50.0f) / 40.0f, 0.0f, 1.0f);
        float coc = Coc(v_uv) * close;
        if (coc > 0.03f)
        {
            // 12 taps on a spiral; a tap that is in focus itself (a unit in front) does not smear outwards
            vec3 acc = c;
            float wsum = 1.0f;
            for (int i = 0; i < 12; i++)
            {
                float a = float(i) * 2.399963f;
                vec2 uv = v_uv + vec2(cos(a), sin(a)) * sqrt((float(i) + 0.5f) / 12.0f) * coc * uni_Dof.w * uni_Params.xy;
                float w = smoothstep(0.0f, 0.12f, Coc(uv) * close) + 0.02f;
                acc += Scn(uv) * w;
                wsum += w;
            }
            c = acc / wsum;
        }
    }

    // bloom: a tight and a wide glow, added (screen-like, so whites don't clip hard)
    vec3 bloom = (texture(uni_Bloom, v_uv).rgb * 0.6f + texture(uni_BloomWide, v_uv).rgb * 0.7f) * uni_Params.z;
    if (uni_Hdr.x > 0.5f) bloom = 1.0f - exp(-bloom);      // HDR: the glow's own roll-off (the same for a faint one)
    c = c + bloom * (1.0f - 0.35f * c);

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
