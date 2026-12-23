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

// VERTEX SHADER - NORMAL MODE
#version 330 core

uniform mat4 uni_ProjectionMatrix;
uniform mat4 uni_ViewMatrix;
// Autocolobot perf: the model matrix and the normals' matrix as one array, so one call sets both (they change
// together, for every part of every object: ~220 times a frame)
uniform mat4 uni_ModelNormal[2];
#define uni_ModelMatrix uni_ModelNormal[0]
#define uni_NormalMatrix uni_ModelNormal[1]
uniform mat4 uni_ShadowMatrix;

// Autocolobot (2026-12-21): LOOK_LITE (#defined by the device for a software renderer: the look knob "lite") lights
// per vertex, with the stock formula less the specular term; the fragment shader then only textures and fogs.
#ifdef LOOK_LITE
struct LightParams
{
    vec4 Position;
    vec4 Ambient;
    vec4 Diffuse;
    vec4 Specular;
};
uniform vec4 uni_AmbientColor;
uniform vec4 uni_DiffuseColor;
uniform vec4 uni_GlobalAmbient;
uniform int uni_LightCount;
uniform LightParams uni_Light[4];
uniform vec4 uni_Look;      // x = look level, y = kind of surface (1 terrain, 2 object): see fs_normal.glsl
// (perf, 2026-12-23) the program's variants: the level and the kind as constants (see fs_normal.glsl)
#ifdef LOOK_KIND
#define LOOKX float(LOOK_LEVEL)
#define LOOKY float(LOOK_KIND)
#else
#define LOOKX uni_Look.x
#define LOOKY uni_Look.y
#endif
#endif

layout(location = 0) in vec4 in_VertexCoord;
layout(location = 1) in vec3 in_Normal;
layout(location = 2) in vec4 in_Color;
layout(location = 3) in vec2 in_TexCoord0;
layout(location = 4) in vec2 in_TexCoord1;

out VertexData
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
    vec3 ViewDir;      // Autocolobot look: surface -> eye, world space (not normalized)
    vec3 WorldPos;
} data;

void main()
{
    vec4 position = uni_ModelMatrix * in_VertexCoord;
    vec4 eyeSpace = uni_ViewMatrix * position;
    gl_Position = uni_ProjectionMatrix * eyeSpace;
    vec4 shadowCoord = uni_ShadowMatrix * position;

    data.Color = in_Color;
    data.TexCoord0 = in_TexCoord0;
    data.TexCoord1 = in_TexCoord1;
    data.Normal = normalize((uni_NormalMatrix * vec4(in_Normal, 0.0f)).xyz);
    data.ShadowCoord = vec4(shadowCoord.xyz / shadowCoord.w, 1.0f);
    data.Distance = abs(eyeSpace.z);
    data.ViewDir = transpose(mat3(uni_ViewMatrix)) * (-eyeSpace.xyz);
    data.WorldPos = position.xyz;
#ifdef LOOK_LITE
    vec4 ambient = vec4(0.0f), diffuse = vec4(0.0f);
    vec3 neg = vec3(0.0f);          // the scene's negative ("shading") lights, kept apart for the look
    bool look = LOOKX > 0.5f;
    float wrap = (look && LOOKY > 1.5f) ? 0.18f : 0.0f;     // look, objects: the side away from the light keeps its form
    for (int i = 0; i < 4; i++)
    {
        if (i >= uni_LightCount) break;
        ambient += uni_Light[i].Ambient;
        float nl = dot(data.Normal, uni_Light[i].Position.xyz);
        vec4 d = uni_Light[i].Diffuse;
        if (look && d.r + d.g + d.b < 0.0f) neg += clamp(nl, 0.0f, 1.0f) * d.rgb;
        else diffuse += clamp((nl + wrap) / (1.0f + wrap), 0.0f, 1.0f) * d;
    }
    data.LightColor = uni_AmbientColor * (ambient + uni_GlobalAmbient) + uni_DiffuseColor * diffuse;
    if (look)
    {
        // the look's lighting (fs_normal.glsl, look 1) per vertex: sky above / ground bounce below, a warm key light,
        // the negative lights darken only part of the way, slopes away from the light never go black
        float up = data.Normal.y * 0.5f + 0.5f;
        vec3 hemi = mix(vec3(0.80f, 0.74f, 0.56f), vec3(0.86f, 0.98f, 1.22f), up);
        vec3 sum = uni_AmbientColor.rgb * (ambient.rgb + uni_GlobalAmbient.rgb) * hemi
                 + uni_DiffuseColor.rgb * max(diffuse.rgb + 0.45f * neg, vec3(0.0f)) * vec3(1.10f, 1.00f, 0.86f);
        if (LOOKY > 0.5f && LOOKY < 1.5f) sum = max(sum, uni_DiffuseColor.rgb * 0.20f * hemi);
        data.LightColor = vec4(sum, 1.0f);
    }
#else
    data.LightColor = vec4(0.0f);
#endif
}
