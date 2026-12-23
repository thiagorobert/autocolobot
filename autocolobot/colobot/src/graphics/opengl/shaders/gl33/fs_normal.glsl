/*
 * This file is part of the Colobot: Gold Edition source code
 * Copyright (C) 2001-2014, Daniel Roux, EPSITEC SA & TerranovaTeam
 * http://epsitec.ch; http://colobot.info; http://github.com/colobot
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see http://gnu.org/licenses
 */

// FRAGMENT SHADER - NORMAL MODE
#version 330 core

#define CONFIG_QUALITY_SHADOWS 1

// Autocolobot (2026-12-21): what the device compiles in (CGL33Device::Create puts the #defines after the #version
// line; look knobs "shadermax" and "lite"). LOOK_MAX = the highest look level this program can draw: a software
// renderer (SwiftShader) pays for every branch of a shader, taken or not, so the page's low preset compiles the
// look's code out (see autocolobot/web/README.md). LOOK_LITE = lit per vertex (vs_normal.glsl), no shadow map.
#ifndef LOOK_MAX
#define LOOK_MAX 2
#endif

// Autocolobot perf (2026-12-23): the program's variants. The device compiles this file once per look level and kind of
// surface in use (LOOK_LEVEL = 0..2, LOOK_KIND = the y of uni_Look; CGL33Device::AcVariantGet), so the level and the
// kind are constants here and the code of every other kind is not in the program at all. One program with the
// kind as a uniform cost a phone's GPU (Mali-G610) the same with the look's parts switched off as with them on:
// it paid for branches not taken (a level of the game: 32 ms a frame against 19 with look 2's code compiled out).
// Without the two defines (look knob "variants" 0) the level and the kind are read from uni_Look, as before.
#ifdef LOOK_KIND
#define LOOKX float(LOOK_LEVEL)
#define LOOKY float(LOOK_KIND)
#else
#define LOOKX uni_Look.x
#define LOOKY uni_Look.y
#endif

uniform sampler2D uni_PrimaryTexture;
uniform sampler2D uni_SecondaryTexture;
uniform sampler2DShadow uni_ShadowTexture;

uniform bool uni_PrimaryTextureEnabled;
uniform bool uni_SecondaryTextureEnabled;
uniform bool uni_ShadowTextureEnabled;

uniform bool uni_FogEnabled;
uniform vec2 uni_FogRange;
uniform vec4 uni_FogColor;

uniform float uni_ShadowColor;

// Autocolobot (#741): 0 = vertex colour x texture (default), 1 = texture x factor, 2 = texture + factor
uniform int uni_TextureMixMode;
uniform vec4 uni_TextureFactor;

uniform bool uni_AlphaTestEnabled;
uniform float uni_AlphaReference;

struct LightParams
{
    vec4 Position;
    vec4 Ambient;
    vec4 Diffuse;
    vec4 Specular;
};

uniform vec4 uni_AmbientColor;
uniform vec4 uni_DiffuseColor;
// Autocolobot: global (scene) ambient, GL_LIGHT_MODEL_AMBIENT in the fixed-function gl14 device
uniform vec4 uni_GlobalAmbient;
uniform vec4 uni_SpecularColor;

uniform int uni_LightCount;
uniform LightParams uni_Light[4];

in VertexData
{
    vec4 Color;
    // centroid (autocolobot 2026-12-21): with MSAA a pixel on a triangle's edge was sampled outside the triangle,
    // i.e. past the terrain tile's edge in its texture: rows of dark dots on distant snow
    centroid vec2 TexCoord0;
    vec2 TexCoord1;
    vec3 Normal;
    vec4 ShadowCoord;
    vec4 LightColor;
    float Distance;
    vec3 ViewDir;
    vec3 WorldPos;
} data;

// Autocolobot look (2026-12-19): x = level (0 = the stock shading below, unchanged), y = kind of surface being
// drawn (0 other, 1 terrain, 2 object), z = time (s)
uniform vec4 uni_Look;
// Autocolobot look, parts with a knob of their own (2026-12-21: what each costs a phone's GPU, ?bench=1; a cheaper
// look 2 for the phone rungs): x = terrain (look knob qterrain: 1 = look 2's procedural ground, 0 = as look 1),
// y = bump mapping of the ground (qbump), z = soft shadows (qshadow: 1 = 9 taps, 0 = 1), w = objects (qobj: 1 = look
// 2's materials and sky reflections, 0 = as look 1)
uniform vec4 uni_LookQ;
uniform vec4 uni_LookQ2;    // x = water (qwater: 1 = look 2's, 0 = as look 1), y = half the map's side (the rim; 0 = off), z = fill light in the shade, w = snow laid per pixel (knob snow)

uniform vec4 uni_LookQ3;    // x = the bump's height in parts (knob bumpw; see LBump3), y = the rock's edge on slopes drawn sharp (knob rockedge), z = the near grass's finest layers fade by pixel size (knob grassfade), w = form in the snow's surface (knob snowform)

// The ground's map (2026-12-21; CTerrain::AcCreateGroundMap, one texture over the whole terrain, made at load):
// rg = the x and z of the relief's normal, laid smooth (a cubic through the grid's heights), b = how much of the
// tile there is grass (blurred), a = the smooth height
// (look 6, 2026-12-21) x = the water's own depth per pixel (knob waterz), y = the shore's foam as a line (knob shore)
uniform vec4 uni_LookQ4;    // z = the scorch mark as burnt ground (knob scorch)
uniform vec4 uni_LookFogH;  // the land's haze by height (knob foggrade): x = how much (0 = by distance alone), y = the valley's floor (world units), z = 1 / the haze's height, w = the far floor's haze against what distance alone gives
uniform sampler2D uni_LookMap;
uniform vec4 uni_LookMapP;  // x = 1 / the map's side (0 = no map), y = its normals are used (knob nmap), z = its grass (knob grassmap), w = the grass's edge without specks (knob grassedge)

// The full game (2026-12-22): where look 2's own sky is not drawn (any level but the code battle's map; CEngine::
// AcLookFit) the light's colours are the level's. x = 1: in use, y = how much haze the level's air has (0 = none: the
// Moon), z = how much of a mirror a metal may be (little under a black sky)
uniform vec4 uni_LookLvl;
uniform vec4 uni_LookLvlZen;      // rgb = the level's sky overhead
uniform vec4 uni_LookLvlHor;      // rgb = its horizon
uniform vec4 uni_LookLvlFog;      // rgb = its fog colour
uniform vec4 uni_LookTintSky;     // rgb = LOOK_SKY_TINT for this level (hue only; the stock brightness is kept)
uniform vec4 uni_LookTintGnd;
uniform vec4 uni_LookTintShadow;

// The Volcano Arena (round 5, 2026-12-22; CTerrain::AcArena, knob arena): the autonomous battle's map is a caldera:
// a cone in a lagoon inside a ring of mountains. Its ground is laid by rule from where a point lies (distance from
// the map's middle, height, slope), not from the tiles: basalt and ash on the cone, fissures that glow towards the
// vent at its top, black sand at the lagoon, grass on the ring's crest and outside it. x = 1: in use, y = the
// fissures' glow (knob lava), z = how far the volcano's ground reaches (world units), w = the vent's flicker (0..1)
uniform vec4 uni_LookArena;
// (round 6) x = the lava channels' reach (knob flows: 1 = as designed, 0 = none, only the cracks), y = the cone's
// shading (knob cone: darker and greyer towards the summit, gullies down the fall line, the flat top lit as a dome;
// 0 = none), z = the crater (knob crater: the ground round the vent lit as a bowl; 0 = none), w = (round 7) how much
// the channels wind and change width near the vent (knob meander: 0 = round 6's straight spokes)
uniform vec4 uni_LookArena2;
uniform vec4 uni_LookArenaHor;    // rgb = the horizon's haze over the volcano (the sky pass has the same)

const vec3 LOOK_SUN_TINT = vec3(1.10, 1.00, 0.86);       // warm key light
const vec3 LOOK_SKY_TINT = vec3(0.86, 0.98, 1.22);       // cool ambient from above
const vec3 LOOK_GROUND_TINT = vec3(0.80, 0.74, 0.56);    // bounce from below
const vec3 LOOK_SHADOW_TINT = vec3(0.74, 0.84, 1.06);    // shadows lean blue

out vec4 out_FragColor;

// HDR (2026-12-21): the brightest value the scene target holds (uni_LookEnv.z: 1 = RGBA8, as stock; more = a float
// target, where light above white is kept for the bloom and the tone curve of fs_post_final.glsl)
#if LOOK_MAX >= 2
#define LOOK_WHITE max(uni_LookEnv.z, 1.0f)
#else
#define LOOK_WHITE 1.0f
#endif

#if LOOK_MAX >= 2
// ---- Autocolobot look 2 (2026-12-20; uni_Look.x >= 2): procedural terrain detail, shoreline, water, physically
// based object shading with sky reflections. Distances are engine units (4 units = 1 m).
uniform vec4 uni_LookEnv;   // x = water level, y = 1 when the level has water, z = the target's white (see LOOK_WHITE), w = 1: dither (R11F_G11F_B10F)
uniform vec4 uni_LookSun;   // xyz = direction to the sun (world)
uniform highp sampler2D uni_LookDepth;   // the opaque world's depth (CDevice::LookDepthPass), on unit 3
uniform vec4 uni_LookDepthP;            // x = 1/near (0 = no depth texture), y = 1/far, zw = 1/size

float LSceneZ()
{
    return 1.0f / mix(uni_LookDepthP.x, uni_LookDepthP.y, texture(uni_LookDepth, gl_FragCoord.xy * uni_LookDepthP.zw).r);
}

uniform vec4 uni_LookScorch[4];   // xyz = where a unit blew up, w = strength of the scorch mark (0 = none)
uniform vec4 uni_LookPLN;         // x = number of effect lights (shots in flight, explosions; CParticle::AcLights)
uniform vec4 uni_LookPLPos[8];    // xyz = position, w = radius
uniform vec4 uni_LookPLCol[8];    // rgb

vec3 LEffectLights(vec3 P, vec3 N)
{
    vec3 sum = vec3(0.0f);
    int n = int(uni_LookPLN.x + 0.5f);
    for (int i = 0; i < 8; i++)
    {
        if (i >= n) break;
        vec3 d = uni_LookPLPos[i].xyz - P;
        float r = uni_LookPLPos[i].w;
        float q = dot(d, d) / (r * r);
        if (q < 1.0f)
        {
            float att = (1.0f - q) * (1.0f - q) / (1.0f + 8.0f * q);
            float nl = clamp(dot(N, d * inversesqrt(dot(d, d) + 0.01f)) * 0.7f + 0.3f, 0.0f, 1.0f);
            sum += uni_LookPLCol[i].rgb * (att * nl);
        }
    }
    return sum;
}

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

// Look 2 for phones (2026-12-21; uni_LookQ.x = 2): the same noise read from a texture (fs_post_noise.glsl draws it
// once: r and b = LFbm over 32 x 32 cells, g = LNoise over 64 x 64, repeating). One fetch instead of 16 or 4 hash
// evaluations; the ground uses ~25 of these per pixel, half of a frame on a Mali-G610.
uniform sampler2D uni_LookNoise;

// (smooth between texels: plain bilinear leaves facets in the bump mapping)
vec4 TTex(vec2 uv)
{
    uv = uv * 512.0f + 0.5f;
    vec2 i = floor(uv), f = fract(uv);
    f = f * f * (3.0f - 2.0f * f);
    return texture(uni_LookNoise, (i + f - 0.5f) * (1.0f / 512.0f));
}

float TFbm(vec2 p)
{
    if (uni_LookQ.x > 1.5f) return TTex(p * (1.0f / 32.0f)).r;
    return LFbm(p);
}

// (a second field: where two noises must not follow each other)
float TFbm2(vec2 p)
{
    if (uni_LookQ.x > 1.5f) return TTex(p * (1.0f / 32.0f)).b;
    return LFbm(p);
}

float TNoise(vec2 p)
{
    if (uni_LookQ.x > 1.5f) return texture(uni_LookNoise, p * (1.0f / 64.0f)).g;
    return LNoise(p);
}

// The patches of the ground (5 m): from the texture it would repeat every 180 m, so two fields are laid across each
// other, the second turned and a little larger
float TClump(vec2 p)
{
    if (uni_LookQ.x > 1.5f)
    {
        float a = TTex(p * (1.0f / 32.0f)).r;
        float b = TTex(vec2(p.x * 0.8f + p.y * 0.6f, p.y * 0.8f - p.x * 0.6f) * (0.83f / 32.0f) + 0.37f).b;
        return clamp(0.5f + (a + b - 1.0f) * 0.7071f, 0.0f, 1.0f);
    }
    return LFbm(p);
}

// The sky seen in direction d (reflections, ambient): horizon to zenith, the ground below, the sun's glow.
vec3 LSky(vec3 d, float rough)
{
    vec3 zen = vec3(0.30f, 0.44f, 0.80f), hor = vec3(0.80f, 0.82f, 0.90f), gnd = vec3(0.24f, 0.27f, 0.17f);
    if (uni_LookLvl.x > 0.5f)
    {
        zen = uni_LookLvlZen.rgb; hor = uni_LookLvlHor.rgb;
        gnd = uni_LookTintGnd.rgb * (0.10f + 0.22f * dot(hor, vec3(0.299f, 0.587f, 0.114f)));
    }
    else if (uni_LookArena.x > 0.5f) { hor = uni_LookArenaHor.rgb; zen = vec3(0.27f, 0.40f, 0.72f); gnd = vec3(0.17f, 0.17f, 0.13f); }
    vec3 c = mix(hor, zen, pow(clamp(d.y, 0.0f, 1.0f), 0.55f));
    c = mix(c, gnd, smoothstep(0.0f, -(0.08f + 0.5f * rough), d.y));
    float s = max(dot(d, uni_LookSun.xyz), 0.0f);
    c += vec3(1.0f, 0.86f, 0.62f) * (pow(s, mix(500.0f, 6.0f, rough)) * mix(5.0f, 0.25f, rough) + 0.12f * pow(s, 5.0f));
    return c;
}

// The material table (2026-12-21) of the remodelled kit: its models take their colour from flat swatches of one
// palette texture (objects/ackit.png, 8 x 8 cells; tools/blender/remodel/kit.py PALETTE, same order), so the cell
// a texture coordinate falls in names the material. x = roughness, y = metalness, z = self-light (times the
// swatch's colour, above white on an HDR target), w = reflectance of the coating at normal incidence (non-metals).
const vec4 LOOK_KIT[21] = vec4[21](
    vec4(0.30f, 0.00f, 0.0f, 0.085f),   // team: glossy paint under a clear coat
    vec4(0.34f, 0.00f, 0.0f, 0.075f),   // team_dk
    vec4(0.30f, 0.95f, 0.0f, 0.045f),   // white: bright sheet metal (as the guess above made it)
    vec4(0.33f, 1.00f, 0.0f, 0.045f),   // lgrey: brushed aluminium
    vec4(0.40f, 0.85f, 0.0f, 0.045f),   // mgrey: bare metal
    vec4(0.46f, 0.80f, 0.0f, 0.045f),   // dark: gun metal
    vec4(0.72f, 0.00f, 0.0f, 0.035f),   // black: matte
    vec4(0.38f, 0.00f, 0.0f, 0.060f),   // yellow: paint
    vec4(0.38f, 0.00f, 0.0f, 0.060f),   // orange
    vec4(0.38f, 0.00f, 0.0f, 0.060f),   // red
    vec4(0.50f, 0.00f, 2.2f, 0.040f),   // glow: lamps
    vec4(0.50f, 0.00f, 2.0f, 0.040f),   // glow_g: energy
    vec4(0.50f, 0.00f, 2.2f, 0.040f),   // glow_o
    vec4(0.30f, 1.00f, 0.0f, 0.045f),   // copper
    vec4(0.70f, 0.50f, 0.0f, 0.040f),   // vent
    vec4(0.42f, 0.85f, 0.0f, 0.045f),   // vent_l
    vec4(0.07f, 0.00f, 0.0f, 0.100f),   // glass: a dark mirror of the sky
    vec4(0.92f, 0.00f, 0.0f, 0.025f),   // rubber
    vec4(0.22f, 1.00f, 0.0f, 0.045f),   // steel: polished
    vec4(0.58f, 0.50f, 0.0f, 0.040f),   // floor: worn plate
    vec4(0.50f, 0.00f, 0.0f, 0.045f));  // (unused cells)

// Bump mapping from a height value without tangents (M. Mikkelsen, "Bump mapping unparametrized surfaces").
vec3 LBump(vec3 P, vec3 N, float h, float strength)
{
    vec3 dpdx = dFdx(P), dpdy = dFdy(P);
    vec3 r1 = cross(dpdy, N), r2 = cross(N, dpdx);
    float det = dot(dpdx, r1);
    vec3 grad = sign(det) * (dFdx(h) * r1 + dFdy(h) * r2);
    return normalize(abs(det) * N - strength * grad);
}

// The same with the height in three parts, two of them weighted (2026-12-21): h = a + w.x * b + w.y * c, where the
// weights come from the ground's tile (how much of it is grass). Along a tile's edge the pixels a derivative is
// taken with lie over the next tile and read its texel (another cell of the sheet), so the weight stepped there
// and the bump saw a cliff: dark dashes along the tiles' edges on grass, at sizes without MSAA. The weights are
// kept out of the derivative.
vec3 LBump3(vec3 P, vec3 N, vec3 h, vec2 w, float strength)
{
    vec3 dpdx = dFdx(P), dpdy = dFdy(P);
    vec3 r1 = cross(dpdy, N), r2 = cross(N, dpdx);
    float det = dot(dpdx, r1);
    vec3 hx = dFdx(h), hy = dFdy(h);
    vec3 grad = sign(det) * ((hx.x + w.x * hx.y + w.y * hx.z) * r1 + (hy.x + w.x * hy.y + w.y * hy.z) * r2);
    return normalize(abs(det) * N - strength * grad);
}

// Under the water line: the colour sinks into the water's own with depth; light ripples on the shallow bottom.
vec3 LUnderwater(vec3 c, vec3 P, float t, float k)
{
    float d = (uni_LookEnv.x - P.y) * k;
    if (uni_LookEnv.y < 0.5f || d <= 0.0f) return c;
    vec2 q = P.xz * 0.22f;
    float ca = TNoise(q + vec2(t * 0.35f, t * 0.21f)) + TNoise(q * 1.7f - vec2(t * 0.27f, t * 0.4f));
    ca = pow(1.0f - abs(ca - 1.0f), 6.0f);
    c += vec3(0.55f, 0.62f, 0.50f) * ca * exp(-d * 0.22f) * smoothstep(0.0f, 0.6f, d) * 0.5f;
    c = mix(vec3(0.03f, 0.23f, 0.31f), c, exp(-d * vec3(0.15f, 0.065f, 0.055f)));
    return c;
}
#endif

void main()
{
    vec4 color = data.Color;
    vec3 normal = normalize(data.Normal);
#if defined(LOOK_KIND) && LOOK_LEVEL < 2
    const bool look2 = false;
#else
    bool look2 = LOOKX > 1.5f && uni_TextureMixMode == 0;
#endif
#ifdef LOOK_KIND
    const int kind = LOOK_KIND;
#else
    int kind = int(LOOKY + 0.5f);
#endif
    bool own = false;                 // look 2 worked the textures in already
    vec4 texel0 = vec4(1.0f);
    vec3 albedo = vec3(1.0f);
    float ao = 1.0f, metal = 0.0f, rough = 0.6f, foam = 0.0f, snowK = 0.0f, emis = 0.0f, coat = 0.045f;
    float lava = 0.0f, lavaHalo = 0.0f, lavaHot = 0.0f;       // (the arena's glowing fissures, see uni_LookArena)
    float lookT = uni_Look.z;

#if LOOK_MAX >= 2
    if (look2 && uni_LightCount > 0 && ((kind == 1 && uni_LookQ.x > 0.5f) || (kind == 2 && uni_LookQ.w > 0.5f)))
    {
        own = true;
        if (uni_PrimaryTextureEnabled) texel0 = texture(uni_PrimaryTexture, data.TexCoord0);
        albedo = texel0.rgb;
        float mx = max(albedo.r, max(albedo.g, albedo.b)), mn = min(albedo.r, min(albedo.g, albedo.b));
        float lum = dot(albedo, vec3(0.299f, 0.587f, 0.114f));
        if (kind == 1)
        {
            vec3 P = data.WorldPos;
            float near = 1.0f - smoothstep(60.0f, 260.0f, data.Distance);
            float mid = 1.0f - smoothstep(300.0f, 900.0f, data.Distance);
            float macro = TFbm(P.xz * 0.0045f);
            float clump = TClump(P.xz * 0.045f);
            // (the arena: vol = 1 on the volcano, 0 on the green land from the ring's crest outwards)
            bool arena = uni_LookArena.x > 0.5f;
            float aR = length(P.xz), vol = 0.0f;
            if (arena) vol = 1.0f - smoothstep(uni_LookArena.z - 500.0f, uni_LookArena.z + 300.0f, aR + (macro - 0.5f) * 600.0f);
            // (2026-12-21: with the noise computed, it is only worked out where its weight is not zero: pure grass
            // needs nothing of the rock and the snow, bare rock nothing of the blades. The same pixels. Not with the
            // noise from a texture ("all"): a texture read inside a condition cannot tell its mip level along the
            // condition's border, and on a Mali-G610 the reads saved gained nothing measurable)
            bool all = uni_LookQ.x > 1.5f;
            // (2026-12-21, knob grassfade) the finest layers are finer than a pixel from a few metres out at a phone's
            // size: when the camera moved, the near grass crawled. They fade out by the pixel's size on the ground
            // (world units, the mean of its two axes): keepF for the 0.27-unit grain, keepB for the blades
            float keepF = 1.0f, keepB = 1.0f;
            if (uni_LookQ3.z > 0.5f)
            {
                vec2 px = vec2(length(dFdx(P.xz)), length(dFdy(P.xz)));
                float fp = sqrt(px.x * px.y);
                keepF = 1.0f - smoothstep(0.10f, 0.30f, fp);
                keepB = 1.0f - smoothstep(0.035f, 0.10f, fp);
            }
            // (2026-12-21, knob nmap) The mesh's normals are those of its vertices, 5 m apart, carried straight
            // across each triangle: on snow and smooth slopes the grid showed as ribs. Inside the map the normal
            // is read from the ground's map instead (the relief laid smooth); the bump mapping goes on top
            vec4 gmap = vec4(0.0f);
            float inMap = 0.0f;
            // (the rules that lay rock and snow by the slope keep the mesh's own)
            float slope = 1.0f - normal.y;
            if (uni_LookMapP.x > 0.0f)
            {
                vec2 muv = P.xz * uni_LookMapP.x;
                gmap = texture(uni_LookMap, muv + 0.5f);
                inMap = 1.0f - smoothstep(0.490f, 0.4985f, max(abs(muv.x), abs(muv.y)));
                if (uni_LookMapP.y > 0.5f)
                    normal = normalize(mix(normal, vec3(gmap.r, sqrt(max(1.0f - dot(gmap.rg, gmap.rg), 0.01f)), gmap.g), inMap * min(uni_LookMapP.y, 1.0f)));
            }
            float fine = 0.5f;
            if (all || near > 0.0f) fine = mix(0.5f, TNoise(P.xz * 0.9f) * 0.6f + mix(0.5f, TNoise(P.xz * 3.7f), keepF) * 0.4f, near);
            // Far ground (knob edges): where two grounds meet, the stock tile's border is one motif of teeth and
            // drips repeated along every ridge. From a distance the tile is blurred inside its cell of the 4 x 4
            // sheet (6 taps a fifth of a tile out), which leaves a slope from one ground to the other, and the
            // border is drawn again where that slope crosses a noise laid on the world: an irregular line
            float farE = smoothstep(110.0f, 320.0f, data.Distance) * uni_Look.w;
            // (with the snow and the grass both laid by rule, nothing reads the far blur: its 6 taps are skipped)
            if (uni_LookMapP.z > 0.5f && uni_LookQ2.w > 0.5f) farE = 0.0f;
            float edgeN = 0.0f;
            vec3 blurA = albedo;
            if (farE > 0.0f && uni_PrimaryTextureEnabled)
            {
                vec2 uv = data.TexCoord0, cell = floor(uv * 4.0f) * 0.25f;
                vec2 lo = cell + 0.006f, hi = cell + 0.244f;
                vec3 b = albedo;
                b += textureLod(uni_PrimaryTexture, clamp(uv + vec2( 0.050f,  0.000f), lo, hi), 2.0f).rgb;
                b += textureLod(uni_PrimaryTexture, clamp(uv + vec2(-0.050f,  0.000f), lo, hi), 2.0f).rgb;
                b += textureLod(uni_PrimaryTexture, clamp(uv + vec2( 0.025f,  0.043f), lo, hi), 2.0f).rgb;
                b += textureLod(uni_PrimaryTexture, clamp(uv + vec2(-0.025f,  0.043f), lo, hi), 2.0f).rgb;
                b += textureLod(uni_PrimaryTexture, clamp(uv + vec2( 0.025f, -0.043f), lo, hi), 2.0f).rgb;
                b += textureLod(uni_PrimaryTexture, clamp(uv + vec2(-0.025f, -0.043f), lo, hi), 2.0f).rgb;
                blurA = b * (1.0f / 7.0f);
                edgeN = (TFbm2(P.xz * 0.11f + vec2(P.y * 0.07f, 0.0f)) - 0.5f) * farE;
            }
            float lumB = dot(blurA, vec3(0.299f, 0.587f, 0.114f));
            float greenT = albedo.g - max(albedo.r, albedo.b), greenB = blurA.g - max(blurA.r, blurA.b);
            // (the blurred border, sharpened again around its middle and moved by the noise)
            float grassFar = smoothstep(0.085f, 0.125f, greenB + edgeN * 0.16f);
            float grassK = mix(smoothstep(0.04f, 0.20f, greenT), grassFar, farE);
            // grass: lush, dark and dry patches at three scales instead of one painted green
            vec3 g = mix(vec3(0.11f, 0.26f, 0.06f), vec3(0.29f, 0.49f, 0.11f), smoothstep(0.25f, 0.75f, clump));
            g = mix(g, vec3(0.50f, 0.48f, 0.18f), smoothstep(0.48f, 0.72f, macro) * 0.65f);
            // (with the grass laid by the ground's map the tile's own brightness would draw the tile's shape in it:
            // the grass tile's mean is taken)
            g *= (0.74f + 0.52f * fine) * mix(1.0f, (uni_LookMapP.z > 0.5f ? 0.507f : lum) / 0.33f, 0.35f);
            // close to the camera: tufts and blades (two fine, stretched layers turned against each other)
            float close = 1.0f - smoothstep(25.0f, 110.0f, data.Distance);
            float blade = 0.0f;
            if (close > 0.0f && (all || grassK > 0.0f))
            {
                vec2 q = P.xz + (clump - 0.5f) * 3.0f;
                blade = TNoise(vec2(q.x * 0.8f + q.y * 0.6f, q.y * 0.8f - q.x * 0.6f) * vec2(14.0f, 3.5f)) * 0.55f
                      + TNoise(vec2(q.x * 0.6f - q.y * 0.8f, q.y * 0.6f + q.x * 0.8f) * vec2(4.0f, 17.0f)) * 0.45f;
                blade = mix(0.5f, blade, keepB);
                float tuft = smoothstep(0.35f, 0.75f, TNoise(P.xz * 2.1f));
                g *= 1.0f + close * ((blade - 0.5f) * 0.55f + (tuft - 0.5f) * 0.22f);
                g = mix(g, g * vec3(1.18f, 1.10f, 0.62f), close * smoothstep(0.62f, 0.85f, blade) * 0.5f);
            }
            // rock where the ground is steep: strata along the height, cracks from the noise
            float rockK = smoothstep(0.30f, 0.44f, slope + (clump - 0.5f) * 0.18f);
            // (a mid-size noise for the edges of the rock and of the snow)
            float fray = 0.0f;
            if (all || mid > 0.0f) fray = (TNoise(P.xz * 0.21f + vec2(P.y * 0.1f, 0.0f)) - 0.5f) * mid;
            // (2026-12-21, knob rockedge) the slope changes slowly up a mountain's foot, so the rock came in over
            // a wide band: a grey haze over the grass below every steep face. The same line, drawn sharp and ragged
            if (uni_LookMapP.z > 0.5f)
            {
                // Grass by the map's placement (2026-12-21, knob grassmap): the tiles end the grass in one motif
                // of teeth up every slope. How much of each tile is grass comes blurred from the ground's map;
                // the line is drawn where that crosses a half, moved by noise at three scales. Rock where the
                // tile drew grass outside it.
                float cg = gmap.b * inMap;
                float cgn = cg + ((macro - 0.5f) * 1.2f + (clump - 0.5f) * 1.5f + fray * 1.3f + (fine - 0.5f) * 0.6f) * cg * (1.0f - cg) * 2.6f;
                float cgw = max(0.03f, fwidth(cgn) * 0.7f);
                if (uni_LookMapP.w > 0.5f)
                {
                    // (2026-12-22, knob grassedge) The noise was strong enough, far from the line, to cross the half
                    // on its own: specks of grass on the rock beside it and small rock holes in the grass near the
                    // camera; from a distance the specks, smaller than a pixel, were a pale green wash over the rock.
                    // The noise now fades faster away from the line (its weight squared), the metre-size layer is
                    // weaker, and the line is never drawn wider than a fifth of the coverage.
                    float cw = cg * (1.0f - cg) * 4.0f;
                    cgn = cg + ((macro - 0.5f) * 1.2f + (clump - 0.5f) * 1.5f + fray * 1.3f + (fine - 0.5f) * 0.25f) * cw * cw * 0.65f;
                    cgw = clamp(fwidth(cgn) * 0.7f, 0.03f, 0.20f);
                }
                float grassP = smoothstep(0.5f - cgw, 0.5f + cgw, cgn);
                // (the sheet's mean rock where the tile is green, half-green fringes included)
                // (and wherever the map has grass near: the tiles' borders there carry green and dark fringes)
                // (knob grassedge: inside the grass too. A steep face there is drawn as rock by the rock rule, and that
                // rock took a third of its tone from the tile, which is green there: a pale green wash on the rock
                // beside the grass. The grass's own colour does not come from the tile.)
                albedo = mix(albedo, vec3(0.485f, 0.389f, 0.300f), max(smoothstep(-0.05f, 0.03f, greenT), smoothstep(0.0f, 0.06f, cg)) * (uni_LookMapP.w > 0.5f ? 1.0f : 1.0f - grassP));
                lum = dot(albedo, vec3(0.299f, 0.587f, 0.114f));
                grassK = grassP;
            }
            if (uni_LookQ3.y > 0.5f) rockK = smoothstep(0.40f, 0.60f, rockK + ((macro - 0.5f) * 1.6f + fray * 1.6f + (fine - 0.5f) * 0.7f) * rockK * (1.0f - rockK));
            bool rocky = all || rockK > 0.0f || grassK < 0.9995f;
            float strata = 0.5f;
            if (rocky) strata = TFbm(vec2(dot(P.xz, vec2(0.6f, 0.8f)) * 0.012f, P.y * 0.05f) + clump * 0.6f);
            vec3 rock = mix(vec3(0.36f, 0.31f, 0.27f), vec3(0.66f, 0.60f, 0.52f), strata) * (0.80f + 0.40f * fine);
            // (with the grass laid by the ground's map, a steep face is the same rock inside the grass and outside
            // it, see below: the border between the two would show as a patch on the face)
            vec3 gFlat = g;
            g = mix(g, rock, rockK);
            // the stock rock is a blurred grey from near: it takes the strata and their colour, keeping its own
            // brightness; the snow stays smooth, with wind drift and a cold tint
            snowK = smoothstep(0.60f, 0.80f, lum) * (1.0f - smoothstep(0.10f, 0.26f, mx - mn));
            if (arena) snowK = 0.0f;     // (no snow on the arena: the tiles' pale rock is not snow)
            if (farE > 0.0f)
            {
                float snowFar = smoothstep(0.62f, 0.68f, lumB + edgeN * 0.38f) * (1.0f - grassFar);
                // the texel may be the other ground's now: snow is drawn white, rock takes a rock's brightness
                albedo = mix(albedo, mix(min(albedo, vec3(0.42f, 0.40f, 0.38f)), max(albedo, vec3(0.86f, 0.88f, 0.90f)), snowFar), farE * (1.0f - grassFar));
                lum = dot(albedo, vec3(0.299f, 0.587f, 0.114f));
                snowK = mix(snowK, snowFar, farE);
            }
            float drift = 0.5f;
            if (uni_LookQ2.w > 0.5f)
            {
                // Snow from the air (2026-12-21, knob snow): the tiles' snow is a flat sheet cut with round holes
                // and one motif of teeth, cell after cell. The map lays it by a rule (above 37.5 m where the ground
                // is not steep, one point in five left out at random: the holes); here the same rule is drawn per
                // pixel instead: by height and slope, the line moved by noise at three scales, thinning into the
                // rock on steep faces, its edge frayed along the wind (the level's blows along x).
                drift = TFbm2(vec2(P.x * 0.011f + P.y * 0.02f, P.z * 0.052f));
                float hs = P.y + (macro - 0.5f) * 70.0f + (clump - 0.5f) * 26.0f;
                float cov = smoothstep(138.0f, 186.0f, hs) * (1.0f - smoothstep(0.20f, 0.44f, slope + (clump - 0.5f) * 0.14f + (macro - 0.5f) * 0.10f));
                float snowP = 0.0f;
                if (cov > 0.0f && !arena) snowP = smoothstep(0.43f, 0.57f, cov + ((drift - 0.5f) * 2.4f + fray * 1.3f + (fine - 0.5f) * 0.7f) * cov * (1.0f - cov));
                // (rock under what the tile drew as snow; one white where the snow is laid)
                albedo = mix(mix(albedo, min(albedo, vec3(0.42f, 0.40f, 0.38f)), snowK), vec3(0.91f, 0.93f, 0.95f), snowP);
                lum = dot(albedo, vec3(0.299f, 0.587f, 0.114f));
                snowK = snowP;
                grassK *= 1.0f - snowP;
            }
            if (uni_LookQ2.y > 0.0f)
            {
                // The rim (2026-12-21; y = half the map's side): along the crest the tiles' snow ends in one motif
                // of teeth, cell after cell, and the flank outside the map (CTerrain::AcCreateSkirt) has one rock
                // tile. There the snow is laid by height, slope and noise instead: a capped ridge all round.
                float edge = max(abs(P.x), abs(P.z)) - uni_LookQ2.y;
                float band = smoothstep(-150.0f, -60.0f, edge) * smoothstep(200.0f, 245.0f, P.y + step(0.0f, edge) * 300.0f);
                // (with the snow laid over the whole map this rule is only the crest's and the outer flank's)
                if (uni_LookQ2.w > 0.5f) band *= smoothstep(-34.0f, -6.0f, edge);
                if (band > 0.0f)
                {
                    float snowRim = smoothstep(250.0f, 284.0f, P.y + (macro - 0.5f) * 80.0f + (clump - 0.5f) * 22.0f) * (1.0f - smoothstep(0.30f, 0.46f, slope + (clump - 0.5f) * 0.10f));
                    if (arena) snowRim = 0.0f;
                    // (one white for the snow: the tiles' own snow and the rock under the laid snow differ, and the teeth showed through)
                    albedo = mix(albedo, mix(min(albedo, vec3(0.42f, 0.40f, 0.38f)), vec3(0.91f, 0.93f, 0.95f), snowRim), band);
                    lum = dot(albedo, vec3(0.299f, 0.587f, 0.114f));
                    snowK = mix(snowK, snowRim, band);
                    grassK *= 1.0f - band;
                }
            }
            float crack = 0.0f;
            if (rocky) crack = smoothstep(0.36f, 0.52f, TFbm2(vec2(dot(P.xz, vec2(0.8f, -0.6f)) * 0.035f, P.y * 0.22f) + clump * 0.8f));
            // (one 128-pixel stock tile covers a whole terrain square: its highlights and creases would show as
            // orange lines and dark bands across the cliffs, so only part of its brightness and hue is kept)
            float lumS = mix(0.36f, lum, 0.40f);
            vec3 stock = mix(vec3(lumS) * vec3(1.06f, 1.0f, 0.92f), albedo * (lumS / max(lum, 0.05f)), 0.30f);
            vec3 stone = rock * (0.85f + 1.0f * lumS) * mix(0.72f, 1.0f, crack);
            stone = mix(stone, stone * vec3(0.62f, 0.78f, 0.45f), smoothstep(0.55f, 0.75f, macro) * (1.0f - smoothstep(0.15f, 0.40f, slope)) * 0.6f);
            if (uni_LookQ2.w < 0.5f && (all || (snowK > 0.0f && grassK < 0.9995f))) drift = TFbm2(P.xz * 0.02f + vec2(P.y * 0.03f, 0.0f));
            vec3 snow = albedo * vec3(0.95f, 0.98f, 1.03f) * (0.93f + 0.10f * drift);
            // (knob snowform, 2026-12-21: from the air a snowfield was one flat white. The wind's ridges are drawn
            // in its tone too, and its hollows (the large noise) lean blue)
            if (uni_LookQ3.w > 0.0f) snow = albedo * mix(vec3(0.86f, 0.92f, 1.03f), vec3(1.0f, 1.0f, 0.99f), clamp(0.5f + ((drift - 0.5f) * 1.7f + (macro - 0.5f) * 0.9f) * uni_LookQ3.w, 0.0f, 1.0f));
            vec3 other = mix(mix(stock * (0.90f + 0.20f * fine), stone, 0.72f), snow, snowK);
            if (arena)
            {
                // the green land's rock: the look's own stone, nothing of the tile (its green would tint it)
                other = stone;
                if (vol > 0.0f)
                {
                    // basalt: near black, its strata and cracks on the steep faces; ash and cinder lying where the
                    // ground is flat; rust-red scoria in patches on the flank
                    // (round 6: the ash was a pale sand, and the cone's flat top one tan disc. Now dark, greyer and
                    // darker towards the summit, with pale gullies and dark ribs down the fall line)
                    vec2 rd = P.xz / max(aR, 1.0f);
                    float coneK = uni_LookArena2.y;
                    float cone = 1.0f - smoothstep(1500.0f, 1900.0f, aR);
                    float up = 1.0f - smoothstep(250.0f, 1750.0f, aR);
                    vec3 basalt = mix(vec3(0.120f, 0.112f, 0.112f), vec3(0.310f, 0.285f, 0.262f), strata) * (0.60f + 0.80f * fine) * mix(0.70f, 1.0f, crack);
                    vec3 ash = mix(vec3(0.215f, 0.196f, 0.180f), vec3(0.385f, 0.352f, 0.312f), smoothstep(0.30f, 0.70f, macro)) * (0.72f + 0.56f * fine);
                    float ashK = smoothstep(0.36f, 0.60f, clump + (macro - 0.5f) * 0.9f - slope * 2.2f);
                    vec3 volc = mix(basalt, ash, ashK * 0.85f);
                    float flank = smoothstep(450.0f, 800.0f, aR) * cone;
                    volc = mix(volc, vec3(0.300f, 0.125f, 0.075f) * (0.66f + 0.68f * fine), flank * smoothstep(0.58f, 0.72f, TFbm2(P.xz * 0.0105f + 7.3f)) * 0.50f);
                    // (a noise stretched along the radius, read on a circle so that it has no seam)
                    float streak = TFbm(rd * (9.0f + aR * 0.0010f) + 5.0f);
                    volc *= mix(1.0f, 0.60f + 0.80f * smoothstep(0.34f, 0.66f, streak + (clump - 0.5f) * 0.12f), (0.30f + 0.70f * flank) * cone * coneK);
                    volc = mix(volc, vec3(dot(volc, vec3(0.333f))) * vec3(0.84f, 0.83f, 0.86f), up * 0.50f * coneK);
                    // the vent (round 6: the fissures lay all over the cone's top, all of one width and brightness: a
                    // lava field. Now the heat is at the vent: six channels leave it and run down the fall line, wide
                    // and yellow-hot at the top, narrowing, crusting over and going dark on the way, two of them
                    // long; between them cold crust with a few thin, dim cracks)
                    float glow = uni_LookArena.y;
                    if (glow > 0.0f && cone > 0.0f)
                    {
                        float n1 = TFbm(P.xz * 0.0135f + vec2(3.7f, 1.9f)), n2 = TFbm2(P.xz * 0.047f + vec2(1.3f, 8.1f));
                        float ang = atan(rd.y, rd.x), rr = max(aR, 70.0f);
                        float T = 0.0f, bank = 0.0f, thread = 0.0f;
                        if (uni_LookArena2.x > 0.0f)
                        {
                            for (int k = 0; k < 6; k++)
                            {
                                float fk = float(k), f = fract(fk * 0.618f + 0.15f);
                                float len = (700.0f + 1750.0f * f * f) * uni_LookArena2.x;
                                if (aR > len * 1.1f) continue;
                                float a = fk * 1.047f + 0.55f * sin(fk * 2.4f + 0.7f) + 0.16f * sin(aR * 0.0046f + fk * 2.1f) + 0.07f * sin(aR * 0.013f + fk * 4.0f)
                                        + (n1 - 0.5f) * 0.22f * smoothstep(100.0f, 500.0f, aR);
                                float da = ang - a;
                                // (round 7, knob meander) Close to the vent the channels were straight spokes of an even
                                // width: a bend given as an angle moves a channel sideways by angle x radius, which is
                                // nothing there. Now each one is also moved sideways by a length (two waves along the
                                // radius, its own phase), from 6 m out, less past 125 m; and its width swells and
                                // pinches along the first 200 m.
                                float mnd = uni_LookArena2.w;
                                float side = (26.0f * sin(aR * 0.0110f + fk * 1.7f) + 13.0f * sin(aR * 0.0270f + fk * 3.1f))
                                           * smoothstep(25.0f, 160.0f, aR) * (1.0f - 0.6f * smoothstep(500.0f, 1100.0f, aR)) * mnd;
                                float d = abs((da - 6.2832f * floor(da / 6.2832f + 0.5f)) * rr - side);
                                float along = aR / len;
                                float w = (19.0f + 18.0f * fract(fk * 0.37f + 0.3f)) * mix(1.0f, 0.30f, along) * (0.70f + 0.60f * n2) * (0.35f + 0.65f * smoothstep(0.0f, 240.0f, aR));
                                w *= mix(1.0f, 0.62f + 0.38f * (1.0f + sin(aR * 0.0190f + fk * 5.3f + 2.0f * sin(aR * 0.0070f + fk))), min(mnd, 1.0f) * (1.0f - smoothstep(300.0f, 900.0f, aR)));
                                float end = 1.0f - smoothstep(0.80f, 1.0f, along + (n2 - 0.5f) * 0.14f);
                                float t = (1.0f - smoothstep(w * 0.25f, w, d)) * end * mix(1.0f, 0.34f, along);
                                T = max(T, t);
                                thread = max(thread, (1.0f - smoothstep(0.0f, w * 0.30f, d)) * smoothstep(0.30f, 0.55f, t));
                                bank = max(bank, (1.0f - smoothstep(w, w * 2.4f + 14.0f, d)) * end);
                            }
                        }
                        // (the crust: plates carried down the channel, fewer where it is hot)
                        float plates = TFbm2((P.xz - rd * (lookT * 2.5f)) * 0.052f + 2.7f);
                        float open = max(1.0f - smoothstep(T - 0.26f, T + 0.04f, plates), thread);
                        float breathe = 0.80f + 0.20f * sin(lookT * 0.9f + n2 * 31.0f + uni_LookArena.w * 6.283f);
                        lava = T > 0.0f ? smoothstep(0.0f, 0.10f, T) * (0.10f + 0.90f * open) * (0.40f + 0.60f * T) * breathe : 0.0f;
                        lavaHot = T * open;
                        // (cracks: wide ones beside a channel, thin dim ones over the rest of the cone's top)
                        float ridge = 1.0f - abs(2.0f * n1 - 1.0f) - abs(n2 - 0.5f) * 0.55f;
                        float top = 1.0f - smoothstep(150.0f, 1250.0f, aR);
                        float cracks = max(smoothstep(0.925f, 0.965f, ridge) * bank * 0.55f, smoothstep(0.962f, 0.985f, ridge) * top * top * 0.32f);
                        lava = max(lava, cracks * breathe) * glow;
                        lavaHalo = max(bank * (0.25f + 0.75f * smoothstep(0.0f, 0.5f, T)) * mix(0.60f, 0.15f, smoothstep(0.0f, 1500.0f, aR)), smoothstep(0.80f, 0.96f, ridge) * top * 0.16f) * glow;
                        // (charred banks, black glass under the glow)
                        volc *= 1.0f - 0.50f * bank - 0.25f * smoothstep(0.80f, 0.94f, ridge) * top;
                        volc = mix(volc, vec3(0.045f, 0.040f, 0.040f), smoothstep(0.0f, 0.15f, T));
                    }
                    // (a crater that the relief does not have: the ground a little darker towards the vent)
                    volc *= 1.0f - 0.22f * (1.0f - smoothstep(30.0f, 260.0f, aR)) * uni_LookArena2.z;
                    other = mix(other, volc, vol);
                }
            }
            // (the arena: what grows on the volcano itself is moss and scrub, olive and dull, not the land's grass)
            if (arena) gFlat = mix(gFlat, gFlat * vec3(0.50f, 0.47f, 0.40f) + vec3(0.012f, 0.010f, 0.0f), vol);
            if (uni_LookMapP.z > 0.5f) albedo = mix(other, gFlat, grassK * (1.0f - rockK));
            else albedo = mix(other, g, grassK);
            // (the bump's height: h = hp.x + hw.x * hp.y + hw.y * hp.z, see LBump3)
            vec3 hp = vec3(clump * 2.4f * mid + fine * 0.30f * near, (clump * 2.0f + crack * 0.45f) * mid, blade * 0.22f * close);
            vec2 hw = vec2(max(rockK, 1.0f - grassK) * (1.0f - 0.85f * snowK), grassK);
            if (uni_LookQ2.w > 0.5f) hp.x += drift * (3.0f + 5.0f * uni_LookQ3.w) * snowK * mid;      // (the wind's ridges in the snow)
            // the shore: sand above and below the water line, wet near it, foam on it
            if (uni_LookEnv.y > 0.5f)
            {
                float e = P.y - uni_LookEnv.x + (clump - 0.5f) * 2.0f;
                float sandK = 1.0f - smoothstep(1.2f, 4.5f, e);
                vec3 sand = vec3(0.66f, 0.58f, 0.40f) * (0.82f + 0.36f * fine);
                if (arena) sand = mix(sand, vec3(0.105f, 0.098f, 0.094f) * (0.80f + 0.50f * fine), vol);     // (black sand round the lagoon)
                albedo = mix(albedo, sand, sandK * (1.0f - 0.7f * rockK));
                float e2 = P.y - uni_LookEnv.x;
                albedo *= mix(0.62f, 1.0f, smoothstep(0.0f, 1.6f, e2));
                float wave = 0.25f * sin(lookT * 1.1f + clump * 40.0f);
                if (uni_LookQ4.y > 0.5f)
                {
                    // (knob shore, look 6: the foam was a band half a metre of height wide, so on a flat beach
                    // metres of white blobs next to the camera. Now by the distance along the ground from the
                    // wave's edge: a bright line where the wave ends, lace thinning out behind it in the water,
                    // a little left on the wet sand above it. Only near the water line: no noise read elsewhere)
                    float fz = e2 - 0.10f - wave;
                    if (abs(fz) < 1.2f)
                    {
                        float run = fz / clamp(sqrt(max(1.0f - normal.y * normal.y, 0.0f)) / max(normal.y, 0.2f), 0.10f, 1.0f);
                        // (two fields turned against each other for the lace: one alone, cut at a level, shows
                        // its square cells from near)
                        vec2 pr = vec2(P.x * 0.8f + P.z * 0.6f, P.z * 0.8f - P.x * 0.6f);
                        float n1 = TNoise(P.xz * 0.8f + vec2(lookT * 0.2f, 0.0f));
                        float n2 = 0.5f * (TNoise(pr * 2.3f - vec2(0.0f, lookT * 0.13f)) + TNoise(P.xz * 1.37f + vec2(lookT * 0.07f, 0.31f)));
                        run += (n1 - 0.5f) * 0.9f;
                        float line = smoothstep(0.42f, 0.10f, abs(run)) * smoothstep(0.22f, 0.42f, n2 + 0.2f * n1);
                        float lace = smoothstep(-3.2f, -0.2f, run) * step(run, 0.0f) * smoothstep(0.47f, 0.63f, n2) * 0.65f;
                        float left = smoothstep(1.6f, 0.2f, run) * step(0.0f, run) * smoothstep(0.56f, 0.70f, n2) * 0.40f;
                        foam = max(line, max(lace, left)) * smoothstep(1.2f, 0.9f, abs(fz));
                    }
                }
                else
                foam = smoothstep(0.55f, 0.0f, abs(e2 - 0.10f - wave)) * smoothstep(0.25f, 0.6f, TNoise(P.xz * 0.8f + vec2(lookT * 0.2f, 0.0f)) * 0.6f + clump * 0.5f);
                hp *= 1.0f - 0.7f * sandK;
            }
            // scorch marks: burnt ground with a ragged edge where a unit blew up
            for (int i = 0; i < 4; i++)
            {
                if (uni_LookScorch[i].w <= 0.0f) continue;
                vec3 d = P - uni_LookScorch[i].xyz;
                // (w = the mark's radius, whole units, + its strength; rays of soot thrown outwards past the burnt disc)
                float rad = floor(uni_LookScorch[i].w), str = fract(uni_LookScorch[i].w) / 0.98f;
                float rr = length(d.xz) / rad + abs(d.y) / 20.0f;
                if (rr > 1.45f) continue;      // (only near the mark: the rays cost an atan and a noise per mark)
                float rays = TNoise(vec2(atan(d.z, d.x) * 5.0f, float(i) * 7.3f)) * smoothstep(0.2f, 0.7f, rr);
                float k;
                if (uni_LookQ4.z > 0.5f)
                {
                    // (knob scorch, look 6: the mark was one black with spikes, an ink splat. Now burnt ground:
                    // singed, dried grass in a wide ragged ring, charcoal only towards the middle, ash in its
                    // core, shorter rays)
                    float edge = rr + (fine - 0.5f) * 0.35f + (clump - 0.5f) * 0.45f;
                    float singe = str * (1.0f - smoothstep(0.55f, 1.25f, edge - rays * 0.22f));
                    albedo = mix(albedo, dot(albedo, vec3(0.3f, 0.5f, 0.2f)) * vec3(1.25f, 0.95f, 0.55f), singe * 0.75f);
                    k = str * (1.0f - smoothstep(0.18f, 0.85f, edge - rays * 0.20f + 0.10f));
                    vec3 char = mix(vec3(0.070f, 0.058f, 0.048f), vec3(0.20f, 0.19f, 0.18f), smoothstep(0.55f, 0.85f, fine) * (1.0f - smoothstep(0.0f, 0.5f, rr)));
                    albedo = mix(albedo, char * (0.7f + 0.6f * fine), k * 0.88f);
                }
                else
                {
                k = str * (1.0f - smoothstep(0.30f, 1.0f, rr + (fine - 0.5f) * 0.35f + (clump - 0.5f) * 0.45f - rays * 0.38f + 0.12f));
                albedo = mix(albedo, vec3(0.040f, 0.036f, 0.033f) * (0.7f + 0.6f * fine), k * 0.90f);
                }
                hp *= 1.0f - 0.6f * k;
            }
            if (uni_LookQ.y > 0.5f)
            {
                if (uni_LookQ3.x > 0.5f) normal = LBump3(P, normal, hp, hw, 0.55f);
                else normal = LBump(P, normal, hp.x + hw.x * hp.y + hw.y * hp.z, 0.55f);
            }
            if (arena && vol > 0.0f)
            {
                // (round 6: the relief's cone has a flat top 350 m across, which the light showed as a table. Lit as
                // if it rose to the vent: the normal leans outwards over the top, more towards its edge, and
                // inwards next to the vent, a bowl. Light only: the ground and its shadows stay where they are)
                float lean = 0.34f * smoothstep(200.0f, 700.0f, aR) * (1.0f - smoothstep(700.0f, 1150.0f, aR)) * uni_LookArena2.y
                           - 0.50f * smoothstep(20.0f, 110.0f, aR) * (1.0f - smoothstep(110.0f, 250.0f, aR)) * uni_LookArena2.z;
                normal = normalize(normal + vec3(P.x, 0.0f, P.z) * (lean * vol / max(aR, 1.0f)));
            }
        }
        else
        {
            // objects: a material guessed from the texel: grey and bright = bare metal, dark = rubber, coloured = paint
            float sat = mx - mn;
            metal = (1.0f - smoothstep(0.08f, 0.28f, sat)) * smoothstep(0.30f, 0.60f, lum);
            rough = mix(mix(0.38f, 0.30f, metal), 0.85f, 1.0f - smoothstep(0.05f, 0.22f, lum));
            // (the full game) under a level's own sky: a stock texture's grey is painted, worn sheet, not a mirror
            if (uni_LookLvl.x > 0.5f) { metal *= 0.32f * uni_LookLvl.z; rough = max(rough, 0.42f); }
            if (uni_Look.w > 1.5f)
            {
                // what is no machine (people, aliens, plants, wood; CEngine::Draw3DScene sets w = 2): matte
                metal = 0.0f; rough = 0.78f; coat = 0.03f;
            }
            else if (uni_Look.w > 0.5f)
            {
                // ... or, on the kit's palette (CEngine::Draw3DScene sets w), read from the material table
                ivec2 cell = ivec2(clamp(data.TexCoord0 * 8.0f, vec2(0.0f), vec2(7.5f)));
                vec4 m = LOOK_KIT[min(cell.x + cell.y * 8, 20)];
                rough = m.x; metal = m.y; emis = m.z; coat = m.w;
            }
            if (uni_SecondaryTextureEnabled) ao = dot(texture(uni_SecondaryTexture, data.TexCoord1).rgb, vec3(0.3333f));
        }
    }
#endif

#ifdef LOOK_LITE
    // lit per vertex (vs_normal.glsl)
    if (uni_LightCount > 0) color = vec4(min(vec3(1.0f), data.LightColor.rgb), 1.0f);
#else
    if (uni_LightCount > 0)
    {
        vec4 ambient = vec4(0.0f);
        vec4 diffuse = vec4(0.0f);
        vec4 specular = vec4(0.0f);

#if LOOK_MAX >= 1
        bool look = LOOKX > 0.5f;
        vec3 lookNeg = vec3(0.0f);       // the scene's negative ("shading") lights, kept apart
        vec3 lookSpec = vec3(0.0f);
        vec3 viewDir = normalize(data.ViewDir);

        for (int i = 0; i < uni_LightCount && look; i++)
        {
            vec3 L = uni_Light[i].Position.xyz;
            vec3 d = uni_Light[i].Diffuse.rgb;
            ambient += uni_Light[i].Ambient;
            float nl = dot(normal, L);
            if (d.r + d.g + d.b < 0.0f)
            {
                lookNeg += clamp(nl, 0.0f, 1.0f) * d;
                continue;
            }
            // objects: a little wrap, so the side away from the light keeps its form
            float wrap = (LOOKY > 1.5f) ? 0.18f : 0.0f;
            diffuse.rgb += clamp((nl + wrap) / (1.0f + wrap), 0.0f, 1.0f) * d;
            if (LOOKY > 1.5f)
            {
                vec3 H = normalize(L + viewDir);
                lookSpec += pow(max(dot(normal, H), 0.0f), 48.0f) * step(0.0f, nl) * d;
            }
        }
#else
        const bool look = false;
#endif

        for (int i = 0; i < uni_LightCount && !look; i++)
        {
            vec3 lightDirection = uni_Light[i].Position.xyz;

            vec3 reflectDirection = -reflect(lightDirection, normal);

            ambient += uni_Light[i].Ambient;
            diffuse += clamp(dot(normal, lightDirection), 0.0f, 1.0f)
                    * uni_Light[i].Diffuse;
            // Autocolobot: pow() of a negative base is undefined; on ANGLE/NVIDIA it gave NaN, which
            // blackened every surface facing away from a light (even with a zero specular colour).
            // Clamp the base at 0 first. Original: pow(dot(normal, lightDirection + reflectDirection), 10.0f).
            specular += clamp(pow(max(dot(normal, lightDirection + reflectDirection), 0.0f), 10.0f), 0.0f, 1.0f)
                    * uni_Light[i].Specular;
        }

        float shadow = 1.0f;

        if (uni_ShadowTextureEnabled)
        {
            float value = texture(uni_ShadowTexture, data.ShadowCoord.xyz);
#ifdef CONFIG_QUALITY_SHADOWS
            if (uni_LookQ.z > 0.5f || LOOKX < 0.5f)
            {
            value += textureOffset(uni_ShadowTexture, data.ShadowCoord.xyz, ivec2( 1, 0))
                   + textureOffset(uni_ShadowTexture, data.ShadowCoord.xyz, ivec2(-1, 0))
                   + textureOffset(uni_ShadowTexture, data.ShadowCoord.xyz, ivec2( 0, 1))
                   + textureOffset(uni_ShadowTexture, data.ShadowCoord.xyz, ivec2( 0,-1));
            value = value * (1.0f / 5.0f);
            }
#endif
#if LOOK_MAX >= 1
            if (LOOKX > 0.5f && uni_LookQ.z > 0.5f)
            {
                // Autocolobot look: a wider, softer penumbra (4 more taps at 2 texels on the diagonals)
                float wide = textureOffset(uni_ShadowTexture, data.ShadowCoord.xyz, ivec2( 2, 2))
                           + textureOffset(uni_ShadowTexture, data.ShadowCoord.xyz, ivec2(-2, 2))
                           + textureOffset(uni_ShadowTexture, data.ShadowCoord.xyz, ivec2( 2,-2))
                           + textureOffset(uni_ShadowTexture, data.ShadowCoord.xyz, ivec2(-2,-2));
                value = (value * 5.0f + wide) * (1.0f / 9.0f);
            }
#endif
#ifdef GL_ES
            // Autocolobot web: WebGL 2 has no CLAMP_TO_BORDER, so the shadow map is clamped to its
            // edge; outside the map count as lit, as the native white border does.
            if (any(lessThan(data.ShadowCoord.xy, vec2(0.0f))) || any(greaterThan(data.ShadowCoord.xy, vec2(1.0f))))
                value = 1.0f;
#endif
            shadow = mix(uni_ShadowColor, 1.0f, value);
        }

        // Autocolobot: + global ambient, as gl14's fixed-function lighting. Original: ambient only.
        vec4 result = uni_AmbientColor * (ambient + uni_GlobalAmbient)
                + uni_DiffuseColor * diffuse * shadow
                + uni_SpecularColor * specular * shadow;
#if LOOK_MAX >= 1
        if (look)
        {
            // Hemisphere ambient (sky above, ground bounce below); a warm key light against cool shadows; the
            // scene's negative lights only darken part of the way (stock: slopes facing them went black).
            float up = normal.y * 0.5f + 0.5f;
            vec3 tSky = LOOK_SKY_TINT, tGnd = LOOK_GROUND_TINT, tShadow = LOOK_SHADOW_TINT;
            if (uni_LookLvl.x > 0.5f) { tSky = uni_LookTintSky.rgb; tGnd = uni_LookTintGnd.rgb; tShadow = uni_LookTintShadow.rgb; }
            vec3 hemi = mix(tGnd, tSky, up);
            vec3 amb = uni_AmbientColor.rgb * (ambient.rgb + uni_GlobalAmbient.rgb) * hemi;
            vec3 lit = max(diffuse.rgb + 0.45f * lookNeg, vec3(0.0f)) * LOOK_SUN_TINT;
            float sh = uni_ShadowTextureEnabled ? clamp((shadow - uni_ShadowColor) / max(1.0f - uni_ShadowColor, 0.001f), 0.0f, 1.0f) : 1.0f;
            vec3 shade = mix(tShadow * uni_ShadowColor, vec3(1.0f), sh);
            vec3 sum = amb + uni_DiffuseColor.rgb * lit * shade;
            if (LOOKY > 1.5f)
            {
                // objects: a tight highlight and a sky-coloured rim at grazing angles (painted metal)
                float fres = pow(1.0f - max(dot(normal, viewDir), 0.0f), 3.0f);
                sum += lookSpec * 0.55f * sh * LOOK_SUN_TINT;
                sum += fres * (0.10f + 0.22f * up) * tSky;
            }
            else if (LOOKY > 0.5f)
            {
                // terrain: keep slopes away from the light readable (sky light), never black
                sum = max(sum, uni_DiffuseColor.rgb * 0.20f * hemi);
            }
            result = vec4(sum, 1.0f);
#if LOOK_MAX >= 2
            if (own)
            {
                vec3 irr = amb * ao + uni_DiffuseColor.rgb * lit * shade;
                vec3 c;
                if (kind == 1)
                {
                    // slopes turned away from the sun are lit by the sky, not left near black
                    irr = max(irr + amb * 0.35f, uni_DiffuseColor.rgb * 0.46f * hemi);
                    // (2026-12-21) in the shade a slope had only the sky's light from above: one flat grey over a
                    // whole flank, its strata and bumps gone. The lit ground across the valley throws light back:
                    // a weak fill from opposite the sun, only where the sun does not reach (not on snow: its bumps glittered)
                    if (uni_LookQ2.z > 0.5f)
                    {
                        vec3 back = normalize(vec3(-uni_LookSun.x, 0.30f, -uni_LookSun.z));
                        float fillK = (1.0f - sh * clamp(dot(normal, uni_LookSun.xyz) * 4.0f, 0.0f, 1.0f)) * uni_LookQ2.z;
                        irr += uni_DiffuseColor.rgb * vec3(0.94f, 0.97f, 1.0f) * (0.26f * fillK * (1.0f - snowK) * max(dot(normal, back), 0.0f));
                    }
                    // snow in the shade: lit by the whole sky and by the snow around it, so a pale grey-blue,
                    // not the saturated blue of the ambient light (it read as holes to the sky)
                    float il = dot(irr, vec3(0.299f, 0.587f, 0.114f));
                    irr = mix(irr, max(irr, vec3(il) * vec3(0.97f, 1.0f, 1.07f) * 1.12f), snowK * 0.85f);
                    c = (irr + LEffectLights(data.WorldPos, normal)) * albedo;
                    // (the arena's fissures: light of their own, brighter than white on an HDR target, so they bloom)
                    if (lava + lavaHalo > 0.0f)
                        c += (mix(mix(vec3(0.80f, 0.11f, 0.02f), vec3(1.0f, 0.34f, 0.06f), smoothstep(0.0f, 0.45f, lavaHot)), vec3(1.0f, 0.58f, 0.17f), smoothstep(0.45f, 1.0f, lavaHot)) * lava * (LOOK_WHITE > 1.5f ? 1.1f + 1.5f * lavaHot * lavaHot : 1.0f) + vec3(0.42f, 0.070f, 0.015f) * lavaHalo) * (1.0f - foam);
                    c = mix(c, vec3(0.95f, 0.97f, 1.0f) * (0.55f + 0.45f * sh), foam * 0.85f);
                }
                else
                {
                    // GGX highlight of the sun + the sky reflected (Fresnel), on top of the diffuse light
                    vec3 L = uni_LookSun.xyz;
                    vec3 H = normalize(L + viewDir);
                    float nv = max(dot(normal, viewDir), 0.0f), nl = max(dot(normal, L), 0.0f);
                    float nh = max(dot(normal, H), 0.0f), lh = max(dot(L, H), 0.0f);
                    float a2 = rough * rough * rough * rough;
                    float dd = nh * nh * (a2 - 1.0f) + 1.0f;
                    float ggx = a2 / (3.14159f * dd * dd) / (4.0f * lh * lh * (rough + 0.5f) + 0.001f);
                    // (a metal mirrors more than its painted swatch is bright: grey steel is not a dark mirror)
                    bool kit = uni_Look.w > 0.5f && uni_Look.w < 1.5f;
                    vec3 f0 = mix(vec3(coat), kit ? albedo * 0.60f + 0.34f : albedo, metal);
                    vec3 fr = f0 + (max(vec3(1.0f - rough), f0) - f0) * pow(1.0f - nv, 5.0f);
                    vec3 env = LSky(reflect(-viewDir, normal), rough);
                    vec3 fx = LEffectLights(data.WorldPos, normal);
                    c = (irr + fx) * albedo * (1.0f - 0.75f * metal) + fx * f0 * 0.6f;
                    c += f0 * min(ggx, 8.0f) * nl * sh * LOOK_SUN_TINT * 1.3f;
                    c += env * fr * ao * (0.55f + 0.45f * sh) * mix(0.55f, 1.0f, metal);
                    c += albedo * emis;
                    if (kit)
                    {
                        // readability (2026-12-21): from 25 m out, a rim of light in the team's colour (the palette's
                        // first swatch, recoloured per team) so a small unit's outline stands off the grass
                        float far = smoothstep(100.0f, 360.0f, data.Distance);
                        if (far > 0.0f)
                        {
                            vec3 team = textureLod(uni_PrimaryTexture, vec2(0.0625f, 0.0625f), 0.0f).rgb;
                            team = team * 0.8f + vec3(0.2f, 0.2f + 0.32f * team.b * (1.0f - team.r), 0.2f);
                            c += team * (pow(1.0f - nv, 2.0f) * far * 0.75f * (0.6f + 0.4f * sh));
                        }
                    }
                }
                c = LUnderwater(c, data.WorldPos, lookT, kind == 2 ? (uni_LookArena.x > 0.5f ? 0.26f : 0.45f) : (uni_LookArena.x > 0.5f ? 0.75f : 1.0f));
                result = vec4(c, 1.0f);
            }
#endif
        }
#endif

        color = vec4(min(vec3(LOOK_WHITE), result.rgb), 1.0f);
    }
#endif

    if (own)
    {
        color.a *= texel0.a;
    }
    else if (uni_PrimaryTextureEnabled)
    {
        vec4 texel = texture(uni_PrimaryTexture, data.TexCoord0);
        // Autocolobot (#741): the fixed-function texture-factor operations the engine fades particles with
        // Look 2: the effect sprites' backgrounds are not quite black, which shows as squares on dark water
        if (LOOKX > 1.5f && uni_TextureMixMode != 0) texel.rgb = max(texel.rgb - 0.035f, vec3(0.0f)) * 1.036f;
        // (modes 3 and 4: the same two for quads drawn as one batch, each with its factor in its vertex colour)
        if (uni_TextureMixMode == 1)
            color = vec4(texel.rgb * uni_TextureFactor.rgb, color.a * texel.a);
        else if (uni_TextureMixMode == 2)
            color = vec4(min(texel.rgb + uni_TextureFactor.rgb, vec3(1.0f)), color.a * texel.a);
        else if (uni_TextureMixMode == 3)
            color = vec4(texel.rgb * data.Color.rgb, color.a * texel.a);
        else if (uni_TextureMixMode == 4)
            color = vec4(min(texel.rgb + data.Color.rgb, vec3(1.0f)), color.a * texel.a);
        else
            color = color * texel;
    }

    if (uni_SecondaryTextureEnabled && !(own && kind == 2))
    {
        color = color * texture(uni_SecondaryTexture, data.TexCoord1);
    }

    if (own)
    {
    }
#if LOOK_MAX >= 2
    else if (LOOKX > 1.5f && kind == 3 && uni_LookQ2.x > 0.5f)
    {
        // Look 2, water: blended by alpha (water.cpp). Clear looking down (the ground under it carries the depth
        // colour), a mirror of the sky at grazing angles, small moving waves, the sun's glitter.
        vec3 V = normalize(data.ViewDir);
        vec2 p = data.WorldPos.xz * 0.05f;
        float t = lookT;
        float calm = 1.0f / (1.0f + data.Distance * 0.004f);
        // two layers of noise drifting against each other: irregular swell, then small ripples (calmer far away)
        vec2 qa = p * 1.6f + vec2(t * 0.11f, t * 0.07f), qb = p * 5.3f - vec2(t * 0.23f, -t * 0.17f);
        const float E = 0.35f;
        vec2 g = vec2(LNoise(qa + vec2(E, 0.0f)) - LNoise(qa - vec2(E, 0.0f)), LNoise(qa + vec2(0.0f, E)) - LNoise(qa - vec2(0.0f, E))) * 2.2f
               + vec2(LNoise(qb + vec2(E, 0.0f)) - LNoise(qb - vec2(E, 0.0f)), LNoise(qb + vec2(0.0f, E)) - LNoise(qb - vec2(0.0f, E))) * 1.3f * calm;
        vec3 N = normalize(vec3(g.x * 0.16f, 1.0f, g.y * 0.16f));
        float nv = max(dot(N, V), 0.0f);
        float fres = 0.02f + 0.98f * pow(1.0f - nv, 5.0f);
        vec3 R = reflect(-V, N);
        R.y = abs(R.y);
        vec3 refl = LSky(R, 0.03f);
        vec3 body = vec3(0.05f, 0.30f, 0.37f);
        vec3 fx = LEffectLights(data.WorldPos, N);
        color.rgb = mix(body, refl, fres) + fx * (0.10f + 0.5f * fres);
        color.a = clamp(mix(0.30f, 1.0f, fres) + dot(fx, vec3(0.2f)), 0.0f, 1.0f);
        if (uni_LookDepthP.x > 0.0f)
        {
            // the water's thickness along the view ray: clear and soft-edged in the shallows, foam where it ends
            // (knob waterz, look 6: the surface's own depth from the pixel, not from the vertices: a triangle with a
            // corner behind the camera carries a wrong distance, and the water next to the camera got a hole with
            // straight edges and a rim of foam)
            float wz = uni_LookQ4.x > 0.5f ? 1.0f / mix(uni_LookDepthP.x, uni_LookDepthP.y, gl_FragCoord.z) : data.Distance;
            float thick = max(LSceneZ() - wz, 0.0f);
            float body2 = 1.0f - exp(-thick * 0.035f);
            // (the arena: the tanks cross the lagoon on its bed, 4 to 7 m down: clearer water, so they can be seen)
            color.a = clamp(fres + (1.0f - fres) * (0.10f + (uni_LookArena.x > 0.5f ? 0.40f : 0.62f) * body2) + dot(fx, vec3(0.2f)), 0.0f, 1.0f);
            float lace = LNoise(data.WorldPos.xz * 0.9f + vec2(t * 0.25f, -t * 0.15f));
            float edge = (1.0f - smoothstep(0.0f, 3.0f, thick)) * smoothstep(0.35f, 0.75f, lace + 0.35f * (1.0f - smoothstep(0.0f, 1.0f, thick)));
            color.rgb = mix(color.rgb, vec3(0.93f, 0.96f, 1.0f), edge * 0.8f);
            color.a = max(color.a, edge * 0.8f) * smoothstep(0.0f, 0.5f, thick);
        }
    }
#endif
#if LOOK_MAX >= 1
    else if (LOOKX > 0.5f && LOOKY > 0.5f && LOOKY < 1.5f && uni_LookLvl.x < 0.5f)
    {
        // (the full game: not on another planet's ground. It made Crystalium's blue ground green)
        // Autocolobot look, terrain: the stock grass is a neon green. Less saturation, a warmer hue, and broad
        // patches of lighter and darker ground (~100 m) so it doesn't read as one flat colour.
        float l = dot(color.rgb, vec3(0.299f, 0.587f, 0.114f));
        vec2 p = data.WorldPos.xz * 0.004f;
        float n = sin(p.x * 3.1f + sin(p.y * 2.3f) * 1.7f) * sin(p.y * 2.7f + sin(p.x * 1.9f) * 1.3f);
        // only where the ground is coloured (grass): snow and rock keep their hue
        float sat = max(color.r, max(color.g, color.b)) - min(color.r, min(color.g, color.b));
        float k = smoothstep(0.08f, 0.35f, sat);
        vec3 c = mix(vec3(l), color.rgb, 0.64f) * vec3(1.10f, 0.97f, 0.76f);
        color.rgb = mix(color.rgb, c, k) * (1.0f + 0.11f * n);
    }
    else if (LOOKX > 0.5f && LOOKY > 2.5f && LOOKY < 3.5f)
    {
        // Autocolobot look, water: the stock surface is a flat green sheet. A blue-teal body, moving ripples,
        // the sky reflected at grazing angles (Fresnel), sun glints; more opaque, so the ground under it recedes.
        vec3 V = normalize(data.ViewDir);
        vec2 p = data.WorldPos.xz * 0.05f;
        float t = uni_Look.z;
        vec2 g = vec2(cos(p.x * 1.7f + t * 1.3f) + 0.6f * cos(p.x * 3.9f - p.y * 2.3f + t * 2.1f) + 0.3f * cos(p.x * 9.1f + p.y * 6.7f - t * 3.3f),
                      cos(p.y * 1.9f - t * 1.1f) + 0.6f * cos(p.y * 4.3f + p.x * 2.7f + t * 1.7f) + 0.3f * cos(p.y * 8.3f - p.x * 7.1f + t * 2.9f));
        vec3 N = normalize(vec3(g.x * 0.07f, 1.0f, g.y * 0.07f));
        float fres = pow(1.0f - max(dot(N, V), 0.0f), 4.0f);
        vec3 body = mix(color.rgb, vec3(0.06f, 0.34f, 0.50f), 0.62f);
        vec3 sky = vec3(0.78f, 0.83f, 0.96f);
        vec3 L = normalize(vec3(0.45f, 0.55f, -0.70f));
        float glint = pow(max(dot(reflect(-L, N), V), 0.0f), 160.0f);
        color.rgb = mix(body, sky, clamp(fres * 0.75f, 0.0f, 1.0f)) + vec3(1.0f, 0.95f, 0.85f) * glint * 0.9f;
        color.a = clamp(color.a + 0.18f + 0.45f * fres, 0.0f, 1.0f);
    }
    if (LOOKX > 0.5f && LOOKY > 0.5f && LOOKY < 3.5f && uni_FogEnabled)
    {
        // Autocolobot look: aerial perspective. Distant ground, water and objects drift towards the horizon's
        // light, so the valley has depth (the stock fog only starts near the far plane).
        float hazeD = data.Distance * 0.00042f;
        if (uni_LookFogH.x > 0.0f)
        {
            // By height (2026-12-23, knob foggrade; 0 = as before): the haze lies in the valley. Its density falls
            // with the height over the valley's floor (y = the floor, z = 1 / the height at which it is 1/e); the
            // mean along the line of sight, against the mean of a look at the floor from the same eye: a ridge or
            // a summit stands clear of it from any height. Far off the floor's haze is deeper than it was (w, from
            // 60 m to 350 m away), so the valley has distance in it; near the camera it is what it was.
            float a = max((data.WorldPos.y - uni_LookFogH.y) * uni_LookFogH.z, 0.0f);
            float b = max((data.WorldPos.y + data.ViewDir.y - uni_LookFogH.y) * uni_LookFogH.z, 0.0f);
            float ea = exp(-a), eb = exp(-b);
            float m = abs(b - a) > 0.01f ? (ea - eb) / (b - a) : ea;
            float m0 = b > 0.01f ? (1.0f - eb) / b : 1.0f;
            hazeD *= mix(1.0f, mix(1.0f, uni_LookFogH.w, smoothstep(240.0f, 1400.0f, data.Distance)) * m / m0, uni_LookFogH.x);
        }
        float haze = 1.0f - exp(-hazeD);
        // (the full game: the level's own horizon, and none where its air has no fog colour)
        if (uni_LookLvl.x > 0.5f) color.rgb = mix(color.rgb, uni_LookLvlFog.rgb, haze * 0.55f * uni_LookLvl.y);
        else
        color.rgb = mix(color.rgb, uni_LookArena.x > 0.5f ? uni_LookArenaHor.rgb : vec3(0.78f, 0.80f, 0.90f), haze * 0.55f);
    }
#endif
    if (uni_FogEnabled)
    {
        float interpolate = (data.Distance - uni_FogRange.x) / (uni_FogRange.y - uni_FogRange.x);

        // Look 2: the far fog is the sky's horizon colour (fs_post_sky.glsl), so the land's end melts into it
        vec4 fogColor = (LOOKX > 1.5f && LOOKY > 0.5f && LOOKY < 3.5f && uni_LookLvl.x < 0.5f) ? vec4(uni_LookArena.x > 0.5f ? uni_LookArenaHor.rgb : vec3(0.78f, 0.80f, 0.90f), uni_FogColor.a) : uni_FogColor;
        color = mix(color, fogColor, clamp(interpolate, 0.0f, 1.0f));
    }

#if LOOK_MAX >= 2
    if (LOOKX > 1.5f && kind == 5)
    {
        // Look 2, an explosion's blast (CParticle::AcDrawBlast; w = its progress): a white-hot flash with rays for
        // the first instants, then a shock ring racing outwards. Added to the scene.
        vec2 q = data.TexCoord0 * 2.0f - 1.0f;
        float r = length(q), p = uni_Look.w;
        float grow = 1.0f - exp(-p * 6.0f);
        float ringR = 0.12f + 0.80f * grow, ringW = 0.045f + 0.06f * grow;
        float ring = exp(-pow((r - ringR) / ringW, 2.0f)) * pow(max(1.0f - p / 0.7f, 0.0f), 1.5f) * 1.7f;
        float fl = max(0.0f, 1.0f - p * 6.0f);
        float ang = atan(q.y, q.x);
        float rays = pow(abs(sin(ang * 5.0f + 1.3f)), 10.0f) * 0.6f + pow(abs(sin(ang * 3.0f + 0.4f)), 6.0f) * 0.4f;
        float core = exp(-r * r * 9.0f) * 1.8f + exp(-r * 4.5f) * rays * 0.9f;
        // z = 1: the ring lying on the ground (no flash); 0: the camera-facing flash, a fainter ring;
        // 2: a shot striking home (CParticle::AcDrawHits): the flash alone, with longer rays
        float hit = step(1.5f, uni_Look.z);
        float lying = uni_Look.z * (1.0f - hit);
        ring *= 1.0f - hit;
        core = mix(core, exp(-r * r * 20.0f) * 1.1f + exp(-r * 3.2f) * rays * 1.3f, hit);
        float hdr = step(1.5f, LOOK_WHITE);     // HDR: the flash is brighter than white (it blooms and rolls off)
        vec3 c = vec3(1.0f, 0.80f, 0.52f) * ring * mix(0.16f, 1.0f, lying) * (1.0f + 0.3f * hdr) + vec3(1.0f, 0.93f, 0.80f) * core * fl * fl * (1.0f - lying) * (1.0f + 1.3f * hdr);
        c *= 1.0f - smoothstep(0.88f, 1.0f, r);
        if (uni_LookDepthP.x > 0.0f) c *= clamp((LSceneZ() - data.Distance) * mix(0.25f, 1.2f, lying), 0.0f, 1.0f);
        color = vec4(min(c, vec3(LOOK_WHITE)), 1.0f);
    }
    if (LOOKX > 1.5f && kind == 6)
    {
        // Look 3, a blast's sprites (CParticle::AcDrawSmoke; all in one draw call, so what each one is rides on its
        // vertices: TexCoord1.x = its life 0..1, y = a seed 0..63 (its fraction = how thick) + 64 x the sort:
        // 0 smoke, 1 steam off the water, 2 the fireball). The colour is already multiplied by the alpha: the
        // blending adds the fire and lays the smoke over what is behind.
        vec2 q = data.TexCoord0 * 2.0f - 1.0f;
        float r = length(q), life = data.TexCoord1.x;
        float sort = floor(data.TexCoord1.y / 64.0f + 0.01f), seed = data.TexCoord1.y - sort * 64.0f;
        float thick = fract(seed);
        float soft = uni_LookDepthP.x > 0.0f ? clamp((LSceneZ() - data.Distance) * 0.25f, 0.0f, 1.0f) : 1.0f;
        if (sort > 1.5f && sort < 2.5f)
        {
            // the fireball: white-hot and brighter than white at first, a ragged ball that swells, cools through
            // yellow and orange to red and breaks up into soot
            float n = TFbm(q * 2.3f + vec2(seed * 0.37f, seed * 0.21f - life * 1.6f));
            float n2 = TNoise(q * 6.0f + vec2(-seed * 0.3f, seed * 0.17f + life * 3.0f));
            float d = r + (n - 0.5f) * (0.45f + 0.5f * life) + (n2 - 0.5f) * 0.16f;
            float body = 1.0f - smoothstep(0.50f, 0.92f, d);
            float heat = clamp((1.15f - d * 1.1f) * (1.0f - life) * (1.0f - life) * 1.6f + (n - 0.5f) * 0.7f * life, 0.0f, 1.5f);
            vec3 fire = vec3(1.0f, 0.20f, 0.03f) * smoothstep(0.03f, 0.40f, heat) + vec3(0.6f, 0.45f, 0.06f) * smoothstep(0.30f, 0.80f, heat)
                      + vec3(0.5f, 0.6f, 0.6f) * smoothstep(0.80f, 1.30f, heat);
            float hdr = step(1.5f, LOOK_WHITE);
            fire *= body * (1.0f + 2.2f * hdr * (1.0f - life)) * (1.0f - smoothstep(0.75f, 1.0f, life));
            float soot = body * smoothstep(0.15f, 0.6f, life) * (1.0f - smoothstep(0.7f, 1.0f, life)) * (1.0f - smoothstep(0.1f, 0.5f, heat)) * 0.75f;
            color = vec4(min(fire, vec3(LOOK_WHITE)) + vec3(0.05f, 0.045f, 0.04f) * soot, max(soot, 0.004f)) * soft;
        }
        else
        {
            // a puff of the column: billowing, dark and lit from below by the fire at first, grey and thin as it
            // rises and spreads. Steam: white and thinner.
            float n = TFbm(q * 1.7f + vec2(seed * 0.13f, -seed * 0.22f + life * 1.3f));
            float n2 = TNoise(q * 5.0f + vec2(-seed * 0.3f, seed * 0.17f));
            float dens = 1.0f - smoothstep(0.38f, 1.0f, r + (n - 0.5f) * 0.9f + (n2 - 0.5f) * 0.25f);
            float a = dens * smoothstep(0.0f, 0.035f, life) * pow(1.0f - life, 1.5f) * mix(0.80f, 0.42f, sort) * (0.25f + 0.75f * thick / 0.95f);
            // (sort 3: a puff of the arena's ash plume, CParticle::AcVentSprites: its thickness is all of its strength,
            // so it can thin out to nothing next to the camera; ash-brown, lit from the vent below while it is young)
            bool plume = sort > 2.5f;
            // (and it ends inside its quad: a large puff's noise reached the quad's edge, a straight cut in the sky)
            if (plume) { sort = 0.0f; a = dens * (1.0f - smoothstep(0.72f, 0.98f, r)) * smoothstep(0.0f, 0.05f, life) * pow(1.0f - life, 1.3f) * 0.70f * thick / 0.95f; }
            // (lit by the sun from above on the side the light comes from)
            float lit = clamp(0.55f - q.y * 0.45f + q.x * 0.18f * sign(uni_LookSun.x) + (n - 0.5f) * 0.9f, 0.0f, 1.0f);
            vec3 c = mix(vec3(0.045f, 0.04f, 0.04f), vec3(0.40f, 0.385f, 0.37f), lit * (0.35f + 0.65f * smoothstep(0.0f, 0.5f, life)));
            c = mix(c, mix(vec3(0.62f, 0.66f, 0.70f), vec3(1.0f), lit), sort);
            if (plume) c = mix(vec3(0.150f, 0.132f, 0.122f), vec3(0.520f, 0.480f, 0.440f), lit * (0.45f + 0.55f * smoothstep(0.0f, 0.5f, life))) + vec3(1.0f, 0.36f, 0.08f) * exp(-life * 26.0f) * clamp(0.6f + q.y, 0.0f, 1.0f) * (LOOK_WHITE > 1.5f ? 1.5f : 0.9f);
            else
            c += vec3(1.0f, 0.42f, 0.10f) * exp(-life * 16.0f) * clamp(0.5f + q.y, 0.0f, 1.0f) * (1.0f - sort) * 1.2f;
            a *= soft;
            color = vec4(c * a, a);
        }
    }
    if (LOOKX > 1.5f && kind == 8)
    {
        // Look 3, a piece thrown out of a blast (CParticle::AcDrawDebris): charred metal lit by the sun and the sky,
        // glowing while it is hot (TexCoord1.x = heat 1..0, y = its shade)
        vec3 n = normalize(data.Normal);
        if (dot(n, data.ViewDir) < 0.0f) n = -n;
        float nl = max(dot(n, uni_LookSun.xyz), 0.0f);
        vec3 c = vec3(0.10f, 0.095f, 0.09f) * data.TexCoord1.y * (0.45f + 0.35f * (n.y * 0.5f + 0.5f) + 1.25f * nl);
        float heat = data.TexCoord1.x;
        c += vec3(1.0f, 0.36f, 0.07f) * heat * heat * (LOOK_WHITE > 1.5f ? 3.0f : 1.0f);
        color = vec4(min(c, vec3(LOOK_WHITE)), 1.0f);
    }
    if (LOOKX > 1.5f && kind == 7)
    {
        // Look 2, readability (2026-12-21): marks in a team's colour (the colour rides on the normal)
        vec3 team = normal;
        vec3 c = vec3(0.0f);
        if (uni_Look.z < 0.5f)
        {
            // a ring on the ground under a unit (CParticle::AcDrawMarks draws a box around the place; the ring is
            // put on whatever the depth texture has there, or on the water's surface over it)
            vec3 eyeP = data.WorldPos + data.ViewDir;
            vec3 P = eyeP - data.ViewDir * (LSceneZ() / data.Distance);
            // (a unit under water has its ring on the bed around it: on the surface over it, seen at a slant, the
            // ring would float well away from the unit)
            if (uni_LookEnv.y > 0.5f && P.y < uni_LookEnv.x && data.TexCoord1.x > uni_LookEnv.x - 0.5f && data.ViewDir.y > 0.001f)
                P = eyeP - data.ViewDir * ((eyeP.y - uni_LookEnv.x) / data.ViewDir.y);
            float code = data.TexCoord1.y;
            bool contact = code >= 32768.0f;
            if (contact) code -= 32768.0f;
            float radius = mod(code, 64.0f), k = floor(code / 64.0f) / 255.0f;
            if (contact)
            {
                // (look 6, knob contact: the ground darkens under a unit or building. P back on the scene, not on
                // the water; only near the ground's plane through the spot, whose normal rides in the colour's place)
                P = eyeP - data.ViewDir * (LSceneZ() / data.Distance);
                vec3 d = P - vec3(data.TexCoord0.x, data.TexCoord1.x, data.TexCoord0.y);
                float rr = length(d) / radius;
                float a = (1.0f - smoothstep(0.40f, 1.0f, rr)) * (1.0f - smoothstep(0.30f, 0.75f, abs(dot(d, normal)))) * k;
                if (uni_LookDepthP.x <= 0.0f) a = 0.0f;
                color = vec4(0.0f, 0.0f, 0.0f, a);
            }
            else
            {
            float r = length(P.xz - data.TexCoord0) / radius;
            float ring = smoothstep(0.66f, 0.80f, r) * (1.0f - smoothstep(0.86f, 1.0f, r));
            float disc = (1.0f - smoothstep(0.2f, 0.80f, r)) * 0.10f;
            float level = 1.0f - smoothstep(0.35f, 0.85f, abs(P.y - data.TexCoord1.x) / radius);
            // blended by alpha (added to grass, red light reads orange). Only the box's far faces are drawn.
            float a = clamp((ring * 0.68f + disc) * level * k * uni_Look.w, 0.0f, 1.0f);
            if (uni_LookDepthP.x <= 0.0f) a = 0.0f;
            color = vec4(team * 1.1f, a);
            }
        }
        else
        {
            // a shot's streak: bright at the head, fading to the tail, soft across; a white-hot line in the middle
            // (z = 2: a spark out of a blast, CParticle::AcDrawSparks: its brightness rides on the vertex)
            float across = 1.0f - abs(data.TexCoord0.y * 2.0f - 1.0f), along = data.TexCoord0.x;
            float a = across * across * pow(1.0f - along, 1.5f) * smoothstep(0.0f, 0.06f, along);
            c = team * a * 1.25f + vec3(1.0f, 0.95f, 0.85f) * pow(a, 6.0f) * 0.8f;
            if (uni_Look.z > 1.5f) c *= data.TexCoord1.x * (LOOK_WHITE > 1.5f ? 2.0f : 1.0f);
            if (uni_LookDepthP.x > 0.0f) c *= clamp((LSceneZ() - data.Distance) * 0.6f, 0.0f, 1.0f);
            color = vec4(min(c, vec3(LOOK_WHITE)), 1.0f);
        }
    }
    if (LOOKX > 1.5f && kind == 4 && uni_LookDepthP.x > 0.0f)
    {
        // Look 2, effects: fade where the sprite meets the ground or a unit (no hard line where it cuts in)
        float soft = clamp((LSceneZ() - data.Distance) * 0.30f, 0.0f, 1.0f);
        // ... and sink into the water's colour below the surface (they are drawn over the water: a fire on the lake
        // bed showed at full strength, as a glowing shape cut off straight where it met the bed)
        vec3 sunk = vec3(1.0f);
        float deep = uni_LookEnv.x - data.WorldPos.y;
        if (uni_LookEnv.y > 0.5f && deep > 1.5f)
            sunk = exp(-(deep - 1.5f) * vec3(0.45f, 0.28f, 0.24f));
        // (mix mode 1: sprites added to the scene, black = nothing; 2: sprites that darken it, white = nothing)
        // (HDR: fire, shots and sparks are light sources: half as bright again, so they glow and layers of them go to white)
        // (modes 3 and 4: the same two, drawn as one batch)
        if (uni_TextureMixMode == 1 || uni_TextureMixMode == 3) color.rgb *= soft * sunk * (LOOK_WHITE > 1.5f ? 1.5f : 1.0f);
        else if (uni_TextureMixMode == 2 || uni_TextureMixMode == 4) color.rgb = mix(vec3(1.0f), color.rgb, soft * sunk.g);
        else color.a *= soft * sunk.g;
    }
#endif

    // (perf, 2026-12-23) a program that may discard a pixel makes a phone's GPU shade the pixels hidden behind what
    // is drawn later (no early depth write, no hidden-pixel removal). The variants drawn without the alpha test
    // (the terrain, most objects, the water) are compiled without it: LOOK_ALPHATEST 0.
#if !defined(LOOK_KIND) || LOOK_ALPHATEST
    if (uni_AlphaTestEnabled)
    {
        if(color.a < uni_AlphaReference)
            discard;
    }
#endif

#if LOOK_MAX >= 2
    if (uni_LookEnv.w > 0.5f)
    {
        // HDR in R11F_G11F_B10F: 6 bits of mantissa for red and green, 5 for blue (32 steps from 0.5 to 1.0), which
        // bands on a smooth blue surface or the water. Half a step of noise per channel, relative to the value.
        float n = fract(sin(dot(gl_FragCoord.xy, vec2(12.9898f, 78.233f))) * 43758.5453f) - 0.5f;
        color.rgb *= 1.0f + n * vec3(0.0156f, 0.0156f, 0.0312f);
    }
#endif

    out_FragColor = color;
}
