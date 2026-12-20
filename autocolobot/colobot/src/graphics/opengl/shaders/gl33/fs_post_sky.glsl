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
        // a cloud layer on a plane above: nearer the horizon it is seen at a slant, smaller and hazier
        vec2 p = d.xz / (h + 0.10f) * 0.9f + vec2(t * 0.006f, t * 0.003f);
        float n = Fbm(p);
        float n2 = Fbm(p + sun.xz * 0.18f);
        float cover = smoothstep(0.44f, 0.70f, n) * smoothstep(0.0f, 0.10f, h);
        float lit = clamp(0.55f + (n - n2) * 3.5f, 0.0f, 1.0f);
        vec3 cloud = mix(vec3(0.60f, 0.64f, 0.75f), vec3(1.0f, 0.98f, 0.94f), lit) + vec3(1.0f, 0.8f, 0.6f) * 0.25f * pow(s, 4.0f);
        cloud = mix(hor, cloud, smoothstep(0.0f, 0.28f, h));
        c = mix(c, cloud, cover * 0.92f);
    }
    else
        c = mix(hor, vec3(0.52f, 0.57f, 0.64f), smoothstep(0.0f, -0.3f, h));

    c += vec3(3.0f, 2.8f, 2.4f) * smoothstep(0.99935f, 0.9997f, s);
    out_FragColor = vec4(min(c, vec3(1.0f)), 1.0f);
}
