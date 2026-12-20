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
    vec2 TexCoord0;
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

const vec3 LOOK_SUN_TINT = vec3(1.10, 1.00, 0.86);       // warm key light
const vec3 LOOK_SKY_TINT = vec3(0.86, 0.98, 1.22);       // cool ambient from above
const vec3 LOOK_GROUND_TINT = vec3(0.80, 0.74, 0.56);    // bounce from below
const vec3 LOOK_SHADOW_TINT = vec3(0.74, 0.84, 1.06);    // shadows lean blue

out vec4 out_FragColor;

void main()
{
    vec4 color = data.Color;

    if (uni_LightCount > 0)
    {
        vec4 ambient = vec4(0.0f);
        vec4 diffuse = vec4(0.0f);
        vec4 specular = vec4(0.0f);

        vec3 normal = normalize(data.Normal);
        bool look = uni_Look.x > 0.5f;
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
            float wrap = (uni_Look.y > 1.5f) ? 0.18f : 0.0f;
            diffuse.rgb += clamp((nl + wrap) / (1.0f + wrap), 0.0f, 1.0f) * d;
            if (uni_Look.y > 1.5f)
            {
                vec3 H = normalize(L + viewDir);
                lookSpec += pow(max(dot(normal, H), 0.0f), 48.0f) * step(0.0f, nl) * d;
            }
        }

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
            value += textureOffset(uni_ShadowTexture, data.ShadowCoord.xyz, ivec2( 1, 0))
                   + textureOffset(uni_ShadowTexture, data.ShadowCoord.xyz, ivec2(-1, 0))
                   + textureOffset(uni_ShadowTexture, data.ShadowCoord.xyz, ivec2( 0, 1))
                   + textureOffset(uni_ShadowTexture, data.ShadowCoord.xyz, ivec2( 0,-1));
            value = value * (1.0f / 5.0f);
#endif
            if (uni_Look.x > 0.5f)
            {
                // Autocolobot look: a wider, softer penumbra (4 more taps at 2 texels on the diagonals)
                float wide = textureOffset(uni_ShadowTexture, data.ShadowCoord.xyz, ivec2( 2, 2))
                           + textureOffset(uni_ShadowTexture, data.ShadowCoord.xyz, ivec2(-2, 2))
                           + textureOffset(uni_ShadowTexture, data.ShadowCoord.xyz, ivec2( 2,-2))
                           + textureOffset(uni_ShadowTexture, data.ShadowCoord.xyz, ivec2(-2,-2));
                value = (value * 5.0f + wide) * (1.0f / 9.0f);
            }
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
        if (look)
        {
            // Hemisphere ambient (sky above, ground bounce below); a warm key light against cool shadows; the
            // scene's negative lights only darken part of the way (stock: slopes facing them went black).
            float up = normal.y * 0.5f + 0.5f;
            vec3 hemi = mix(LOOK_GROUND_TINT, LOOK_SKY_TINT, up);
            vec3 amb = uni_AmbientColor.rgb * (ambient.rgb + uni_GlobalAmbient.rgb) * hemi;
            vec3 lit = max(diffuse.rgb + 0.45f * lookNeg, vec3(0.0f)) * LOOK_SUN_TINT;
            float sh = uni_ShadowTextureEnabled ? clamp((shadow - uni_ShadowColor) / max(1.0f - uni_ShadowColor, 0.001f), 0.0f, 1.0f) : 1.0f;
            vec3 shade = mix(LOOK_SHADOW_TINT * uni_ShadowColor, vec3(1.0f), sh);
            vec3 sum = amb + uni_DiffuseColor.rgb * lit * shade;
            if (uni_Look.y > 1.5f)
            {
                // objects: a tight highlight and a sky-coloured rim at grazing angles (painted metal)
                float fres = pow(1.0f - max(dot(normal, viewDir), 0.0f), 3.0f);
                sum += lookSpec * 0.55f * sh * LOOK_SUN_TINT;
                sum += fres * (0.10f + 0.22f * up) * LOOK_SKY_TINT;
            }
            else if (uni_Look.y > 0.5f)
            {
                // terrain: keep slopes away from the light readable (sky light), never black
                sum = max(sum, uni_DiffuseColor.rgb * 0.20f * hemi);
            }
            result = vec4(sum, 1.0f);
        }

        color = vec4(min(vec3(1.0f), result.rgb), 1.0f);
    }

    if (uni_PrimaryTextureEnabled)
    {
        vec4 texel = texture(uni_PrimaryTexture, data.TexCoord0);
        // Autocolobot (#741): the fixed-function texture-factor operations the engine fades particles with
        if (uni_TextureMixMode == 1)
            color = vec4(texel.rgb * uni_TextureFactor.rgb, color.a * texel.a);
        else if (uni_TextureMixMode == 2)
            color = vec4(min(texel.rgb + uni_TextureFactor.rgb, vec3(1.0f)), color.a * texel.a);
        else
            color = color * texel;
    }

    if (uni_SecondaryTextureEnabled)
    {
        color = color * texture(uni_SecondaryTexture, data.TexCoord1);
    }

    if (uni_Look.x > 0.5f && uni_Look.y > 0.5f && uni_Look.y < 1.5f)
    {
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
    else if (uni_Look.x > 0.5f && uni_Look.y > 2.5f)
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
    if (uni_Look.x > 0.5f && uni_Look.y > 0.5f && uni_FogEnabled)
    {
        // Autocolobot look: aerial perspective. Distant ground, water and objects drift towards the horizon's
        // light, so the valley has depth (the stock fog only starts near the far plane).
        float haze = 1.0f - exp(-data.Distance * 0.00042f);
        color.rgb = mix(color.rgb, vec3(0.78f, 0.80f, 0.90f), haze * 0.55f);
    }
    if (uni_FogEnabled)
    {
        float interpolate = (data.Distance - uni_FogRange.x) / (uni_FogRange.y - uni_FogRange.x);

        color = mix(color, uni_FogColor, clamp(interpolate, 0.0f, 1.0f));
    }

    if (uni_AlphaTestEnabled)
    {
        if(color.a < uni_AlphaReference)
            discard;
    }

    out_FragColor = color;
}
