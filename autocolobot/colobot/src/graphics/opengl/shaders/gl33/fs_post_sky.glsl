/*
 * Autocolobot (GPLv3, as the engine): the sky of look 2, drawn behind the scene: a gradient from the horizon's
 * haze to the zenith, the sun and its glow, drifting clouds lit from the sun's side. See CGL33Device::LookSky.
 * The horizon colour is the one the terrain's haze fades to (fs_normal.glsl).
 */

// FRAGMENT SHADER - POST SKY
#version 330 core

uniform vec4 uni_Right;     // camera right * tan(fov x / 2)
uniform vec4 uni_Up;        // camera up * tan(fov y / 2)
uniform vec4 uni_Fwd;       // camera forward
uniform vec4 uni_Sun;       // xyz = direction to the sun, w = time (s)

in vec2 v_uv;
out vec4 out_FragColor;

float Hash(vec2 p)
{
    vec3 p3 = fract(vec3(p.xyx) * 0.1031f);
    p3 += dot(p3, p3.yzx + 33.33f);
    return fract((p3.x + p3.y) * p3.z);
}

float Noise(vec2 p)
{
    vec2 i = floor(p), f = fract(p);
    vec2 u = f * f * (3.0f - 2.0f * f);
    return mix(mix(Hash(i), Hash(i + vec2(1.0f, 0.0f)), u.x), mix(Hash(i + vec2(0.0f, 1.0f)), Hash(i + vec2(1.0f, 1.0f)), u.x), u.y);
}

float Fbm(vec2 p)
{
    float a = 0.5f, s = 0.0f;
    for (int i = 0; i < 5; i++)
    {
        s += a * Noise(p);
        p = mat2(1.6f, 1.2f, -1.2f, 1.6f) * p + vec2(17.1f, 9.7f);
        a *= 0.5f;
    }
    return s;
}

float Fbm3(vec2 p)
{
    float a = 0.5f, s = 0.0f;
    for (int i = 0; i < 3; i++)
    {
        s += a * Noise(p);
        p = mat2(1.6f, 1.2f, -1.2f, 1.6f) * p + vec2(17.1f, 9.7f);
        a *= 0.5f;
    }
    return s * 1.1429f;
}

void main()
{
    vec2 q = v_uv * 2.0f - 1.0f;
    vec3 d = normalize(uni_Fwd.xyz + q.x * uni_Right.xyz + q.y * uni_Up.xyz);
    vec3 sun = uni_Sun.xyz;
    float t = uni_Sun.w;
    float h = d.y;

    vec3 zen = vec3(0.20f, 0.38f, 0.78f), hor = vec3(0.78f, 0.80f, 0.90f);
    vec3 c = mix(hor, zen, pow(clamp(h, 0.0f, 1.0f), 0.48f));
    float s = max(dot(d, sun), 0.0f);
    c += vec3(1.0f, 0.82f, 0.58f) * (0.22f * pow(s, 6.0f) + 0.5f * pow(s, 48.0f));

    if (h > 0.0f)
    {
        // Clouds on a plane above; nearer the horizon it is seen at a slant, smaller and hazier.
        // (Until 2026-12-21 this was one soft noise layer: wisps smeared towards the horizon.)
        float inv = 1.0f / (h + 0.12f);
        float hz = smoothstep(0.0f, 0.24f, h);
        // high, thin streaks drifting slowly
        vec2 pc = d.xz * inv * 0.30f + vec2(t * 0.0016f, t * 0.0007f);
        float ci = Fbm3(vec2(pc.x * 0.7f + pc.y * 0.35f, pc.y * 2.8f - pc.x * 0.4f));
        c = mix(c, vec3(0.97f, 0.97f, 1.0f), smoothstep(0.50f, 0.82f, ci) * 0.30f * hz);
        // heaped clouds: big shapes pushed around by a slow warp, billows on their edges
        vec2 p = d.xz * inv * 1.25f + vec2(t * 0.0090f, t * 0.0042f);
        vec2 w = vec2(Fbm3(p * 0.6f + vec2(3.1f, 7.3f)), Fbm3(p * 0.6f + vec2(-5.7f, 1.9f))) - 0.5f;
        vec2 q = p + w * 0.7f;
        float shape = Fbm(q);
        float dens = shape + (Fbm3(q * 3.3f + vec2(11.0f, 5.0f)) - 0.5f) * 0.22f;
        float cover = smoothstep(0.53f, 0.60f, dens) * smoothstep(0.0f, 0.07f, h);
        float thick = smoothstep(0.55f, 0.78f, dens);
        // lit from the sun's side: thinner towards the sun = bright, the cloud's own bulk in the way = grey
        float toSun = Fbm(q + sun.xz * 0.16f);
        float lit = clamp(0.62f + (shape - toSun) * 9.0f - thick * 0.30f, 0.0f, 1.0f);
        vec3 cloud = mix(vec3(0.47f, 0.53f, 0.68f), vec3(1.0f, 0.985f, 0.95f), lit);
        cloud += vec3(1.0f, 0.82f, 0.60f) * (0.30f * pow(s, 5.0f) + 0.45f * pow(s, 24.0f)) * (1.0f - 0.6f * thick);   // a bright rim towards the sun
        cloud = mix(hor, cloud, hz);
        c = mix(c, cloud, cover * 0.96f);
    }
    else
        c = mix(hor, vec3(0.52f, 0.57f, 0.64f), smoothstep(0.0f, -0.3f, h));

    c += vec3(3.0f, 2.8f, 2.4f) * smoothstep(0.99935f, 0.9997f, s);
    out_FragColor = vec4(min(c, vec3(1.0f)), 1.0f);
}
