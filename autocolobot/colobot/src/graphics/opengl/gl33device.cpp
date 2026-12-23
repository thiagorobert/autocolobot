/*
 * This file is part of the Colobot: Gold Edition source code
 * Copyright (C) 2001-2018, Daniel Roux, EPSITEC SA & TerranovaTeam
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

#include "graphics/opengl/gl33device.h"

#include "common/config.h"

#include "common/config_file.h"
#include "common/image.h"
#include "common/logger.h"
#include "common/make_unique.h"

#include "graphics/core/light.h"

#include "graphics/engine/engine.h"
#include "graphics/engine/look.h"

#include "graphics/opengl/glframebuffer.h"

#include "math/geometry.h"


#include <SDL.h>
#include <physfs.h>

#ifdef __EMSCRIPTEN__
#include <emscripten/html5_webgl.h>
#endif

#include <cassert>
#include <cstring>


// Graphics module namespace
namespace Gfx
{

#ifdef __EMSCRIPTEN__
// Autocolobot web: WebGL 2 has no CLAMP_TO_BORDER (INVALID_ENUM). Its one user is the shadow map
// (CEngine::UseShadowMapping), whose white border fs_normal.glsl emulates, so clamp to the edge.
static const GLint WRAP_CLAMP_TO_BORDER = GL_CLAMP_TO_EDGE;
#else
static const GLint WRAP_CLAMP_TO_BORDER = GL_CLAMP_TO_BORDER;
#endif

#ifdef __EMSCRIPTEN__
// Autocolobot web: glMultiDrawArrays needs WEBGL_multi_draw. Firefox (and Safari) don't have it,
// and Emscripten then throws ("GLctx.multiDrawWebgl is null"), which killed the main loop at the
// first text draw. Use it where the browser has it, else one glDrawArrays per primitive.
static bool s_webMultiDraw = false;

static void MultiDrawArrays(GLenum mode, const GLint* first, const GLsizei* count, GLsizei drawCount)
{
    if (s_webMultiDraw)
    {
        glMultiDrawArrays(mode, first, count, drawCount);
        return;
    }
    for (GLsizei i = 0; i < drawCount; ++i)
        glDrawArrays(mode, first[i], count[i]);
}
#else
#define MultiDrawArrays glMultiDrawArrays
#endif

CGL33Device::CGL33Device(const DeviceConfig &config)
    : m_config(config)
{}


CGL33Device::~CGL33Device()
{
}

void CGL33Device::DebugHook()
{
    /* This function is only called here, so it can be used
     * as a breakpoint when debugging using gDEBugger */
#ifndef __EMSCRIPTEN__ // Autocolobot: no glColor3i in WebGL 2
    glColor3i(0, 0, 0);
#endif
}

void CGL33Device::DebugLights()
{
    Gfx::ColorHSV color(0.0, 1.0, 1.0);

    glLineWidth(3.0f);
    glDisable(GL_LIGHTING);
    glDepthMask(GL_FALSE);
    glDisable(GL_BLEND);

    Math::Matrix saveWorldMat = m_worldMat;
    Math::Matrix identity;
    identity.LoadIdentity();
    SetTransform(TRANSFORM_WORLD, identity);

    for (int i = 0; i < static_cast<int>( m_lights.size() ); ++i)
    {
        color.h = static_cast<float>(i) / static_cast<float>(m_lights.size());
        if (m_lightsEnabled[i])
        {
            const Light& l = m_lights[i];
            if (l.type == LIGHT_DIRECTIONAL)
            {
                Gfx::VertexCol v[2];
                v[0].coord = -Math::Normalize(l.direction) * 100.0f + Math::Vector(0.0f, 0.0f, 1.0f) * i;
                v[0].color = HSV2RGB(color);
                v[1].coord =  Math::Normalize(l.direction) * 100.0f + Math::Vector(0.0f, 0.0f, 1.0f) * i;
                v[1].color = HSV2RGB(color);
                while (v[0].coord.y < 60.0f && v[0].coord.y < 60.0f)
                {
                    v[0].coord.y += 10.0f;
                    v[1].coord.y += 10.0f;
                }
                DrawPrimitive(PRIMITIVE_LINES, v, 2);

                v[0].coord = v[1].coord + Math::Normalize(v[0].coord - v[1].coord) * 50.0f;

                glLineWidth(10.0f);
                DrawPrimitive(PRIMITIVE_LINES, v, 2);
                glLineWidth(3.0f);
            }
            else  if (l.type == LIGHT_POINT)
            {
                Gfx::VertexCol v[8];
                for (int i = 0; i < 8; ++i)
                    v[i].color = HSV2RGB(color);

                v[0].coord = l.position + Math::Vector(-1.0f, -1.0f, -1.0f) * 4.0f;
                v[1].coord = l.position + Math::Vector( 1.0f, -1.0f, -1.0f) * 4.0f;
                v[2].coord = l.position + Math::Vector( 1.0f,  1.0f, -1.0f) * 4.0f;
                v[3].coord = l.position + Math::Vector(-1.0f,  1.0f, -1.0f) * 4.0f;
                v[4].coord = l.position + Math::Vector(-1.0f, -1.0f, -1.0f) * 4.0f;
                DrawPrimitive(PRIMITIVE_LINE_STRIP, v, 5);

                v[0].coord = l.position + Math::Vector(-1.0f, -1.0f,  1.0f) * 4.0f;
                v[1].coord = l.position + Math::Vector( 1.0f, -1.0f,  1.0f) * 4.0f;
                v[2].coord = l.position + Math::Vector( 1.0f,  1.0f,  1.0f) * 4.0f;
                v[3].coord = l.position + Math::Vector(-1.0f,  1.0f,  1.0f) * 4.0f;
                v[4].coord = l.position + Math::Vector(-1.0f, -1.0f,  1.0f) * 4.0f;
                DrawPrimitive(PRIMITIVE_LINE_STRIP, v, 5);

                v[0].coord = l.position + Math::Vector(-1.0f, -1.0f, -1.0f) * 4.0f;
                v[1].coord = l.position + Math::Vector(-1.0f, -1.0f,  1.0f) * 4.0f;
                v[2].coord = l.position + Math::Vector( 1.0f, -1.0f, -1.0f) * 4.0f;
                v[3].coord = l.position + Math::Vector( 1.0f, -1.0f,  1.0f) * 4.0f;
                v[4].coord = l.position + Math::Vector( 1.0f,  1.0f, -1.0f) * 4.0f;
                v[5].coord = l.position + Math::Vector( 1.0f,  1.0f,  1.0f) * 4.0f;
                v[6].coord = l.position + Math::Vector(-1.0f,  1.0f, -1.0f) * 4.0f;
                v[7].coord = l.position + Math::Vector(-1.0f,  1.0f,  1.0f) * 4.0f;
                DrawPrimitive(PRIMITIVE_LINES, v, 8);
            }
            else if (l.type == LIGHT_SPOT)
            {
                Gfx::VertexCol v[5];
                for (int i = 0; i < 5; ++i)
                    v[i].color = HSV2RGB(color);

                v[0].coord = l.position + Math::Vector(-1.0f,  0.0f, -1.0f) * 4.0f;
                v[1].coord = l.position + Math::Vector( 1.0f,  0.0f, -1.0f) * 4.0f;
                v[2].coord = l.position + Math::Vector( 1.0f,  0.0f,  1.0f) * 4.0f;
                v[3].coord = l.position + Math::Vector(-1.0f,  0.0f,  1.0f) * 4.0f;
                v[4].coord = l.position + Math::Vector(-1.0f,  0.0f, -1.0f) * 4.0f;
                DrawPrimitive(PRIMITIVE_LINE_STRIP, v, 5);

                v[0].coord = l.position;
                v[1].coord = l.position + Math::Normalize(l.direction) * 100.0f;
                glEnable(GL_LINE_STIPPLE);
#ifndef __EMSCRIPTEN__ // Autocolobot: no glLineStipple in WebGL 2 (debug drawing only)
                glLineStipple(3.0, 0xFF);
#endif
                DrawPrimitive(PRIMITIVE_LINES, v, 2);
                glDisable(GL_LINE_STIPPLE);
            }
        }
    }

    glLineWidth(1.0f);
    glEnable(GL_LIGHTING);
    glDepthMask(GL_TRUE);
    glEnable(GL_BLEND);

    SetTransform(TRANSFORM_WORLD, saveWorldMat);
}

std::string CGL33Device::GetName()
{
    return std::string("OpenGL 3.3");
}

bool CGL33Device::Create()
{
    // Autocolobot perf: COLOBOT_BATCH=0 draws every particle on its own again (the page's ?batch=0), to compare
    if (const char* v = getenv("COLOBOT_BATCH")) m_acBatchAllowed = std::string(v) != "0";

    GetLogger()->Info("Creating CDevice - OpenGL 3.3\n");

    if (!InitializeGLEW())
    {
        m_errorMessage = "An error occurred while initializing GLEW.";
        return false;
    }

    // Extract OpenGL version
    int glMajor, glMinor;
    int glVersion = GetOpenGLVersion(glMajor, glMinor);

    if (glVersion < 32)
    {
        GetLogger()->Error("Unsupported OpenGL version: %d.%d\n", glMajor, glMinor);
        GetLogger()->Error("OpenGL 3.2 or newer is required to use this engine.\n");
        m_errorMessage = "It seems your graphics card does not support OpenGL 3.2.\n";
        m_errorMessage += "Please make sure you have appropriate hardware and newest drivers installed.\n";
        m_errorMessage += "(OpenGL 3.2 is roughly equivalent to Direct3D 10)\n\n";
        m_errorMessage += GetHardwareInfo();
        return false;
    }
    else if (glVersion < 33)
    {
        GetLogger()->Warn("Partially supported OpenGL version: %d.%d\n", glMajor, glMinor);
        GetLogger()->Warn("You may experience problems while running the game on this engine.\n");
        GetLogger()->Warn("OpenGL 3.3 or newer is recommended.\n");
    }
    else
    {
        const char* version = reinterpret_cast<const char*>(glGetString(GL_VERSION));
        const char* renderer = reinterpret_cast<const char*>(glGetString(GL_RENDERER));

        GetLogger()->Info("OpenGL %s\n", version);
        GetLogger()->Info("%s\n", renderer);
    }

    // Detect support of anisotropic filtering
#ifdef __EMSCRIPTEN__
    // Autocolobot web: a WebGL extension works only once enabled (getExtension). SDL's context
    // normally enables all of them, but don't rely on that: enable it here, and use it only if the
    // browser has it, so texParameterf(TEXTURE_MAX_ANISOTROPY_EXT) is never an INVALID_ENUM.
    m_capabilities.anisotropySupported = emscripten_webgl_enable_extension(
        emscripten_webgl_get_current_context(), "EXT_texture_filter_anisotropic");
    s_webMultiDraw = emscripten_webgl_enable_extension(emscripten_webgl_get_current_context(), "WEBGL_multi_draw");
    GetLogger()->Info("WEBGL_multi_draw %s\n", s_webMultiDraw ? "available" : "not available, drawing primitives one by one");
    // Autocolobot look (2026-12-21): float colour buffers for the HDR scene target. EXT_color_buffer_float makes
    // R11F_G11F_B10F and RGBA16F renderable (and multisampled); EXT_color_buffer_half_float only RGBA16F.
    if (emscripten_webgl_enable_extension(emscripten_webgl_get_current_context(), "EXT_color_buffer_float")) m_acHdrFormats = 3;
    else if (emscripten_webgl_enable_extension(emscripten_webgl_get_current_context(), "EXT_color_buffer_half_float")) m_acHdrFormats = 2;
    GetLogger()->Info("HDR colour buffers: %s\n", m_acHdrFormats == 3 ? "R11F_G11F_B10F, RGBA16F" : m_acHdrFormats == 2 ? "RGBA16F" : "none (RGBA8)");
#else
    m_acHdrFormats = 3;     // core since OpenGL 3.0
    m_capabilities.anisotropySupported = AreExtensionsSupported("GL_EXT_texture_filter_anisotropic");
#endif
    if (m_capabilities.anisotropySupported)
    {
        // Obtain maximum anisotropy level available
        float level;
        glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &level);
        m_capabilities.maxAnisotropy = static_cast<int>(level);

        GetLogger()->Info("Anisotropic filtering available\n");
        GetLogger()->Info("Maximum anisotropy: %d\n", m_capabilities.maxAnisotropy);
    }
    else
    {
        GetLogger()->Info("Anisotropic filtering not available\n");
    }

    m_capabilities.multisamplingSupported = true;
    glGetIntegerv(GL_MAX_SAMPLES, &m_capabilities.maxSamples);
    GetLogger()->Info("Multisampling supported, max samples: %d\n", m_capabilities.maxSamples);

    // Set just to be sure
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);

    glViewport(0, 0, m_config.size.x, m_config.size.y);

    // this is set in shader
    m_capabilities.maxLights = 4;

    m_lights           = std::vector<Light>(m_capabilities.maxLights, Light());
    m_lightsEnabled    = std::vector<bool>(m_capabilities.maxLights, false);

    int maxTextures = 0;
    glGetIntegerv(GL_MAX_TEXTURE_IMAGE_UNITS, &maxTextures);
    GetLogger()->Info("Maximum texture image units: %d\n", maxTextures);

    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &m_capabilities.maxTextureSize);
    GetLogger()->Info("Maximum texture size: %d\n", m_capabilities.maxTextureSize);

    m_capabilities.multitexturingSupported = true;
    m_capabilities.maxTextures = maxTextures;

    m_currentTextures    = std::vector<Texture>           (maxTextures, Texture());
    m_texturesEnabled    = std::vector<bool>              (maxTextures, false);
    m_textureStageParams = std::vector<TextureStageParams>(maxTextures, TextureStageParams());

    m_capabilities.shadowMappingSupported = true;

    m_capabilities.framebufferSupported = true;
    glGetIntegerv(GL_MAX_RENDERBUFFER_SIZE, &m_capabilities.maxRenderbufferSize);
    GetLogger()->Info("Maximum renderbuffer size: %d\n", m_capabilities.maxRenderbufferSize);

    // Create shader program for normal rendering
    GLint shaders[2];
    char filename[64];

    // Autocolobot (2026-12-21): the look code the program is compiled with (look knobs "shadermax", default 2 = all
    // of it, and "lite" = lit per vertex, no shadow map code): a software renderer pays for every branch, taken or not.
    // (2026-12-23) The normal program is compiled as variants, one per look level and kind of surface in use
    // (AcVariantGet; knob "variants" 0 = one program for all, as before).
    {
        char defines[96];
        m_acShaderMax = static_cast<int>(LookGet("shadermax", 2.0f));
        snprintf(defines, sizeof(defines), "#define LOOK_MAX %d\n%s", m_acShaderMax,
                 LookGet("lite", 0.0f) > 0.5f ? "#define LOOK_LITE 1\n" : "");
        m_acDefines = defines;
        m_acVariantsOn = LookGet("variants", 1.0f) > 0.5f;
        GetLogger()->Info("Normal shader: look code up to level %d%s%s\n", m_acShaderMax,
                          LookGet("lite", 0.0f) > 0.5f ? ", lite (lit per vertex, no shadow map)" : "",
                          m_acVariantsOn ? ", one program per level and kind of surface" : ", one program");
        const char* const names[2] = { "shaders/gl33/vs_normal.glsl", "shaders/gl33/fs_normal.glsl" };
        for (int k = 0; k < 2; k++)
        {
            m_acNormalSource[k].clear();
            PHYSFS_file* file = PHYSFS_openRead(names[k]);
            if (file != nullptr)
            {
                const PHYSFS_sint64 fileLength = PHYSFS_fileLength(file);
                m_acNormalSource[k].resize(static_cast<size_t>(fileLength > 0 ? fileLength : 0));
                const PHYSFS_sint64 length = fileLength > 0 ? PHYSFS_read(file, &m_acNormalSource[k][0], 1, static_cast<PHYSFS_uint32>(fileLength)) : 0;
                m_acNormalSource[k].resize(static_cast<size_t>(length > 0 ? length : 0));
                PHYSFS_close(file);
            }
            if (m_acNormalSource[k].empty())
            {
                m_errorMessage = std::string("Missing file \"") + names[k] + "\"";
                GetLogger()->Error("Cound not create %s shader from file '%s'\n", k == 0 ? "vertex" : "fragment", names[k]);
                return false;
            }
        }
        m_acSlots.clear();
        m_acSlotIds.clear();
        m_acVariants.clear();
        m_acVariant = nullptr;
        m_acSlotEpoch = 1;
        m_lookUniforms.clear();
        m_acLookSlot = AcSlotId("uni_Look");
        {
            const GLfloat look[4] = { LookGet("look", 0.0f), 0.0f, 0.0f, 0.0f };
            AcSlotSet(m_acLookSlot, 4, look, sizeof(look));
        }
        int level = 0, kind = 0;
        AcVariantKey(level, kind);
        AcVariantWarm(level);       // every kind of the start level, before the first frame
        m_acVariant = AcVariantGet(level, kind);
        if (m_acVariant == nullptr)
        {
            m_errorMessage = GetLastShaderError();
            GetLogger()->Error("Cound not link shader program for normal rendering\n");
            return false;
        }
        m_normalProgram = m_acVariant->program;
    }

    // Create program for interface rendering
    strcpy(filename, "shaders/gl33/vs_interface.glsl");
    shaders[0] = LoadShader(GL_VERTEX_SHADER, filename);
    if (shaders[0] == 0)
    {
        m_errorMessage = GetLastShaderError();
        GetLogger()->Error("Cound not create vertex shader from file '%s'\n", filename);
        return false;
    }

    strcpy(filename, "shaders/gl33/fs_interface.glsl");
    shaders[1] = LoadShader(GL_FRAGMENT_SHADER, filename);
    if (shaders[1] == 0)
    {
        m_errorMessage = GetLastShaderError();
        GetLogger()->Error("Cound not create fragment shader from file '%s'\n", filename);
        return false;
    }

    m_interfaceProgram = LinkProgram(2, shaders);
    if (m_interfaceProgram == 0)
    {
        m_errorMessage = GetLastShaderError();
        GetLogger()->Error("Cound not link shader program for interface rendering\n");
        return false;
    }

    glDeleteShader(shaders[0]);
    glDeleteShader(shaders[1]);

    // Create program for shadow rendering
    strcpy(filename, "shaders/gl33/vs_shadow.glsl");
    shaders[0] = LoadShader(GL_VERTEX_SHADER, filename);
    if (shaders[0] == 0)
    {
        m_errorMessage = GetLastShaderError();
        GetLogger()->Error("Cound not create vertex shader from file '%s'\n", filename);
        return false;
    }

    strcpy(filename, "shaders/gl33/fs_shadow.glsl");
    shaders[1] = LoadShader(GL_FRAGMENT_SHADER, filename);
    if (shaders[1] == 0)
    {
        m_errorMessage = GetLastShaderError();
        GetLogger()->Error("Cound not create fragment shader from file '%s'\n", filename);
        return false;
    }

    m_shadowProgram = LinkProgram(2, shaders);
    if (m_shadowProgram == 0)
    {
        m_errorMessage = GetLastShaderError();
        GetLogger()->Error("Cound not link shader program for shadow rendering\n");
        return false;
    }

    glDeleteShader(shaders[0]);
    glDeleteShader(shaders[1]);

    // Obtain uniform locations
    // Obtain uniform locations for normal program
    // (2026-12-23: slot numbers, see AcSlot; the values go to a variant when it draws)

    {
        UniformLocations &uni = m_uniforms[0];

        uni.projectionMatrix = AcSlotId("uni_ProjectionMatrix");
        uni.viewMatrix = AcSlotId("uni_ViewMatrix");
        uni.modelMatrix = AcSlotId("uni_ModelNormal[0]");
        uni.normalMatrix = AcSlotId("uni_ModelNormal[1]");
        uni.shadowMatrix = AcSlotId("uni_ShadowMatrix");

        uni.primaryTexture = AcSlotId("uni_PrimaryTexture");
        uni.secondaryTexture = AcSlotId("uni_SecondaryTexture");
        uni.shadowTexture = AcSlotId("uni_ShadowTexture");

        uni.textureEnabled[0] = AcSlotId("uni_PrimaryTextureEnabled");
        uni.textureEnabled[1] = AcSlotId("uni_SecondaryTextureEnabled");
        uni.textureEnabled[2] = AcSlotId("uni_ShadowTextureEnabled");

        uni.fogEnabled = AcSlotId("uni_FogEnabled");
        uni.fogRange = AcSlotId("uni_FogRange");
        uni.fogColor = AcSlotId("uni_FogColor");

        uni.alphaTestEnabled = AcSlotId("uni_AlphaTestEnabled");
        uni.alphaReference = AcSlotId("uni_AlphaReference");

        uni.shadowColor = AcSlotId("uni_ShadowColor");

        uni.textureMixMode = AcSlotId("uni_TextureMixMode");
        uni.textureFactor = AcSlotId("uni_TextureFactor");
        uni.globalAmbient = AcSlotId("uni_GlobalAmbient");

        uni.lightCount = AcSlotId("uni_LightCount");

        uni.ambientColor = AcSlotId("uni_AmbientColor");
        uni.diffuseColor = AcSlotId("uni_DiffuseColor");
        uni.specularColor = AcSlotId("uni_SpecularColor");

        GLchar name[64];
        for (int i = 0; i < m_capabilities.maxLights; i++)
        {
            LightLocations &light = uni.lights[i];

            sprintf(name, "uni_Light[%d].Enabled", i);
            light.enabled = AcSlotId(name);

            sprintf(name, "uni_Light[%d].Position", i);
            light.position = AcSlotId(name);

            sprintf(name, "uni_Light[%d].Ambient", i);
            light.ambient = AcSlotId(name);

            sprintf(name, "uni_Light[%d].Diffuse", i);
            light.diffuse = AcSlotId(name);

            sprintf(name, "uni_Light[%d].Specular", i);
            light.specular = AcSlotId(name);

            sprintf(name, "uni_Light[%d].Attenuation", i);
            light.attenuation = AcSlotId(name);
        }

        // Set default uniform values
        Math::Matrix matrix;
        matrix.LoadIdentity();
        auto setI = [&](int slot, GLint v) { AcSlotSet(slot, 1, &v, sizeof(v)); };
        auto setF = [&](int slot, GLfloat v) { AcSlotSet(slot, 2, &v, sizeof(v)); };
        auto set4 = [&](int slot, GLfloat x, GLfloat y, GLfloat z, GLfloat w) { const GLfloat v[4] = { x, y, z, w }; AcSlotSet(slot, 4, v, sizeof(v)); };

        AcSlotSet(uni.projectionMatrix, 5, matrix.Array(), 16 * sizeof(GLfloat));
        AcSlotSet(uni.viewMatrix, 5, matrix.Array(), 16 * sizeof(GLfloat));
        {
            GLfloat both[32];
            memcpy(both, matrix.Array(), 16 * sizeof(GLfloat));
            memcpy(both + 16, matrix.Array(), 16 * sizeof(GLfloat));
            AcSlotSet(uni.modelMatrix, 7, both, sizeof(both));
        }
        AcSlotSet(uni.shadowMatrix, 5, matrix.Array(), 16 * sizeof(GLfloat));

        setI(uni.primaryTexture, 0);
        setI(uni.secondaryTexture, 1);
        setI(uni.shadowTexture, 2);

        setI(uni.textureEnabled[0], 0);
        setI(uni.textureEnabled[1], 0);
        setI(uni.textureEnabled[2], 0);

        set4(uni.ambientColor, 0.4f, 0.4f, 0.4f, 1.0f);
        set4(uni.diffuseColor, 0.8f, 0.8f, 0.8f, 1.0f);
        set4(uni.specularColor, 0.3f, 0.3f, 0.3f, 1.0f);

        setI(uni.fogEnabled, 0);
        { const GLfloat v[2] = { 100.0f, 200.0f }; AcSlotSet(uni.fogRange, 3, v, sizeof(v)); }
        set4(uni.fogColor, 0.8f, 0.8f, 0.8f, 1.0f);

        setF(uni.shadowColor, 0.5f);

        setI(uni.textureMixMode, 0);
        set4(uni.textureFactor, 1.0f, 1.0f, 1.0f, 1.0f);
        AcSlotSet(uni.globalAmbient, 4, m_globalAmbient.Array(), 4 * sizeof(GLfloat));

        setI(uni.alphaTestEnabled, 0);
        setF(uni.alphaReference, 0.5f);

        setI(uni.lightCount, 0);
    }

    // Obtain uniform locations for interface program
    glUseProgram(m_interfaceProgram);

    {
        UniformLocations &uni = m_uniforms[1];

        uni.projectionMatrix = glGetUniformLocation(m_interfaceProgram, "uni_ProjectionMatrix");
        uni.viewMatrix = glGetUniformLocation(m_interfaceProgram, "uni_ViewMatrix");
        uni.modelMatrix = glGetUniformLocation(m_interfaceProgram, "uni_ModelMatrix");

        uni.primaryTexture = glGetUniformLocation(m_interfaceProgram, "uni_Texture");

        uni.textureEnabled[0] = glGetUniformLocation(m_interfaceProgram, "uni_TextureEnabled");
        uni.textureEnabled[1] = -1;
        uni.textureEnabled[2] = -1;

        // Set default uniform values
        Math::Matrix matrix;
        matrix.LoadIdentity();

        glUniformMatrix4fv(uni.projectionMatrix, 1, GL_FALSE, matrix.Array());
        glUniformMatrix4fv(uni.viewMatrix, 1, GL_FALSE, matrix.Array());
        glUniformMatrix4fv(uni.modelMatrix, 1, GL_FALSE, matrix.Array());

        glUniform1i(uni.primaryTexture, 0);

        glUniform1i(uni.textureEnabled[0], 0);
    }

    // Obtain uniform locations for shadow program
    glUseProgram(m_shadowProgram);

    {
        UniformLocations &uni = m_uniforms[2];

        uni.projectionMatrix = glGetUniformLocation(m_shadowProgram, "uni_ProjectionMatrix");
        uni.viewMatrix = glGetUniformLocation(m_shadowProgram, "uni_ViewMatrix");
        uni.modelMatrix = glGetUniformLocation(m_shadowProgram, "uni_ModelMatrix");

        uni.primaryTexture = glGetUniformLocation(m_shadowProgram, "uni_Texture");

        uni.textureEnabled[0] = glGetUniformLocation(m_shadowProgram, "uni_TextureEnabled");
        uni.textureEnabled[1] = -1;
        uni.textureEnabled[2] = -1;

        uni.alphaTestEnabled = glGetUniformLocation(m_shadowProgram, "uni_AlphaTestEnabled");
        uni.alphaReference = glGetUniformLocation(m_shadowProgram, "uni_AlphaReference");

        // Set default uniform values
        Math::Matrix matrix;
        matrix.LoadIdentity();

        glUniformMatrix4fv(uni.projectionMatrix, 1, GL_FALSE, matrix.Array());
        glUniformMatrix4fv(uni.viewMatrix, 1, GL_FALSE, matrix.Array());
        glUniformMatrix4fv(uni.modelMatrix, 1, GL_FALSE, matrix.Array());

        glUniform1i(uni.primaryTexture, 0);

        glUniform1i(uni.textureEnabled[0], 0);

        glUniform1i(uni.alphaTestEnabled, 0);
        glUniform1f(uni.alphaReference, 1.0f);
    }

    SetRenderMode(RENDER_MODE_NORMAL);

    // create default framebuffer object
    FramebufferParams framebufferParams;

    framebufferParams.width = m_config.size.x;
    framebufferParams.height = m_config.size.y;
    framebufferParams.depth = m_config.depthSize;

    m_framebuffers["default"] = MakeUnique<CDefaultFramebuffer>(framebufferParams);

    GetLogger()->Info("CDevice created successfully\n");

    return true;
}

void CGL33Device::Destroy()
{
    // delete shader program
    glUseProgram(0);
    for (auto& v : m_acVariants)
    {
        if (v.second->program != 0) glDeleteProgram(v.second->program);
        for (GLuint sh : v.second->shaders) if (sh != 0) glDeleteShader(sh);
    }
    m_acVariants.clear();
    m_acVariant = nullptr;
    m_normalProgram = 0;
    glDeleteProgram(m_interfaceProgram);
    glDeleteProgram(m_shadowProgram);

    // delete framebuffers
    for (auto& framebuffer : m_framebuffers)
        framebuffer.second->Destroy();

    m_framebuffers.clear();

    // Delete the remaining textures
    // Should not be strictly necessary, but just in case
    DestroyAllTextures();

    // delete dynamic buffer
    for (DynamicBuffer& buffer : m_acDynamic)
    {
        if (buffer.vao != 0) glDeleteVertexArrays(1, &buffer.vao);
        if (buffer.vbo != 0) glDeleteBuffers(1, &buffer.vbo);
        buffer = DynamicBuffer();
    }
    m_currentVAO = 0;
    m_currentVBO = 0;
    for (auto& cache : m_acUniforms) cache.clear();
    m_acTexWrap.clear();
    m_acAttrColorKnown = false;

    m_lights.clear();
    m_lightsEnabled.clear();

    m_currentTextures.clear();
    m_texturesEnabled.clear();
    m_textureStageParams.clear();
}

void CGL33Device::ConfigChanged(const DeviceConfig& newConfig)
{
    m_config = newConfig;

    // Reset state
    m_lighting = false;

    glViewport(0, 0, m_config.size.x, m_config.size.y);

    // create default framebuffer object
    FramebufferParams framebufferParams;

    framebufferParams.width = m_config.size.x;
    framebufferParams.height = m_config.size.y;
    framebufferParams.depth = m_config.depthSize;

    m_framebuffers["default"] = MakeUnique<CDefaultFramebuffer>(framebufferParams);
}

void CGL33Device::BeginScene()
{
    Clear();

    AcUniformMatrix4fv(m_uni->projectionMatrix, 1, GL_FALSE, m_projectionMat.Array());
    AcUniformMatrix4fv(m_uni->viewMatrix, 1, GL_FALSE, m_viewMat.Array());
    m_acWorldDirty = true;      // Autocolobot perf: original: the model matrix sent here
}

void CGL33Device::EndScene()
{
#ifdef DEV_BUILD
    CheckGLErrors();
#endif
}

void CGL33Device::Clear()
{
    if (!m_acBatch.empty()) AcBatchFlush();
    AcDepthMask(true);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

void CGL33Device::SetRenderMode(RenderMode mode)
{
    // Autocolobot perf: what is held back or unsent belongs to the program in use until now
    if (!m_acBatch.empty()) AcBatchFlush();
    if (m_uni != nullptr) AcApplyDeferred();

    switch (mode)
    {
    case RENDER_MODE_NORMAL:
        m_mode = 0;
        AcUseNormal();
        break;
    case RENDER_MODE_INTERFACE:
        glUseProgram(m_interfaceProgram);
        m_mode = 1;
        break;
    case RENDER_MODE_SHADOW:
        glUseProgram(m_shadowProgram);
        m_mode = 2;
        break;
    default:
        assert(false);
        return;
    }

    m_uni = &m_uniforms[m_mode];

    UpdateTextureState(0);
    UpdateTextureState(1);
    UpdateTextureState(2);
    UpdateTextureMix();  // Autocolobot (#741)
    AcUniform4fv(m_uni->globalAmbient, 1, m_globalAmbient.Array());  // Autocolobot
}

void CGL33Device::SetTransform(TransformType type, const Math::Matrix &matrix)
{
    if      (type == TRANSFORM_WORLD)
    {
        m_worldMat = matrix;

        m_modelviewMat = Math::MultiplyMatrices(m_viewMat, m_worldMat);
        m_combinedMatrixOutdated = true;

        // Autocolobot perf: the two uniforms (model and normal matrix) are sent by the next draw that needs them
        // (AcApplyDeferred). Original: sent here, also for every quad that now goes into the batch.
        m_acWorldDirty = true;
    }
    else if (type == TRANSFORM_VIEW)
    {
        Math::Matrix scale;
        scale.Set(3, 3, -1.0f);
        m_viewMat = Math::MultiplyMatrices(scale, matrix);

        m_modelviewMat = Math::MultiplyMatrices(m_viewMat, m_worldMat);
        m_combinedMatrixOutdated = true;

        AcUniformMatrix4fv(m_uni->viewMatrix, 1, GL_FALSE, m_viewMat.Array());
    }
    else if (type == TRANSFORM_PROJECTION)
    {
        m_projectionMat = matrix;
        m_combinedMatrixOutdated = true;

        AcUniformMatrix4fv(m_uni->projectionMatrix, 1, GL_FALSE, m_projectionMat.Array());
    }
    else if (type == TRANSFORM_SHADOW)
    {
        Math::Matrix temp = matrix;
        AcUniformMatrix4fv(m_uni->shadowMatrix, 1, GL_FALSE, temp.Array());
    }
    else
    {
        assert(false);
    }
}

void CGL33Device::SetMaterial(const Material &material)
{
    m_material = material;

    AcUniform4fv(m_uni->ambientColor, 1, m_material.ambient.Array());
    AcUniform4fv(m_uni->diffuseColor, 1, m_material.diffuse.Array());
    AcUniform4fv(m_uni->specularColor, 1, m_material.specular.Array());
}

int CGL33Device::GetMaxLightCount()
{
    return m_capabilities.maxLights;
}

void CGL33Device::SetLight(int index, const Light &light)
{
    assert(index >= 0);
    assert(index < static_cast<int>( m_lights.size() ));

    m_lights[index] = light;

    m_updateLights = true;
}

void CGL33Device::SetLightEnabled(int index, bool enabled)
{
    assert(index >= 0);
    assert(index < static_cast<int>( m_lights.size() ));

    m_lightsEnabled[index] = enabled;

    m_updateLights = true;
}

/** If image is invalid, returns invalid texture.
    Otherwise, returns pointer to new Texture struct.
    This struct must not be deleted in other way than through DeleteTexture() */
Texture CGL33Device::CreateTexture(CImage *image, const TextureCreateParams &params)
{
    ImageData *data = image->GetData();
    if (data == nullptr)
    {
        GetLogger()->Error("Invalid texture data\n");
        return Texture(); // invalid texture
    }

    Math::IntPoint originalSize = image->GetSize();

    if (params.padToNearestPowerOfTwo)
        image->PadToNearestPowerOfTwo();

    Texture tex = CreateTexture(data, params);
    tex.originalSize = originalSize;

    return tex;
}

Texture CGL33Device::CreateTexture(ImageData *data, const TextureCreateParams &params)
{
    Texture result;

    result.size.x = data->surface->w;
    result.size.y = data->surface->h;

    result.originalSize = result.size;

    glGenTextures(1, &result.id);

    BindTexture(m_freeTexture, result.id);

    // Set texture parameters
    GLint minF = GL_NEAREST, magF = GL_NEAREST;
    int mipmapLevel = 1;

    switch (params.filter)
    {
    case TEX_FILTER_NEAREST:
        minF = GL_NEAREST;
        magF = GL_NEAREST;
        break;
    case TEX_FILTER_BILINEAR:
        minF = GL_LINEAR;
        magF = GL_LINEAR;
        break;
    case TEX_FILTER_TRILINEAR:
        minF = GL_LINEAR_MIPMAP_LINEAR;
        magF = GL_LINEAR;
        mipmapLevel = CEngine::GetInstance().GetTextureMipmapLevel();
        break;
    }

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, minF);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, magF);

    // Set mipmap level and automatic mipmap generation if neccesary
    if (params.mipmap)
    {
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_BASE_LEVEL, 0);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, mipmapLevel - 1);
    }
    else
    {
        // Has to be set to 0 because no mipmaps are generated
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_BASE_LEVEL, 0);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
    }

    // Set anisotropy level if available
    if (m_capabilities.anisotropySupported)
    {
        float level = Math::Min(m_capabilities.maxAnisotropy, CEngine::GetInstance().GetTextureAnisotropyLevel());

        glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, level);
    }

    PreparedTextureData texData = PrepareTextureData(data, params.format);
    result.alpha = texData.alpha;

    glPixelStorei(GL_UNPACK_ROW_LENGTH, texData.actualSurface->pitch / texData.actualSurface->format->BytesPerPixel);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, texData.actualSurface->w, texData.actualSurface->h,
                 0, texData.sourceFormat, GL_UNSIGNED_BYTE, texData.actualSurface->pixels);

    if (params.mipmap)
        glGenerateMipmap(GL_TEXTURE_2D);

    SDL_FreeSurface(texData.convertedSurface);

    m_allTextures.insert(result);

    return result;
}

Texture CGL33Device::CreateDepthTexture(int width, int height, int depth)
{
    Texture result;

    result.alpha = false;
    result.size.x = width;
    result.size.y = height;

    glGenTextures(1, &result.id);

    BindTexture(m_freeTexture, result.id);

    GLuint format = GL_DEPTH_COMPONENT;

    switch (depth)
    {
    case 16:
        format = GL_DEPTH_COMPONENT16;
        break;
    case 24:
        format = GL_DEPTH_COMPONENT24;
        break;
    case 32:
#ifdef __EMSCRIPTEN__
        format = GL_DEPTH_COMPONENT24; // Autocolobot web: no DEPTH_COMPONENT32 in WebGL 2. Original: 32.
#else
        format = GL_DEPTH_COMPONENT32;
#endif
        break;
    }

#ifdef __EMSCRIPTEN__
    // Autocolobot web: WebGL 2 needs a sized depth format with GL_UNSIGNED_INT data (GL_INT and
    // unsized GL_DEPTH_COMPONENT are INVALID_OPERATION). Original: format as chosen, GL_INT.
    if (format == GL_DEPTH_COMPONENT) format = GL_DEPTH_COMPONENT24;
    glTexImage2D(GL_TEXTURE_2D, 0, format, width, height, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
#else
    glTexImage2D(GL_TEXTURE_2D, 0, format, width, height, 0, GL_DEPTH_COMPONENT, GL_INT, nullptr);
#endif
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
#ifdef __EMSCRIPTEN__
    // Autocolobot web: no CLAMP_TO_BORDER / border colour in WebGL 2 (see CGLFramebuffer::Create).
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
#else
    float color[] = { 1.0f, 1.0f, 1.0f, 1.0f };

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
    glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, color);
#endif

    return result;
}

void CGL33Device::UpdateTexture(const Texture& texture, Math::IntPoint offset, ImageData* data, TexImgFormat format)
{
    if (texture.id == 0) return;

    BindTexture(m_freeTexture, texture.id);

    PreparedTextureData texData = PrepareTextureData(data, format);

    glPixelStorei(GL_UNPACK_ROW_LENGTH, texData.actualSurface->pitch / texData.actualSurface->format->BytesPerPixel);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

    glTexSubImage2D(GL_TEXTURE_2D, 0, offset.x, offset.y, texData.actualSurface->w, texData.actualSurface->h,
                    texData.sourceFormat, GL_UNSIGNED_BYTE, texData.actualSurface->pixels);

    SDL_FreeSurface(texData.convertedSurface);
}

void CGL33Device::DestroyTexture(const Texture &texture)
{
    // Unbind the texture if in use anywhere
    for (int index = 0; index < static_cast<int>( m_currentTextures.size() ); ++index)
    {
        if (m_currentTextures[index] == texture)
            SetTexture(index, Texture()); // set to invalid texture
    }

    auto it = m_allTextures.find(texture);
    if (it != m_allTextures.end())
    {
        m_acTexWrap.clear();
        glDeleteTextures(1, &texture.id);
        m_allTextures.erase(it);
    }
}

void CGL33Device::DestroyAllTextures()
{
    // Unbind all texture stages
    for (int index = 0; index < static_cast<int>( m_currentTextures.size() ); ++index)
        SetTexture(index, Texture());

    for (auto it = m_allTextures.begin(); it != m_allTextures.end(); ++it)
        glDeleteTextures(1, &(*it).id);

    m_allTextures.clear();
    m_acTexWrap.clear();
}

int CGL33Device::GetMaxTextureStageCount()
{
    return m_currentTextures.size();
}

/**
  If \a texture is invalid, unbinds the given texture.
  If valid, binds the texture and enables the given texture stage.
  The setting is remembered, even if texturing is disabled at the moment. */
void CGL33Device::SetTexture(int index, const Texture &texture)
{
    assert(index >= 0 && index < static_cast<int>( m_currentTextures.size() ));

    if (m_currentTextures[index].id == texture.id)
        return;

    BindTexture(index, texture.id);

    m_currentTextures[index] = texture; // remember the new value

    // Params need to be updated for the new bound texture
    UpdateTextureParams(index);
    UpdateTextureState(index);
}

void CGL33Device::SetTexture(int index, unsigned int textureId)
{
    assert(index >= 0 && index < static_cast<int>( m_currentTextures.size() ));

    if (m_currentTextures[index].id == textureId)
        return; // nothing to do

    BindTexture(index, textureId);

    m_currentTextures[index].id = textureId;

    // Params need to be updated for the new bound texture
    UpdateTextureParams(index);
    UpdateTextureState(index);
}

void CGL33Device::SetTextureEnabled(int index, bool enabled)
{
    assert(index >= 0 && index < static_cast<int>( m_currentTextures.size() ));

    if (m_texturesEnabled[index] == enabled)
        return;

    m_texturesEnabled[index] = enabled;

    UpdateTextureState(index);
}

/**
  Sets the texture parameters for the given texture stage.
  If the given texture was not set (bound) yet, nothing happens.
  The settings are remembered, even if texturing is disabled at the moment. */
void CGL33Device::SetTextureStageParams(int index, const TextureStageParams &params)
{
    assert(index >= 0 && index < static_cast<int>( m_currentTextures.size() ));

    // Remember the settings
    m_textureStageParams[index] = params;

    UpdateTextureParams(index);

    if (index == 0) UpdateTextureMix();  // Autocolobot (#741)
}

// Autocolobot (#741, particles don't fade out on gl21/gl33): the engine fades particles through the
// texture factor of stage 0 (ENG_RSTATE_TTEXTURE_BLACK: texture x factor, ENG_RSTATE_TTEXTURE_WHITE:
// texture + factor, with factor = intensity or 1 - intensity), which only the fixed-function gl14
// device applied. Pass those two operations to the normal shader; every other combination keeps the
// shader's usual vertex colour x texture. The location is -1 (a no-op) in the other two programs.
void CGL33Device::UpdateTextureMix()
{
    const TextureStageParams &params = m_textureStageParams[0];
    int mode = 0;
    if (params.colorArg1 == TEX_MIX_ARG_TEXTURE && params.colorArg2 == TEX_MIX_ARG_FACTOR)
    {
        if (params.colorOperation == TEX_MIX_OPER_MODULATE) mode = 1;
        else if (params.colorOperation == TEX_MIX_OPER_ADD) mode = 2;
    }
    (void)mode;
    m_acMixDirty = true;    // Autocolobot perf: sent by the next draw that needs it (AcApplyDeferred)
}

namespace
{
// The texture mix of stage 0 as the shader knows it: 0 vertex colour x texture, 1 texture x factor, 2 texture + factor
int AcTextureMixMode(const TextureStageParams& params)
{
    if (params.colorArg1 == TEX_MIX_ARG_TEXTURE && params.colorArg2 == TEX_MIX_ARG_FACTOR)
    {
        if (params.colorOperation == TEX_MIX_OPER_MODULATE) return 1;
        if (params.colorOperation == TEX_MIX_OPER_ADD) return 2;
    }
    return 0;
}
} // namespace

// Autocolobot perf: what SetTransform(TRANSFORM_WORLD) and the texture mix left unsent, into the program's uniforms
void CGL33Device::AcApplyDeferred()
{
    if (m_uni == nullptr) return;
    if (m_acWorldDirty)
    {
        m_acWorldDirty = false;
        // normal transform
        Math::Matrix normalMat = m_worldMat;

        if (fabs(normalMat.Det()) > 1e-6)
            normalMat = normalMat.Inverse();

        AcWorldUniforms(m_worldMat, Math::Transpose(normalMat));
    }
    if (m_acMixDirty)
    {
        m_acMixDirty = false;
        const TextureStageParams &params = m_textureStageParams[0];
        AcUniform1i(m_uni->textureMixMode, AcTextureMixMode(params));
        AcUniform4fv(m_uni->textureFactor, 1, params.factor.Array());
    }
}

// Before a draw that is not held back: the batch first (order matters under blending), then the state left unsent
void CGL33Device::AcBeforeDraw()
{
    if (!m_acBatch.empty()) AcBatchFlush();
    if (m_updateLights) UpdateLights();
    AcApplyDeferred();
    if (m_mode == 0) AcVariantSync();
}

// Autocolobot perf (round 3, phones): the batch. Particles, shot tracers, smoke and blast sprites were one draw
// call each: a quad with its own world matrix (two matrix uniforms), its own fade (the texture factor, another
// uniform), a buffer upload and a draw, ~260 times per frame in a firefight and a quarter of the frame's CPU time.
// Between AcBatchBegin and AcBatchEnd such a quad is held back instead: its corners are moved to world space here,
// its fade goes into its vertex colour (the shader's mix modes 3 and 4 read the factor from there), and the quads
// are drawn together as triangles, in the order they came. Anything that changes what a draw depends on (a uniform
// that really changes, a render state, a texture, another draw) draws the held quads first.
void CGL33Device::AcBatchBegin()
{
    m_acBatchOn = m_acBatchAllowed;
}

void CGL33Device::AcBatchEnd()
{
    if (!m_acBatch.empty()) AcBatchFlush();
    m_acBatchOn = false;
}

bool CGL33Device::AcBatchQuad(const Vertex* vertices, const Color& color)
{
    if (!m_acBatchOn || m_mode != 0 || m_lighting) return false;
    if (m_updateLights)
    {
        if (!m_acBatch.empty()) AcBatchFlush();
        UpdateLights();
    }
    const TextureStageParams &params = m_textureStageParams[0];
    const int mix = AcTextureMixMode(params);
    if (!m_acBatch.empty() && mix != m_acBatchMix) AcBatchFlush();
    m_acBatchMix = mix;

    AcBatchVertex q[4];
    for (int i = 0; i < 4; i++)
    {
        const Math::Vector p = Math::MatrixVectorMultiply(m_worldMat, vertices[i].coord);
        q[i].x = p.x; q[i].y = p.y; q[i].z = p.z;
        if (mix == 0) { q[i].r = color.r; q[i].g = color.g; q[i].b = color.b; }
        else          { q[i].r = params.factor.r; q[i].g = params.factor.g; q[i].b = params.factor.b; }
        q[i].a = color.a;
        q[i].u = vertices[i].texCoord.x; q[i].v = vertices[i].texCoord.y;
    }
    // the strip 0 1 2 3 as the triangles 0 1 2 and 2 1 3 (the same winding)
    static const int ORDER[6] = { 0, 1, 2, 2, 1, 3 };
    for (int k : ORDER) m_acBatch.push_back(q[k]);
    if (m_acBatch.size() >= 6 * 1024) AcBatchFlush();
    return true;
}

void CGL33Device::AcBatchFlush()
{
    if (m_acBatch.empty()) return;
    m_acBatchOut.clear();
    m_acBatchOut.swap(m_acBatch);       // empty first: the uniforms set below must not come back here

    Math::Matrix identity;
    identity.LoadIdentity();
    AcWorldUniforms(identity, identity);
    AcUniform1i(m_uni->textureMixMode, m_acBatchMix == 0 ? 0 : m_acBatchMix + 2);
    m_acWorldDirty = true;
    m_acMixDirty = true;

    if (m_acBatchVao == 0)
    {
        glGenVertexArrays(1, &m_acBatchVao);
        glGenBuffers(1, &m_acBatchVbo);
        BindVAO(m_acBatchVao);
        BindVBO(m_acBatchVbo);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(AcBatchVertex), reinterpret_cast<void*>(offsetof(AcBatchVertex, x)));
        glDisableVertexAttribArray(1);
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(AcBatchVertex), reinterpret_cast<void*>(offsetof(AcBatchVertex, r)));
        glEnableVertexAttribArray(3);
        glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, sizeof(AcBatchVertex), reinterpret_cast<void*>(offsetof(AcBatchVertex, u)));
        glDisableVertexAttribArray(4);
    }
    BindVAO(m_acBatchVao);
    BindVBO(m_acBatchVbo);
    glBufferData(GL_ARRAY_BUFFER, m_acBatchOut.size() * sizeof(AcBatchVertex), m_acBatchOut.data(), GL_STREAM_DRAW);
    if (m_mode == 0) AcVariantSync();
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(m_acBatchOut.size()));
}

void CGL33Device::UpdateTextureParams(int index)
{
    assert(index >= 0 && index < static_cast<int>( m_currentTextures.size() ));

    // Don't actually do anything if texture not set
    if (! m_currentTextures[index].Valid())
        return;

    const TextureStageParams &params = m_textureStageParams[index];

    AcTextureWrap(index, params.wrapS, params.wrapT);
}

void CGL33Device::SetTextureStageWrap(int index, TexWrapMode wrapS, TexWrapMode wrapT)
{
    assert(index >= 0 && index < static_cast<int>( m_currentTextures.size() ));

    // Remember the settings
    m_textureStageParams[index].wrapS = wrapS;
    m_textureStageParams[index].wrapT = wrapT;

    // Don't actually do anything if texture not set
    if (! m_currentTextures[index].Valid())
        return;

    AcTextureWrap(index, wrapS, wrapT);
}

namespace
{
template <typename Vertex> void SetVertexAttributes();

template <> void SetVertexAttributes<Vertex>()
{
    // Vertex coordinate
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, coord)));

    // Normal
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, normal)));

    // Color
    glDisableVertexAttribArray(2);
    glVertexAttrib4f(2, 1.0f, 1.0f, 1.0f, 1.0f);

    // Texture coordinate 0
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, texCoord)));

    // Texture coordinate 1
    glDisableVertexAttribArray(4);
    glVertexAttrib2f(4, 0.0f, 0.0f);
}

template <> void SetVertexAttributes<VertexTex2>()
{
    // Vertex coordinate
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(VertexTex2), reinterpret_cast<void*>(offsetof(VertexTex2, coord)));

    // Normal
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(VertexTex2), reinterpret_cast<void*>(offsetof(VertexTex2, normal)));

    // Color
    glDisableVertexAttribArray(2);
    glVertexAttrib4f(2, 1.0f, 1.0f, 1.0f, 1.0f);

    // Texture coordinate 0
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, sizeof(VertexTex2), reinterpret_cast<void*>(offsetof(VertexTex2, texCoord)));

    // Texture coordinate 1
    glEnableVertexAttribArray(4);
    glVertexAttribPointer(4, 2, GL_FLOAT, GL_FALSE, sizeof(VertexTex2), reinterpret_cast<void*>(offsetof(VertexTex2, texCoord2)));
}

template <> void SetVertexAttributes<VertexCol>()
{
    // Vertex coordinate
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(VertexCol), reinterpret_cast<void*>(offsetof(VertexCol, coord)));

    // Normal
    glDisableVertexAttribArray(1);
    glVertexAttrib3f(1, 0.0f, 0.0f, 1.0f);

    // Color
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(VertexCol), reinterpret_cast<void*>(offsetof(VertexCol, color)));

    // Texture coordinate 0
    glDisableVertexAttribArray(3);
    glVertexAttrib2f(3, 0.0f, 0.0f);

    // Texture coordinate 1
    glDisableVertexAttribArray(4);
    glVertexAttrib2f(4, 0.0f, 0.0f);
}
} // namespace

// Autocolobot perf (round 3, phones). Every WebGL call crosses from wasm to JavaScript to the browser's GPU process, and
// on a phone each crossing is expensive; the engine set the same state over and over (13,800 calls for 750 draws per
// frame in the duel's firefight). The helpers below drop the calls that change nothing. They mirror what this device
// last sent; gl33post.cpp puts the same state back after its passes, so the mirrors stay true.

// A uniform of one of the three programs: true (and remembered) when the value differs from the one last sent.
bool CGL33Device::AcUniformChanged(int mode, GLint location, const void* data, unsigned int bytes, unsigned char tag)
{
    if (location < 0) return false;     // not in this program: glUniform* would ignore it
    std::vector<AcUniformValue>& cache = m_acUniforms[mode];
    if (location >= static_cast<GLint>(cache.size()))
    {
        if (location >= 4096) return true;      // not cached
        cache.resize(location + 1);
    }
    if (cache[location].tag == tag && memcmp(cache[location].data, data, bytes) == 0) return false;
    if (!m_acBatch.empty()) AcBatchFlush();     // the quads held back were meant for the old value
    AcUniformValue& u = cache[location];
    u.tag = tag;
    memcpy(u.data, data, bytes);
    return true;
}

void CGL33Device::AcUniform1i(GLint location, GLint value)
{
    if (m_mode == 0) { AcSlotSet(location, 1, &value, sizeof(value)); return; }
    if (AcUniformChanged(m_mode, location, &value, sizeof(value), 1)) glUniform1i(location, value);
}

void CGL33Device::AcUniform1f(GLint location, GLfloat value)
{
    if (m_mode == 0) { AcSlotSet(location, 2, &value, sizeof(value)); return; }
    if (AcUniformChanged(m_mode, location, &value, sizeof(value), 2)) glUniform1f(location, value);
}

void CGL33Device::AcUniform2f(GLint location, GLfloat x, GLfloat y)
{
    const GLfloat v[2] = { x, y };
    if (m_mode == 0) { AcSlotSet(location, 3, v, sizeof(v)); return; }
    if (AcUniformChanged(m_mode, location, v, sizeof(v), 3)) glUniform2f(location, x, y);
}

void CGL33Device::AcUniform4f(GLint location, GLfloat x, GLfloat y, GLfloat z, GLfloat w)
{
    const GLfloat v[4] = { x, y, z, w };
    if (m_mode == 0) { AcSlotSet(location, 4, v, sizeof(v)); return; }
    if (AcUniformChanged(m_mode, location, v, sizeof(v), 4)) glUniform4f(location, x, y, z, w);
}

void CGL33Device::AcUniform4fv(GLint location, GLsizei count, const GLfloat* value)
{
    assert(count == 1);
    if (m_mode == 0) { AcSlotSet(location, 4, value, 4 * sizeof(GLfloat)); return; }
    if (AcUniformChanged(m_mode, location, value, 4 * sizeof(GLfloat), 4)) glUniform4fv(location, count, value);
}

void CGL33Device::AcUniformMatrix4fv(GLint location, GLsizei count, GLboolean transpose, const GLfloat* value)
{
    assert(count == 1);
    if (m_mode == 0) { assert(!transpose); AcSlotSet(location, 5, value, 16 * sizeof(GLfloat)); return; }
    if (AcUniformChanged(m_mode, location, value, 16 * sizeof(GLfloat), transpose ? 6 : 5))
        glUniformMatrix4fv(location, count, transpose, value);
}

// The model matrix and the matrix for normals (as the shader wants it: already transposed). In the normal program
// the two are one array of two, set by one call: they change together, for every part of every object.
void CGL33Device::AcWorldUniforms(const Math::Matrix& model, const Math::Matrix& normal)
{
    Math::Matrix m = model, n = normal;
    if (m_mode == 0)
    {
        GLfloat both[32];
        memcpy(both, m.Array(), 16 * sizeof(GLfloat));
        memcpy(both + 16, n.Array(), 16 * sizeof(GLfloat));
        AcSlotSet(m_uni->modelMatrix, 7, both, sizeof(both));
        return;
    }
    if (m_uni->normalMatrix < 0)
    {
        AcUniformMatrix4fv(m_uni->modelMatrix, 1, GL_FALSE, m.Array());
        return;
    }
    bool changed = AcUniformChanged(m_mode, m_uni->modelMatrix, m.Array(), 16 * sizeof(GLfloat), 5);
    if (AcUniformChanged(m_mode, m_uni->normalMatrix, n.Array(), 16 * sizeof(GLfloat), 5)) changed = true;
    if (!changed) return;
    GLfloat both[32];
    memcpy(both, m.Array(), 16 * sizeof(GLfloat));
    memcpy(both + 16, n.Array(), 16 * sizeof(GLfloat));
    glUniformMatrix4fv(m_uni->modelMatrix, 2, GL_FALSE, both);
}

void CGL33Device::AcActiveTexture(GLenum unit)
{
    if (m_acActiveTexture == unit) return;
    m_acActiveTexture = unit;
    glActiveTexture(unit);
}

void CGL33Device::AcDepthMask(bool enabled)
{
    if (m_acDepthMask == enabled) return;
    if (!m_acBatch.empty()) AcBatchFlush();
    m_acDepthMask = enabled;
    glDepthMask(enabled ? GL_TRUE : GL_FALSE);
}

// The wrap modes of the texture bound to a stage. They belong to the texture, so they are sent only when they differ
// from what that texture was last given (the engine sets them again for every object it draws).
void CGL33Device::AcTextureWrap(int index, TexWrapMode wrapS, TexWrapMode wrapT)
{
    unsigned int wanted = 0x10000u | (static_cast<unsigned int>(wrapS) << 8) | static_cast<unsigned int>(wrapT);
    unsigned int& current = m_acTexWrap[m_currentTextures[index].id];
    if (current == wanted) return;
    if (!m_acBatch.empty()) AcBatchFlush();
    current = wanted;

    AcActiveTexture(GL_TEXTURE0 + index);

    if      (wrapS == TEX_WRAP_CLAMP)
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    else if (wrapS == TEX_WRAP_CLAMP_TO_BORDER)
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, WRAP_CLAMP_TO_BORDER);
    else if (wrapS == TEX_WRAP_REPEAT)
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    else  assert(false);

    if      (wrapT == TEX_WRAP_CLAMP)
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    else if (wrapT == TEX_WRAP_CLAMP_TO_BORDER)
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, WRAP_CLAMP_TO_BORDER);
    else if (wrapT == TEX_WRAP_REPEAT)
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    else  assert(false);
}

// The colour of vertices that carry none (a constant vertex attribute, shared by every vertex array).
void CGL33Device::AcAttrColor(const Color& color)
{
    if (m_acAttrColorKnown && memcmp(&m_acAttrColor, &color, sizeof(Color)) == 0) return;
    m_acAttrColorKnown = true;
    m_acAttrColor = color;
    glVertexAttrib4fv(2, m_acAttrColor.Array());
}

// Vertices drawn straight from memory (DrawPrimitive*: particles, shadow spots, water, the interface).
// Original: one 4 MB stream buffer for every vertex type; each draw wrote its vertices at the next free offset
// (glBufferSubData; glMapBufferRange where it exists) and pointed the five attributes there, 12-14 calls per draw.
// Worse, on a phone's tile-based GPU a write to a buffer that draws of the same frame still read from makes the driver
// copy the buffer or close the render pass (ANGLE on Vulkan), ~390 times per frame here.
// Now: one small buffer and one vertex array per vertex type, with the attributes set up once. A draw replaces the
// buffer's whole content (the driver hands out fresh storage, nothing waits or is copied) and draws: 2 calls.
template <typename Vertex>
void CGL33Device::AcDynamicUpload(const Vertex* vertices, int vertexCount)
{
    DynamicBuffer& buffer = m_acDynamic[static_cast<int>(Vertex::VERTEX_TYPE) % 3];

    if (buffer.vao == 0)
    {
        glGenVertexArrays(1, &buffer.vao);
        glGenBuffers(1, &buffer.vbo);
        BindVAO(buffer.vao);
        BindVBO(buffer.vbo);
        SetVertexAttributes<Vertex>();
        m_acAttrColorKnown = false;
    }

    BindVAO(buffer.vao);
    BindVBO(buffer.vbo);
    glBufferData(GL_ARRAY_BUFFER, vertexCount * sizeof(Vertex), vertices, GL_STREAM_DRAW);
}

void CGL33Device::DrawPrimitive(PrimitiveType type, const Vertex *vertices, int vertexCount, Color color)
{
    if (type == PRIMITIVE_TRIANGLE_STRIP && vertexCount == 4 && AcBatchQuad(vertices, color)) return;
    AcBeforeDraw();

    AcDynamicUpload<Vertex>(vertices, vertexCount);
    AcAttrColor(color);

    glDrawArrays(TranslateGfxPrimitive(type), 0, vertexCount);
}

void CGL33Device::DrawPrimitive(PrimitiveType type, const VertexTex2 *vertices, int vertexCount, Color color)
{
    AcBeforeDraw();

    AcDynamicUpload<VertexTex2>(vertices, vertexCount);
    AcAttrColor(color);

    glDrawArrays(TranslateGfxPrimitive(type), 0, vertexCount);
}

void CGL33Device::DrawPrimitive(PrimitiveType type, const VertexCol *vertices, int vertexCount)
{
    AcBeforeDraw();

    AcDynamicUpload<VertexCol>(vertices, vertexCount);

    glDrawArrays(TranslateGfxPrimitive(type), 0, vertexCount);
}

void CGL33Device::DrawPrimitives(PrimitiveType type, const Vertex *vertices,
    int first[], int count[], int drawCount, Color color)
{
    AcBeforeDraw();

    int vertexCount = 0;

    for (int i = 0; i < drawCount; i++)
    {
        int currentCount = first[i] + count[i];

        if (currentCount > vertexCount)
            vertexCount = currentCount;
    }

    AcDynamicUpload<Vertex>(vertices, vertexCount);
    AcAttrColor(color);

    MultiDrawArrays(TranslateGfxPrimitive(type), first, count, drawCount);
}

void CGL33Device::DrawPrimitives(PrimitiveType type, const VertexTex2 *vertices,
    int first[], int count[], int drawCount, Color color)
{
    AcBeforeDraw();

    int vertexCount = 0;

    for (int i = 0; i < drawCount; i++)
    {
        int currentCount = first[i] + count[i];

        if (currentCount > vertexCount)
            vertexCount = currentCount;
    }

    AcDynamicUpload<VertexTex2>(vertices, vertexCount);
    AcAttrColor(color);

    MultiDrawArrays(TranslateGfxPrimitive(type), first, count, drawCount);
}

void CGL33Device::DrawPrimitives(PrimitiveType type, const VertexCol *vertices,
    int first[], int count[], int drawCount)
{
    AcBeforeDraw();

    int vertexCount = 0;

    for (int i = 0; i < drawCount; i++)
    {
        int currentCount = first[i] + count[i];

        if (currentCount > vertexCount)
            vertexCount = currentCount;
    }

    AcDynamicUpload<VertexCol>(vertices, vertexCount);

    MultiDrawArrays(TranslateGfxPrimitive(type), first, count, drawCount);
}


template <typename Vertex>
unsigned int CGL33Device::CreateStaticBufferImpl(PrimitiveType primitiveType, const Vertex* vertices, int vertexCount)
{
    unsigned int id = 0;

    id = ++m_lastVboId;

    VertexBufferInfo info;
    info.primitiveType = primitiveType;
    info.vertexType = Vertex::VERTEX_TYPE;
    info.vertexCount = vertexCount;
    info.size = vertexCount * sizeof(Vertex);

    glGenVertexArrays(1, &info.vao);
    BindVAO(info.vao);

    glGenBuffers(1, &info.vbo);
    BindVBO(info.vbo);

    glBufferData(GL_ARRAY_BUFFER, info.size, vertices, GL_STATIC_DRAW);
    m_vboMemory += info.size;

    SetVertexAttributes<Vertex>();
    m_acAttrColorKnown = false;

    m_vboObjects[id] = info;

    return id;
}

template <typename Vertex>
void CGL33Device::UpdateStaticBufferImpl(unsigned int bufferId, PrimitiveType primitiveType, const Vertex* vertices, int vertexCount)
{
    auto it = m_vboObjects.find(bufferId);
    if (it == m_vboObjects.end())
        return;

    VertexBufferInfo& info = (*it).second;

    unsigned int size = vertexCount * sizeof(Vertex);

    bool changed = (info.vertexType != Vertex::VERTEX_TYPE) || (size > info.size);

    if (info.vertexType != Vertex::VERTEX_TYPE) CLogger::GetInstance().Debug("Changing static buffer type\n");

    info.primitiveType = primitiveType;
    info.vertexType = Vertex::VERTEX_TYPE;
    info.vertexCount = vertexCount;

    BindVBO(info.vbo);

    if (info.size < size)
    {
        CLogger::GetInstance().Debug("Resizing static buffer: %d->%d\n", info.size, size);
        glBufferData(GL_ARRAY_BUFFER, size, vertices, GL_STATIC_DRAW);
        m_vboMemory -= info.size;
        info.size = size;
        m_vboMemory += info.size;
    }
    else
    {
        glBufferSubData(GL_ARRAY_BUFFER, 0, size, vertices);
    }

    if (changed)        // Update vertex array bindings
    {
        BindVAO(info.vao);

        SetVertexAttributes<Vertex>();
        m_acAttrColorKnown = false;
    }
}

void CGL33Device::DrawStaticBuffer(unsigned int bufferId)
{
    AcBeforeDraw();

    auto it = m_vboObjects.find(bufferId);
    if (it == m_vboObjects.end())
        return;

    VertexBufferInfo &info = (*it).second;

    BindVAO(info.vao);

    GLenum mode = TranslateGfxPrimitive(info.primitiveType);
    glDrawArrays(mode, 0, info.vertexCount);
}

void CGL33Device::DestroyStaticBuffer(unsigned int bufferId)
{
    auto it = m_vboObjects.find(bufferId);
    if (it == m_vboObjects.end())
        return;

    VertexBufferInfo &info = (*it).second;

    if (m_currentVAO == info.vao)
        BindVAO(0);
    if (m_currentVBO == info.vbo)
        BindVBO(0);

    m_vboMemory -= info.size;

    glDeleteBuffers(1, &info.vbo);
    glDeleteVertexArrays(1, &info.vao);

    info.vbo = 0;
    info.vao = 0;

    m_vboObjects.erase(it);
}

/* Based on libwine's implementation */

int CGL33Device::ComputeSphereVisibility(const Math::Vector &center, float radius)
{
    if (m_combinedMatrixOutdated)
    {
        m_combinedMatrix = Math::MultiplyMatrices(m_projectionMat, m_modelviewMat);
        m_combinedMatrixOutdated = false;
    }

    Math::Matrix &m = m_combinedMatrix;

    Math::Vector vec[6];
    float originPlane[6];

    // Left plane
    vec[0].x = m.Get(4, 1) + m.Get(1, 1);
    vec[0].y = m.Get(4, 2) + m.Get(1, 2);
    vec[0].z = m.Get(4, 3) + m.Get(1, 3);
    float l1 = vec[0].Length();
    vec[0].Normalize();
    originPlane[0] = (m.Get(4, 4) + m.Get(1, 4)) / l1;

    // Right plane
    vec[1].x = m.Get(4, 1) - m.Get(1, 1);
    vec[1].y = m.Get(4, 2) - m.Get(1, 2);
    vec[1].z = m.Get(4, 3) - m.Get(1, 3);
    float l2 = vec[1].Length();
    vec[1].Normalize();
    originPlane[1] = (m.Get(4, 4) - m.Get(1, 4)) / l2;

    // Bottom plane
    vec[2].x = m.Get(4, 1) + m.Get(2, 1);
    vec[2].y = m.Get(4, 2) + m.Get(2, 2);
    vec[2].z = m.Get(4, 3) + m.Get(2, 3);
    float l3 = vec[2].Length();
    vec[2].Normalize();
    originPlane[2] = (m.Get(4, 4) + m.Get(2, 4)) / l3;

    // Top plane
    vec[3].x = m.Get(4, 1) - m.Get(2, 1);
    vec[3].y = m.Get(4, 2) - m.Get(2, 2);
    vec[3].z = m.Get(4, 3) - m.Get(2, 3);
    float l4 = vec[3].Length();
    vec[3].Normalize();
    originPlane[3] = (m.Get(4, 4) - m.Get(2, 4)) / l4;

    // Front plane
    vec[4].x = m.Get(4, 1) + m.Get(3, 1);
    vec[4].y = m.Get(4, 2) + m.Get(3, 2);
    vec[4].z = m.Get(4, 3) + m.Get(3, 3);
    float l5 = vec[4].Length();
    vec[4].Normalize();
    originPlane[4] = (m.Get(4, 4) + m.Get(3, 4)) / l5;

    // Back plane
    vec[5].x = m.Get(4, 1) - m.Get(3, 1);
    vec[5].y = m.Get(4, 2) - m.Get(3, 2);
    vec[5].z = m.Get(4, 3) - m.Get(3, 3);
    float l6 = vec[5].Length();
    vec[5].Normalize();
    originPlane[5] = (m.Get(4, 4) - m.Get(3, 4)) / l6;

    int result = 0;

    if (InPlane(vec[0], originPlane[0], center, radius))
        result |= FRUSTUM_PLANE_LEFT;
    if (InPlane(vec[1], originPlane[1], center, radius))
        result |= FRUSTUM_PLANE_RIGHT;
    if (InPlane(vec[2], originPlane[2], center, radius))
        result |= FRUSTUM_PLANE_BOTTOM;
    if (InPlane(vec[3], originPlane[3], center, radius))
        result |= FRUSTUM_PLANE_TOP;
    if (InPlane(vec[4], originPlane[4], center, radius))
        result |= FRUSTUM_PLANE_FRONT;
    if (InPlane(vec[5], originPlane[5], center, radius))
        result |= FRUSTUM_PLANE_BACK;

    return result;
}

void CGL33Device::SetViewport(int x, int y, int width, int height)
{
    if (!m_acBatch.empty()) AcBatchFlush();
    glViewport(x, y, width, height);
}

void CGL33Device::SetRenderState(RenderState state, bool enabled)
{
    if (state == RENDER_STATE_DEPTH_WRITE)
    {
        AcDepthMask(enabled);
        return;
    }
    else if (state == RENDER_STATE_LIGHTING)
    {
        if (m_lighting != enabled && !m_acBatch.empty()) AcBatchFlush();
        m_lighting = enabled;

        m_updateLights = true;

        //AcUniform1i(m_uni->lightingEnabled, enabled ? 1 : 0);

        return;
    }
    else if (state == RENDER_STATE_FOG)
    {
        AcUniform1i(m_uni->fogEnabled, enabled ? 1 : 0);

        return;
    }
    else if (state == RENDER_STATE_ALPHA_TEST)
    {
        AcUniform1i(m_uni->alphaTestEnabled, enabled ? 1 : 0);

        return;
    }
    else if (state == RENDER_STATE_SHADOW_MAPPING)
    {
        SetTextureEnabled(TEXTURE_SHADOW, enabled);

        return;
    }

    GLenum flag = 0;
    bool* current = nullptr;    // Autocolobot perf: the flag as this device last set it; an unchanged one is not sent

    switch (state)
    {
        case RENDER_STATE_BLENDING:    flag = GL_BLEND; current = &m_acBlend; break;
        case RENDER_STATE_DEPTH_TEST:  flag = GL_DEPTH_TEST; current = &m_acDepthTest; break;
        case RENDER_STATE_CULLING:     flag = GL_CULL_FACE; current = &m_acCull; break;
        case RENDER_STATE_DEPTH_BIAS:  flag = GL_POLYGON_OFFSET_FILL; current = &m_acDepthBias; break;
        default: assert(false); return;
    }

    if (*current == enabled) return;
    if (!m_acBatch.empty()) AcBatchFlush();
    *current = enabled;

    if (enabled)
        glEnable(flag);
    else
        glDisable(flag);
}

void CGL33Device::SetColorMask(bool red, bool green, bool blue, bool alpha)
{
    if (!m_acBatch.empty()) AcBatchFlush();
    glColorMask(red, green, blue, alpha);
}

void CGL33Device::SetDepthTestFunc(CompFunc func)
{
    if (!m_acBatch.empty()) AcBatchFlush();
    glDepthFunc(TranslateGfxCompFunc(func));
}

void CGL33Device::SetDepthBias(float factor, float units)
{
    if (!m_acBatch.empty()) AcBatchFlush();
    glPolygonOffset(factor, units);
}

void CGL33Device::SetAlphaTestFunc(CompFunc func, float refValue)
{
    AcUniform1f(m_uni->alphaReference, refValue);
}

void CGL33Device::SetBlendFunc(BlendFunc srcBlend, BlendFunc dstBlend)
{
    GLenum src = TranslateGfxBlendFunc(srcBlend), dst = TranslateGfxBlendFunc(dstBlend);
    if (src == m_acBlendSrc && dst == m_acBlendDst) return;
    if (!m_acBatch.empty()) AcBatchFlush();
    m_acBlendSrc = src;
    m_acBlendDst = dst;
    glBlendFunc(m_acBlendSrc, m_acBlendDst);
}

void CGL33Device::SetClearColor(const Color &color)
{
    glClearColor(color.r, color.g, color.b, color.a);
}

void CGL33Device::SetGlobalAmbient(const Color &color)
{
    // Autocolobot: the global (scene) ambient was ignored here (original: the commented-out
    // glLightModelfv(GL_LIGHT_MODEL_AMBIENT) call), so gl33 lit everything darker than gl14, and
    // slopes facing the Volcano scene's negative light came out black. fs_normal.glsl adds it to
    // the lights' ambient, as the fixed-function lighting does.
    m_globalAmbient = color;
    if (m_uni != nullptr)  // -1 (a no-op) outside the normal program
        AcUniform4fv(m_uni->globalAmbient, 1, m_globalAmbient.Array());
}

void CGL33Device::SetFogParams(FogMode mode, const Color &color, float start, float end, float density)
{
    // TODO: reimplement

    AcUniform2f(m_uni->fogRange, start, end);
    AcUniform4f(m_uni->fogColor, color.r, color.g, color.b, color.a);

    /*
    if      (mode == FOG_LINEAR) glFogi(GL_FOG_MODE, GL_LINEAR);
    else if (mode == FOG_EXP)    glFogi(GL_FOG_MODE, GL_EXP);
    else if (mode == FOG_EXP2)   glFogi(GL_FOG_MODE, GL_EXP2);
    else assert(false);

    glFogf(GL_FOG_START,   start);
    glFogf(GL_FOG_END,     end);
    glFogf(GL_FOG_DENSITY, density);
    glFogfv(GL_FOG_COLOR,  color.Array());
    // */
}

void CGL33Device::SetCullMode(CullMode mode)
{
    // Cull clockwise back faces, so front face is the opposite
    // (assuming GL_CULL_FACE is GL_BACK)
    GLenum face = GL_CCW;
    if      (mode == CULL_CW ) face = GL_CCW;
    else if (mode == CULL_CCW) face = GL_CW;
    else assert(false);
    if (face == m_acFrontFace) return;
    if (!m_acBatch.empty()) AcBatchFlush();
    m_acFrontFace = face;
    glFrontFace(face);
}

void CGL33Device::SetShadeModel(ShadeModel model)
{
    //AcUniform1i(uni_SmoothShading, (model == SHADE_SMOOTH ? 1 : 0));
}

void CGL33Device::SetShadowColor(float value)
{
    AcUniform1f(m_uni->shadowColor, value);
}

void CGL33Device::SetLookParam(const char* name, float x, float y, float z, float w)
{
    // (2026-12-23: a slot of the normal program's uniforms, in whatever mode: the variant that draws next gets it)
    auto it = m_lookUniforms.find(name);
    if (it == m_lookUniforms.end())
        it = m_lookUniforms.emplace(name, AcSlotId(name)).first;
    const float v[4] = { x, y, z, w };
    AcSlotSet(it->second, 4, v, sizeof(v));
}

// ---- Autocolobot perf (2026-12-23): the normal program's variants and its uniforms' slots (gl33device.h) ----

int CGL33Device::AcSlotId(const char* name)
{
    auto it = m_acSlotIds.find(name);
    if (it != m_acSlotIds.end()) return it->second;
    const int id = static_cast<int>(m_acSlots.size());
    m_acSlots.emplace_back();
    m_acSlots.back().name = name;
    m_acSlotIds.emplace(name, id);
    return id;
}

// A new value for a uniform of the normal program: true when it differs from the one held
bool CGL33Device::AcSlotSet(int slot, unsigned char tag, const void* data, unsigned int bytes)
{
    if (slot < 0 || slot >= static_cast<int>(m_acSlots.size())) return false;
    {
        const AcSlot& u = m_acSlots[slot];
        if (u.tag == tag && memcmp(tag == 1 ? static_cast<const void*>(&u.i) : static_cast<const void*>(u.f), data, bytes) == 0) return false;
    }
    if (!m_acBatch.empty()) AcBatchFlush();     // the quads held back were meant for the old value
    AcSlot& u = m_acSlots[slot];
    u.tag = tag;
    memcpy(tag == 1 ? static_cast<void*>(&u.i) : static_cast<void*>(u.f), data, bytes);
    u.version++;
    m_acSlotEpoch++;
    return true;
}

// The variant the value of uni_Look asks for. Level 0 reads no kind (the stock shading), so it is one program.
// (kind: bit 16 = drawn with the alpha test, the only programs that can discard a pixel)
void CGL33Device::AcVariantKey(int& level, int& kind) const
{
    level = 0;
    kind = 0;
    if (!m_acVariantsOn || m_acLookSlot < 0) return;
    const AcSlot& look = m_acSlots[m_acLookSlot];
    level = look.f[0] > 1.5f ? 2 : look.f[0] > 0.5f ? 1 : 0;
    if (level > 0) kind = std::min(std::max(static_cast<int>(look.f[1] + 0.5f), 0), 15);
    const int alpha = m_uniforms[0].alphaTestEnabled;
    if (alpha >= 0 && alpha < static_cast<int>(m_acSlots.size()) && m_acSlots[alpha].i != 0) kind |= 16;
}

// Compiles and links a variant without waiting for the result (a browser builds programs in another process:
// several can be on their way at once); AcVariantFinish reads it.
CGL33Device::AcVariant* CGL33Device::AcVariantStart(int level, int kind)
{
    const int key = level * 32 + kind;
    auto it = m_acVariants.find(key);
    if (it != m_acVariants.end()) return it->second.get();
    std::unique_ptr<AcVariant> v(new AcVariant());
    v->level = level;
    v->kind = kind;
    std::string defines = m_acDefines;
    if (m_acVariantsOn)
    {
        char buf[128];
        snprintf(buf, sizeof(buf), "#define LOOK_LEVEL %d\n#define LOOK_KIND %d\n#define LOOK_ALPHATEST %d\n", level, kind & 15, (kind & 16) ? 1 : 0);
        defines += buf;
    }
    v->program = glCreateProgram();
    for (int k = 0; k < 2; k++)
    {
        const std::string& source = m_acNormalSource[k];
        v->shaders[k] = glCreateShader(k == 0 ? GL_VERTEX_SHADER : GL_FRAGMENT_SHADER);
        // the defines go after the #version line (which must stay the first directive)
        const size_t version = source.find("#version");
        const size_t versionEnd = version == std::string::npos ? std::string::npos : source.find('\n', version);
        if (versionEnd != std::string::npos)
        {
            const GLchar* parts[] = { source.c_str(), defines.c_str(), source.c_str() + versionEnd + 1 };
            const GLint lengths[] = { static_cast<GLint>(versionEnd + 1), static_cast<GLint>(defines.size()),
                                      static_cast<GLint>(source.size() - versionEnd - 1) };
            glShaderSource(v->shaders[k], 3, parts, lengths);
        }
        else
        {
            const GLchar* parts[] = { defines.c_str(), source.c_str() };
            glShaderSource(v->shaders[k], 2, parts, nullptr);
        }
        glCompileShader(v->shaders[k]);
        glAttachShader(v->program, v->shaders[k]);
    }
    glLinkProgram(v->program);
    AcVariant* out = v.get();
    m_acVariants[key] = std::move(v);
    return out;
}

bool CGL33Device::AcVariantFinish(AcVariant& v)
{
    if (v.linked) return v.program != 0;
    v.linked = true;
    GLint status = GL_FALSE;
    glGetProgramiv(v.program, GL_LINK_STATUS, &status);
    if (status != GL_TRUE)
    {
        for (int k = 0; k < 2; k++)
        {
            GLint ok = GL_FALSE, len = 0;
            glGetShaderiv(v.shaders[k], GL_COMPILE_STATUS, &ok);
            if (ok == GL_TRUE) continue;
            glGetShaderiv(v.shaders[k], GL_INFO_LOG_LENGTH, &len);
            std::vector<GLchar> message(static_cast<size_t>(len) + 1);
            glGetShaderInfoLog(v.shaders[k], len + 1, nullptr, message.data());
            GetLogger()->Error("Normal shader, level %d kind %d: %s shader compilation error\n%s\n", v.level, v.kind, k == 0 ? "vertex" : "fragment", message.data());
        }
        GLint len = 0;
        glGetProgramiv(v.program, GL_INFO_LOG_LENGTH, &len);
        std::vector<GLchar> message(static_cast<size_t>(len) + 1);
        glGetProgramInfoLog(v.program, len + 1, nullptr, message.data());
        GetLogger()->Error("Normal shader, level %d kind %d: linking error\n%s\n", v.level, v.kind, message.data());
        glDeleteProgram(v.program);
        v.program = 0;
    }
    for (int k = 0; k < 2; k++)
    {
        if (v.program != 0) glDetachShader(v.program, v.shaders[k]);
        glDeleteShader(v.shaders[k]);
        v.shaders[k] = 0;
    }
    return v.program != 0;
}

// The variant for a level and a kind, made now if it is not there. One that failed (it should not: the same
// source with two more defines) leaves the device with the variant it has.
CGL33Device::AcVariant* CGL33Device::AcVariantGet(int level, int kind)
{
    AcVariant* v = AcVariantStart(level, kind);
    if (!v->linked)
    {
        const bool first = m_acVariants.size() == 1;
        if (!first) GetLogger()->Info("Normal shader: a program made in mid-game (look level %d, kind %d%s)\n", level, kind & 15, (kind & 16) ? ", alpha test" : "");
        // a level met for the first time in the middle of a game (the quality ladder's step to the simpler look):
        // all its kinds now, in one go, rather than one long frame per kind as each is first drawn
        if (!first && m_acVariantsOn) AcVariantWarm(level);
        AcVariantFinish(*v);
    }
    return v->program != 0 ? v : nullptr;
}

// Every kind a level draws with (fs_normal.glsl: 0 other, 1 terrain, 2 objects, 3 water, 4 effects; look 2 also
// 5 team marks, 6 hit marks, 7 streaks, 8 smoke), started together and then read.
void CGL33Device::AcVariantWarm(int level)
{
    if (!m_acVariantsOn) return;
    // (with the alpha test: what is not a kind of its own (the interface's models, plants drawn as "other") and objects)
    // and the two the duel and the battle used to make in mid-match (kinds 6 and 8)
    static const int LIST[] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 16 + 0, 16 + 2, 16 + 6, 16 + 8 };
    const int kinds = level >= 2 ? 9 : level == 1 ? 5 : 1;
    std::vector<AcVariant*> made;
    for (int kind : LIST)
    {
        if ((kind & 15) >= kinds) continue;
        if (m_acVariants.find(level * 32 + kind) == m_acVariants.end()) made.push_back(AcVariantStart(level, kind));
    }
    for (AcVariant* v : made) AcVariantFinish(*v);
    if (!made.empty()) GetLogger()->Info("Normal shader: %d programs for look level %d\n", static_cast<int>(made.size()), level);
}

void CGL33Device::AcUseNormal()
{
    if (m_acVariant != nullptr) glUseProgram(m_acVariant->program);
}

// Before a draw in normal mode: the variant uni_Look asks for is put in use and gets every uniform that changed
// since it last drew.
void CGL33Device::AcVariantSync()
{
    int level = 0, kind = 0;
    AcVariantKey(level, kind);
    if (m_acVariant == nullptr || m_acVariant->level != level || m_acVariant->kind != kind)
    {
        AcVariant* v = AcVariantGet(level, kind);
        if (v != nullptr && v != m_acVariant)
        {
            m_acVariant = v;
            m_normalProgram = v->program;
        }
        glUseProgram(m_acVariant->program);     // (also after a program made just now: making one leaves it unbound)
    }
    AcVariant& v = *m_acVariant;
    if (v.epoch == m_acSlotEpoch) return;
    v.epoch = m_acSlotEpoch;
    const size_t count = m_acSlots.size();
    while (v.loc.size() < count)
    {
        v.loc.push_back(glGetUniformLocation(v.program, m_acSlots[v.loc.size()].name.c_str()));
        v.applied.push_back(0);
    }
    for (size_t k = 0; k < count; k++)
    {
        const AcSlot& u = m_acSlots[k];
        if (v.applied[k] == u.version) continue;
        v.applied[k] = u.version;
        const GLint loc = v.loc[k];
        if (loc < 0) continue;
        switch (u.tag)
        {
            case 1: glUniform1i(loc, u.i); break;
            case 2: glUniform1f(loc, u.f[0]); break;
            case 3: glUniform2f(loc, u.f[0], u.f[1]); break;
            case 4: glUniform4f(loc, u.f[0], u.f[1], u.f[2], u.f[3]); break;
            case 5: glUniformMatrix4fv(loc, 1, GL_FALSE, u.f); break;
            case 7: glUniformMatrix4fv(loc, 2, GL_FALSE, u.f); break;
            default: break;
        }
    }
}

void CGL33Device::SetFillMode(FillMode mode)
{
#ifdef __EMSCRIPTEN__
    // Autocolobot web: WebGL 2 has no glPolygonMode; only filled polygons (wireframe is a debug view).
#else
    if      (mode == FILL_POINT) glPolygonMode(GL_FRONT_AND_BACK, GL_POINT);
    else if (mode == FILL_LINES) glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
    else if (mode == FILL_POLY)  glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    else assert(false);
#endif
}

void CGL33Device::CopyFramebufferToTexture(Texture& texture, int xOffset, int yOffset, int x, int y, int width, int height)
{
    if (texture.id == 0) return;

    BindTexture(m_freeTexture, texture.id);

    glCopyTexSubImage2D(GL_TEXTURE_2D, 0, xOffset, yOffset, x, y, width, height);
}

std::unique_ptr<CFrameBufferPixels> CGL33Device::GetFrameBufferPixels() const
{
    return GetGLFrameBufferPixels(m_config.size);
}

CFramebuffer* CGL33Device::GetFramebuffer(std::string name)
{
    auto it = m_framebuffers.find(name);
    if (it == m_framebuffers.end())
        return nullptr;

    return it->second.get();
}

CFramebuffer* CGL33Device::CreateFramebuffer(std::string name, const FramebufferParams& params)
{
    // existing framebuffer was found
    if (m_framebuffers.find(name) != m_framebuffers.end())
    {
        return nullptr;
    }

    m_acTexWrap.clear();    // texture names may be reused
    auto framebuffer = MakeUnique<CGLFramebuffer>(params);
    if (!framebuffer->Create()) return nullptr;

    CFramebuffer* framebufferPtr = framebuffer.get();
    m_framebuffers[name] = std::move(framebuffer);
    return framebufferPtr;
}

void CGL33Device::DeleteFramebuffer(std::string name)
{
    // can't delete default framebuffer
    if (name == "default") return;

    auto it = m_framebuffers.find(name);
    if (it != m_framebuffers.end())
    {
        it->second->Destroy();
        m_framebuffers.erase(it);
        m_acTexWrap.clear();
    }
}

inline void CGL33Device::UpdateTextureState(int index)
{
    bool enabled = m_texturesEnabled[index] && (m_currentTextures[index].id != 0);
    AcUniform1i(m_uni->textureEnabled[index], enabled ? 1 : 0);
}

void CGL33Device::UpdateLights()
{
    m_updateLights = false;

    // If not in normal rendering mode, return immediately
    if (m_mode != 0) return;

    // Lighting enabled
    if (m_lighting)
    {
        int index = 0;

        // Iterate all lights
        for (unsigned int i = 0; i < m_lights.size(); i++)
        {
            // If disabled, ignore and continue
            if (!m_lightsEnabled[i]) continue;

            // If not directional, ignore and continue
            if (m_lights[i].type != LIGHT_DIRECTIONAL) continue;

            Light &light = m_lights[i];
            LightLocations &uni = m_uni->lights[index];

            AcUniform4fv(uni.ambient, 1, light.ambient.Array());
            AcUniform4fv(uni.diffuse, 1, light.diffuse.Array());
            AcUniform4fv(uni.specular, 1, light.specular.Array());

            // Autocolobot: fixed-function lighting (gl14) normalizes a directional light's direction;
            // the shader used it as given, so a light set as (1,0,-1) weighed up to 1.41x more. In
            // the Volcano scene that let the negative terrain light black out whole slopes (the
            // "dark band"). Original: -light.direction as is.
            Math::Vector dir = light.direction;
            float length = dir.Length();
            if (length > 0.0f) dir = dir * (1.0f / length);
            AcUniform4f(uni.position, -dir.x, -dir.y, -dir.z, 0.0f);

            index++;
        }

        AcUniform1i(m_uni->lightCount, index);
    }
    // Lighting disabled
    else
    {
        AcUniform1i(m_uni->lightCount, 0);
    }
}

inline void CGL33Device::BindVBO(GLuint vbo)
{
    if (m_currentVBO == vbo) return;

    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    m_currentVBO = vbo;
}

inline void CGL33Device::BindVAO(GLuint vao)
{
    if (m_currentVAO == vao) return;

    glBindVertexArray(vao);
    m_currentVAO = vao;
}

inline void CGL33Device::BindTexture(int index, GLuint texture)
{
    if (!m_acBatch.empty()) AcBatchFlush();
    AcActiveTexture(GL_TEXTURE0 + index);
    glBindTexture(GL_TEXTURE_2D, texture);
}

bool CGL33Device::IsAnisotropySupported()
{
    return m_capabilities.anisotropySupported;
}

int CGL33Device::GetMaxAnisotropyLevel()
{
    return m_capabilities.maxAnisotropy;
}

int CGL33Device::GetMaxSamples()
{
    return m_capabilities.maxSamples;
}

bool CGL33Device::IsShadowMappingSupported()
{
    return true;
}

int CGL33Device::GetMaxTextureSize()
{
    return m_capabilities.maxTextureSize;
}

bool CGL33Device::IsFramebufferSupported()
{
    return true;
}

} // namespace Gfx
