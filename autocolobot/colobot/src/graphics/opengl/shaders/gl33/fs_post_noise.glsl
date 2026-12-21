/*
 * Autocolobot (GPLv3, as the engine): look 2 for phones (2026-12-21). The ground's shader (fs_normal.glsl) builds
 * its detail from ~110 hash evaluations per pixel, half of a frame on a phone's GPU. This pass draws the same noise
 * once into a 512 x 512 texture that repeats: r and b = two fields of the 4-octave noise (LFbm) over 32 x 32 of its
 * cells, g = the single-octave noise (LNoise) over 64 x 64 cells. The shader then reads it with a texture fetch.
 * LFbm turns each octave, so it does not repeat by itself: over the last quarter of the tile it is cross-faded into
 * its own continuation from the other side (the contrast kept: the mix of two fields is flatter than either).
 */

// FRAGMENT SHADER - POST NOISE
#version 330 core

in vec2 v_uv;
out vec4 out_FragColor;

float LHash(vec2 p)
{
    vec3 p3 = fract(vec3(p.xyx) * 0.1031f);
    p3 += dot(p3, p3.yzx + 33.33f);
    return fract((p3.x + p3.y) * p3.z);
}

float LNoise(vec2 p)
{
    vec2 i = floor(p), f = fract(p);
    vec2 u = f * f * (3.0f - 2.0f * f);
    return mix(mix(LHash(i), LHash(i + vec2(1.0f, 0.0f)), u.x),
               mix(LHash(i + vec2(0.0f, 1.0f)), LHash(i + vec2(1.0f, 1.0f)), u.x), u.y);
}

// (the lattice wraps at 64)
float LNoiseWrap(vec2 p)
{
    vec2 i = floor(p), f = fract(p);
    vec2 u = f * f * (3.0f - 2.0f * f);
    vec2 j = mod(i + 1.0f, 64.0f);
    i = mod(i, 64.0f);
    return mix(mix(LHash(i), LHash(vec2(j.x, i.y)), u.x),
               mix(LHash(vec2(i.x, j.y)), LHash(j), u.x), u.y);
}

float LFbm(vec2 p)
{
    float a = 0.5f, s = 0.0f;
    for (int i = 0; i < 4; i++)
    {
        s += a * LNoise(p);
        p = mat2(1.6f, 1.2f, -1.2f, 1.6f) * p + vec2(17.1f, 9.7f);
        a *= 0.5f;
    }
    return s * 1.0667f;
}

float FbmWrap(vec2 p, vec2 seed)
{
    const float T = 32.0f;
    vec2 w = smoothstep(0.75f, 1.0f, p / T);
    float a = LFbm(p + seed), b = LFbm(p - vec2(T, 0.0f) + seed), c = LFbm(p - vec2(0.0f, T) + seed), d = LFbm(p - vec2(T, T) + seed);
    vec4 k = vec4((1.0f - w.x) * (1.0f - w.y), w.x * (1.0f - w.y), (1.0f - w.x) * w.y, w.x * w.y);
    float v = dot(k, vec4(a, b, c, d) - 0.5f) * inversesqrt(dot(k, k));
    return clamp(0.5f + v, 0.0f, 1.0f);
}

void main()
{
    vec2 uv = gl_FragCoord.xy / 512.0f;
    out_FragColor = vec4(FbmWrap(uv * 32.0f, vec2(0.0f)), LNoiseWrap(uv * 64.0f), FbmWrap(uv * 32.0f, vec2(71.0f, 113.0f)), 1.0f);
}
