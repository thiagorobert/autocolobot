/*
 * Autocolobot (GPLv3, as the engine): the sky of look 2, drawn behind the scene: a gradient from the horizon's
 * haze to the zenith, the sun and its glow, drifting clouds lit from the sun's side. See CGL33Device::LookSky.
 * The horizon colour is the one the terrain's haze fades to (fs_normal.glsl).
 */

// FRAGMENT SHADER - POST SKY
#version 330 core

uniform vec4 uni_Right;     // camera right * tan(fov x / 2); w = the far sea from high up (0 = as before, see below)
uniform vec4 uni_Up;        // camera up * tan(fov y / 2); w = the volcano's sky (0 = the duel's, see below)
uniform vec4 uni_Fwd;       // camera forward; w = the sky's foot from high up (knob skyfoot, 0 = as before, see below)
uniform vec4 uni_Sun;       // xyz = direction to the sun, w = time (s)
uniform vec4 uni_Eye;       // xyz = the eye (world units), w = the water level (below -1e5: the level has no water)
uniform vec4 uni_Fog;       // x, y = the scene's fog range (world units)
uniform vec4 uni_Mode;      // x = 1: the plain sky (look 1, or no post-processing); yzw = its horizon colour (the level's fog)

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
    // The Volcano Arena (round 5, knob volsky): daylight still, but the air carries the vent's dust: a warm, sulphur
    // haze at the horizon that reaches higher up the sky, a paler blue overhead, clouds with brown-grey undersides
    float vol = uni_Up.w;
    if (vol > 0.0f) { hor = mix(hor, vec3(0.86f, 0.77f, 0.64f), vol); zen = mix(zen, vec3(0.25f, 0.38f, 0.68f), vol); }
    // From high up (2026-12-23, knob skyfoot; nothing below 60 m over the water, as the far sea): the sky's foot
    // was the valley's pale haze, a white band between the sea's blue line and the clouds. Up there the foot is
    // the far air's blue-grey, close to the sea's last tone, so the horizon is a soft line; the clouds that sink
    // towards it take that tone too.
    float foot = uni_Fwd.w * uni_Right.w;
    if (foot > 0.0f) hor = mix(hor, mix(vec3(0.60f, 0.71f, 0.89f), vec3(0.72f, 0.70f, 0.68f), vol), 0.8f * foot);
    vec3 c = mix(hor, zen, pow(clamp(h, 0.0f, 1.0f), 0.48f + 0.22f * vol));
    float s = max(dot(d, sun), 0.0f);
    c += vec3(1.0f, 0.82f, 0.58f) * (0.22f * pow(s, 6.0f) + 0.5f * pow(s, 48.0f));

    if (uni_Mode.x > 0.5f)
    {
        // The plain sky (2026-12-21): where the ground's haze is the level's fog colour, the horizon is that colour;
        // a deeper blue overhead, the sun's glow, and below the horizon a flat sea that fades into the same haze.
        // No clouds and no noise: a few operations per pixel, for the slowest rungs and a software renderer.
        hor = uni_Mode.yzw;
        zen = hor * vec3(0.22f, 0.42f, 0.90f);
        // (no slope at the horizon: seen from high up, the sea below it has faded to the same colour, and a
        // gradient that starts steeply there shows as a line across the sky)
        float k = clamp(h * 2.2f, 0.0f, 1.0f);
        c = mix(hor, zen, 0.9f * k * k * (3.0f - 2.0f * k));
        c += vec3(1.0f, 0.82f, 0.58f) * (0.20f * s * s * s * s + 0.9f * smoothstep(0.9975f, 0.9997f, s));
        if (h <= 0.0f)
        {
            c = hor;
            if (uni_Eye.w > -1.0e5f && uni_Eye.y > uni_Eye.w + 2.0f)
            {
                float dist = (uni_Eye.y - uni_Eye.w) / max(-h, 1.0e-4f);
                float fres = 1.0f + h;
                fres *= fres; fres *= fres;
                vec3 sea = mix(vec3(0.10f, 0.38f, 0.50f), hor, fres * 0.6f);
                c = mix(sea, hor, clamp((dist - uni_Fog.x) / max(uni_Fog.y - uni_Fog.x, 1.0f), 0.0f, 1.0f));
                // (from high up, knob horizon: as below, in the plain sky's colours)
                if (uni_Right.w > 0.0f)
                    c = mix(c, mix(mix(sea, hor * vec3(0.64f, 0.78f, 0.92f), (1.0f - exp(-dist * 0.00022f)) * 0.92f), hor, 0.35f * exp(h * 45.0f)), uni_Right.w);
            }
        }
        out_FragColor = vec4(min(c, vec3(max(uni_Fog.z, 1.0f))), 1.0f);
        return;
    }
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
        // Looking up (the free camera, 2026-12-21): overhead the cloud plane is close, and the shapes above were
        // soft blobs a screen wide. Finer billows and a crisper edge there; nothing changes below ~17 degrees.
        float up = smoothstep(0.30f, 0.75f, h);
        if (up > 0.0f)
            dens += ((Fbm3(q * 8.7f + vec2(4.0f, 13.0f)) - 0.5f) * 0.12f + (Fbm3(q * 23.0f - vec2(7.0f, 2.0f)) - 0.5f) * 0.06f) * up;
        float cover = smoothstep(0.53f, 0.60f - 0.035f * up, dens) * smoothstep(0.0f, 0.07f, h);
        float thick = smoothstep(0.55f, 0.78f, dens);
        // lit from the sun's side: thinner towards the sun = bright, the cloud's own bulk in the way = grey
        float toSun = Fbm(q + sun.xz * 0.16f);
        float lit = clamp(0.62f + (shape - toSun) * 9.0f - thick * 0.30f, 0.0f, 1.0f);
        vec3 cloud = mix(mix(vec3(0.47f, 0.53f, 0.68f), vec3(0.40f, 0.36f, 0.35f), vol), mix(vec3(1.0f, 0.985f, 0.95f), vec3(1.0f, 0.93f, 0.82f), vol), lit);
        cloud += vec3(1.0f, 0.82f, 0.60f) * (0.30f * pow(s, 5.0f) + 0.45f * pow(s, 24.0f)) * (1.0f - 0.6f * thick);   // a bright rim towards the sun
        cloud = mix(hor, cloud, hz);
        c = mix(c, cloud, cover * 0.96f);
    }
    else if (uni_Eye.w > -1.0e5f && uni_Eye.y > uni_Eye.w + 2.0f)
    {
        // Below the horizon, where no land is drawn: the sea the map's rim stands in (2026-12-21; the free camera
        // climbs over the rim, and the map was a tray hanging in grey). The same body colour, sky reflection, haze
        // and far fog as the lakes (fs_normal.glsl), so the horizon is the sky's own colour.
        float dist = (uni_Eye.y - uni_Eye.w) / max(-h, 1.0e-4f);
        vec2 P = uni_Eye.xz + d.xz * dist;
        float near = exp(-dist * 0.0007f);              // the swell fades with distance (it would shimmer)
        float w1 = Fbm3(P * 0.0045f + vec2(t * 0.020f, t * 0.012f));
        float w2 = Fbm3(P * 0.016f - vec2(t * 0.045f, -t * 0.030f));
        vec2 slope = (vec2(w1, w2) - 0.5f) * 0.55f + (vec2(w2, w1) - 0.5f) * 0.25f;
        vec3 N = normalize(vec3(slope.x * near, 1.0f, slope.y * near));
        float fres = pow(1.0f - clamp(dot(N, -d), 0.0f, 1.0f), 4.0f);
        vec3 sea = vec3(0.055f, 0.27f, 0.42f) * (0.86f + 0.5f * (w1 - 0.5f) * near + 0.25f * (w2 - 0.5f) * near);
        sea = mix(sea, mix(vec3(0.78f, 0.83f, 0.96f), hor, vol), clamp(fres * 0.75f, 0.0f, 1.0f));
        sea += vec3(1.0f, 0.95f, 0.85f) * pow(max(dot(reflect(-sun, N), -d), 0.0f), 90.0f) * 0.55f * near;
        vec3 sea0 = sea;
        sea = mix(sea, hor, (1.0f - exp(-dist * 0.00042f)) * 0.55f);
        c = mix(sea, hor, clamp((dist - uni_Fog.x) / max(uni_Fog.y - uni_Fog.x, 1.0f), 0.0f, 1.0f));
        if (uni_Right.w > 0.0f)
        {
            // From high up (2026-12-21, knob horizon): with the land's fog the sea was white from the fog's end
            // out, a band a hand wide under the horizon from 220 m: a wall of fog, not distance. Up there the
            // air below is thin: the sea drifts to a hazy blue instead, never all the way, and ends in a line
            // under the sky's pale foot.
            float hz = 1.0f - exp(-dist * 0.00022f);
            // (skyfoot: under the volcano's warm sky the far sea is not the duel's blue; the last degree goes
            // further towards the sky's foot)
            vec3 far = mix(sea0, mix(vec3(0.50f, 0.62f, 0.81f), vec3(0.60f, 0.63f, 0.68f), vol * uni_Fwd.w), hz * 0.92f);
            far = mix(far, hor, mix(0.35f, 0.75f, uni_Fwd.w) * exp(h * 45.0f));          // (the last degree: the haze thickens)
            c = mix(c, far, uni_Right.w);
        }
    }
    else
        c = mix(hor, vec3(0.52f, 0.57f, 0.64f), smoothstep(0.0f, -0.3f, h));

    c += vec3(3.0f, 2.8f, 2.4f) * smoothstep(0.99935f, 0.9997f, s);
    // (w = 1: the target is R11F_G11F_B10F, whose blue has 32 steps from 0.5 to 1.0: half a step of noise against bands)
    if (uni_Fog.w > 0.5f)
        c *= 1.0f + (fract(sin(dot(gl_FragCoord.xy, vec2(12.9898f, 78.233f))) * 43758.5453f) - 0.5f) * vec3(0.0156f, 0.0156f, 0.0312f);
    out_FragColor = vec4(min(c, vec3(max(uni_Fog.z, 1.0f))), 1.0f);     // (z = the brightest value the target holds)
}
