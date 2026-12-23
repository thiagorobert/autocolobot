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

/**
 * \file graphics/opengl/gl33device.h
 * \brief OpenGL 3.3 implementation - CGL33Device class
 */

#pragma once

#include "graphics/core/device.h"

#include "graphics/core/material.h"

#include "graphics/opengl/glframebuffer.h"
#include "graphics/opengl/glutil.h"

#include "math/matrix.h"

#include <map>
#include <memory>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>


// Graphics module namespace
namespace Gfx
{

//! Struct for dynamic buffers
struct DynamicBuffer
{
    //! Auxiliary VAO for rendering primitives with DrawPrimitive*
    GLuint vao = 0;
    //! Dynamic buffer
    GLuint vbo = 0;
    //! Dynamic buffer size
    unsigned int size = 0;
    //! Dynamic buffer offset
    unsigned int offset = 0;
};

/**
  \class CGL33Device
  \brief Implementation of CDevice interface in OpenGL 3.3

  Provides the concrete implementation of 3D device in OpenGL.

  This class should be initialized (by calling Initialize() ) only after
  setting the video mode by CApplication, once the OpenGL context is defined.
  Because of that, CGLDeviceConfig is outside the CDevice class and must be set
  in CApplication.
*/
class CGL33Device : public CDevice
{
public:
    CGL33Device(const DeviceConfig &config);
    virtual ~CGL33Device();

    void DebugHook() override;
    void DebugLights() override;

    std::string GetName() override;

    bool Create() override;
    void Destroy() override;

    void ConfigChanged(const DeviceConfig &newConfig) override;

    void BeginScene() override;
    void EndScene() override;

    void Clear() override;

    void SetRenderMode(RenderMode mode) override;

    void SetTransform(TransformType type, const Math::Matrix &matrix) override;

    void SetMaterial(const Material &material) override;

    int GetMaxLightCount() override;
    void SetLight(int index, const Light &light) override;
    void SetLightEnabled(int index, bool enabled) override;

    Texture CreateTexture(CImage *image, const TextureCreateParams &params) override;
    Texture CreateTexture(ImageData *data, const TextureCreateParams &params) override;
    Texture CreateDepthTexture(int width, int height, int depth) override;
    void UpdateTexture(const Texture& texture, Math::IntPoint offset, ImageData* data, TexImgFormat format) override;
    void DestroyTexture(const Texture &texture) override;
    void DestroyAllTextures() override;

    int GetMaxTextureStageCount() override;
    void SetTexture(int index, const Texture &texture) override;
    void SetTexture(int index, unsigned int textureId) override;
    void SetTextureEnabled(int index, bool enabled) override;

    void SetTextureStageParams(int index, const TextureStageParams &params) override;

    void SetTextureStageWrap(int index, Gfx::TexWrapMode wrapS, Gfx::TexWrapMode wrapT) override;

    void AcBatchBegin() override;
    void AcBatchEnd() override;

    virtual void DrawPrimitive(PrimitiveType type, const Vertex *vertices    , int vertexCount,
                               Color color = Color(1.0f, 1.0f, 1.0f, 1.0f)) override;
    virtual void DrawPrimitive(PrimitiveType type, const VertexTex2 *vertices, int vertexCount,
                               Color color = Color(1.0f, 1.0f, 1.0f, 1.0f)) override;
    virtual void DrawPrimitive(PrimitiveType type, const VertexCol *vertices , int vertexCount) override;

    virtual void DrawPrimitives(PrimitiveType type, const Vertex *vertices,
        int first[], int count[], int drawCount,
        Color color = Color(1.0f, 1.0f, 1.0f, 1.0f)) override;
    virtual void DrawPrimitives(PrimitiveType type, const VertexTex2 *vertices,
        int first[], int count[], int drawCount,
        Color color = Color(1.0f, 1.0f, 1.0f, 1.0f)) override;
    virtual void DrawPrimitives(PrimitiveType type, const VertexCol *vertices,
        int first[], int count[], int drawCount) override;

    unsigned int CreateStaticBuffer(PrimitiveType primitiveType, const Vertex* vertices, int vertexCount) override
    {
        return CreateStaticBufferImpl(primitiveType, vertices, vertexCount);
    }
    unsigned int CreateStaticBuffer(PrimitiveType primitiveType, const VertexTex2* vertices, int vertexCount) override
    {
        return CreateStaticBufferImpl(primitiveType, vertices, vertexCount);
    }
    unsigned int CreateStaticBuffer(PrimitiveType primitiveType, const VertexCol* vertices, int vertexCount) override
    {
        return CreateStaticBufferImpl(primitiveType, vertices, vertexCount);
    }
    void UpdateStaticBuffer(unsigned int bufferId, PrimitiveType primitiveType, const Vertex* vertices, int vertexCount) override
    {
        UpdateStaticBufferImpl(bufferId, primitiveType, vertices, vertexCount);
    }
    void UpdateStaticBuffer(unsigned int bufferId, PrimitiveType primitiveType, const VertexTex2* vertices, int vertexCount) override
    {
        UpdateStaticBufferImpl(bufferId, primitiveType, vertices, vertexCount);
    }
    void UpdateStaticBuffer(unsigned int bufferId, PrimitiveType primitiveType, const VertexCol* vertices, int vertexCount) override
    {
        UpdateStaticBufferImpl(bufferId, primitiveType, vertices, vertexCount);
    }
    void DrawStaticBuffer(unsigned int bufferId) override;
    void DestroyStaticBuffer(unsigned int bufferId) override;

    int ComputeSphereVisibility(const Math::Vector &center, float radius) override;

    void SetViewport(int x, int y, int width, int height) override;

    void SetRenderState(RenderState state, bool enabled) override;

    void SetColorMask(bool red, bool green, bool blue, bool alpha) override;

    void SetDepthTestFunc(CompFunc func) override;

    void SetDepthBias(float factor, float units) override;

    void SetAlphaTestFunc(CompFunc func, float refValue) override;

    void SetBlendFunc(BlendFunc srcBlend, BlendFunc dstBlend) override;

    void SetClearColor(const Color &color) override;

    void SetGlobalAmbient(const Color &color) override;

    void SetFogParams(FogMode mode, const Color &color, float start, float end, float density) override;

    void SetCullMode(CullMode mode) override;

    void SetShadeModel(ShadeModel model) override;

    void SetShadowColor(float value) override;
    bool PostProcess(CFramebuffer* source, const PostParams& params) override;   // gl33post.cpp
    int LookHdrFormats() override { return m_acHdrFormats; }
    bool LookSky(const LookSkyParams& params) override;   // gl33post.cpp
    bool LookDepthPass(CFramebuffer* scene, const LookDepthParams& params) override;   // gl33post.cpp
    bool LookNoise() override;   // gl33post.cpp
    bool LookGroundMap(const float* rgba, int size) override;   // gl33post.cpp
    void SetLookParam(const char* name, float x, float y = 0.0f, float z = 0.0f, float w = 0.0f) override;

    void SetFillMode(FillMode mode) override;

    void CopyFramebufferToTexture(Texture& texture, int xOffset, int yOffset, int x, int y, int width, int height) override;

    std::unique_ptr<CFrameBufferPixels> GetFrameBufferPixels() const override;

    CFramebuffer* GetFramebuffer(std::string name) override;

    CFramebuffer* CreateFramebuffer(std::string name, const FramebufferParams& params) override;

    void DeleteFramebuffer(std::string name) override;

    bool IsAnisotropySupported() override;
    int GetMaxAnisotropyLevel() override;

    int GetMaxSamples() override;

    bool IsShadowMappingSupported() override;

    int GetMaxTextureSize() override;

    bool IsFramebufferSupported() override;

private:
    //! Updates the texture params for given texture stage
    void UpdateTextureParams(int index);
    //! Updates texture state
    inline void UpdateTextureState(int index);
    //! Autocolobot (#741): passes stage 0's texture-factor operation to the normal shader
    void UpdateTextureMix();
    //! Update light parameters
    void UpdateLights();

    //! Binds VBO
    inline void BindVBO(GLuint vbo);
    //! Binds VAO
    inline void BindVAO(GLuint vao);
    //! Binds texture
    inline void BindTexture(int index, GLuint texture);

    //! Autocolobot perf: calls that change nothing are not sent (see the helpers in gl33device.cpp)
    bool AcUniformChanged(int mode, GLint location, const void* data, unsigned int bytes, unsigned char tag);
    void AcUniform1i(GLint location, GLint value);
    void AcUniform1f(GLint location, GLfloat value);
    void AcUniform2f(GLint location, GLfloat x, GLfloat y);
    void AcUniform4f(GLint location, GLfloat x, GLfloat y, GLfloat z, GLfloat w);
    void AcUniform4fv(GLint location, GLsizei count, const GLfloat* value);
    void AcWorldUniforms(const Math::Matrix& model, const Math::Matrix& normal);
    void AcUniformMatrix4fv(GLint location, GLsizei count, GLboolean transpose, const GLfloat* value);
    void AcActiveTexture(GLenum unit);
    void AcDepthMask(bool enabled);
    void AcTextureWrap(int index, TexWrapMode wrapS, TexWrapMode wrapT);
    void AcAttrColor(const Color& color);
    //! Autocolobot perf: the batch (see gl33device.cpp)
    bool AcBatchQuad(const Vertex* vertices, const Color& color);
    void AcBatchFlush();
    void AcApplyDeferred();
    void AcBeforeDraw();
    //! Autocolobot perf: the vertices of a DrawPrimitive* call into that vertex type's own buffer, its vertex array bound
    template <typename Vertex>
    void AcDynamicUpload(const Vertex* vertices, int vertexCount);

    template <typename Vertex>
    unsigned int CreateStaticBufferImpl(PrimitiveType primitiveType, const Vertex* vertices, int vertexCount);
    template <typename Vertex>
    void UpdateStaticBufferImpl(unsigned int bufferId, PrimitiveType primitiveType, const Vertex* vertices, int vertexCount);

private:
    //! Current config
    DeviceConfig m_config;

    //! Current world matrix
    Math::Matrix m_worldMat;
    //! Current view matrix
    Math::Matrix m_viewMat;
    //! OpenGL modelview matrix = world matrix * view matrix
    Math::Matrix m_modelviewMat;
    //! Current projection matrix
    Math::Matrix m_projectionMat;
    //! Combined world-view-projection matrix
    Math::Matrix m_combinedMatrix;
    //! true means combined matrix is outdated
    bool m_combinedMatrixOutdated = true;

    //! The current material
    Material m_material;

    //! Whether lighting is enabled
    bool m_lighting = false;
    //! Autocolobot: global ambient colour (fixed-function default until the engine sets it)
    Color m_globalAmbient = Color(0.2f, 0.2f, 0.2f, 1.0f);
    //! true means that light update is needed
    bool m_updateLights = false;
    //! Current lights
    std::vector<Light> m_lights;
    //! Current lights enable status
    std::vector<bool> m_lightsEnabled;

    //! Current textures; \c nullptr value means unassigned
    std::vector<Texture> m_currentTextures;
    //! Current texture stages enable status
    std::vector<bool> m_texturesEnabled;
    //! Current texture params
    std::vector<TextureStageParams> m_textureStageParams;

    //! Set of all created textures
    std::set<Texture> m_allTextures;
    //! Free texture unit
    const int m_freeTexture = 3;

    //! Info about static VBO buffers
    struct VertexBufferInfo
    {
        PrimitiveType primitiveType = {};
        GLuint vbo = 0;
        GLuint vao = 0;
        VertexType vertexType = {};
        int vertexCount = 0;
        unsigned int size = 0;
    };

    //! Detected capabilities
    //! Map of saved VBO objects
    std::map<unsigned int, VertexBufferInfo> m_vboObjects;
    //! Last ID of VBO object
    unsigned int m_lastVboId = 0;
    //! Currently bound VBO
    GLuint m_currentVBO = 0;
    //! Currently bound VAO
    GLuint m_currentVAO = 0;

    //! Total memory allocated in VBOs
    unsigned long m_vboMemory = 0;

    //! Map of framebuffers
    std::map<std::string, std::unique_ptr<CFramebuffer>> m_framebuffers;

    //! Shader program for normal rendering
    GLuint m_normalProgram = 0;
    //! Autocolobot (2026-12-21): the render state this device last set, so the look's passes (gl33post.cpp) can put it
    //! back without asking GL: glGetIntegerv waits for the GPU to finish everything sent so far, which cost 3-4 ms
    //! per frame at 3840x2160 (and looked like the price of the ambient occlusion).
    int m_acHdrFormats = 0;     // LookHdrFormats(): bits 1 = R11F_G11F_B10F, 2 = RGBA16F can be drawn to
    bool m_acDepthTest = false, m_acBlend = false, m_acCull = false, m_acDepthMask = true;
    GLenum m_acBlendSrc = GL_ONE, m_acBlendDst = GL_ZERO;
    //! Autocolobot look: uniform locations of the normal program by name (SetLookParam)
    std::map<std::string, GLint> m_lookUniforms;
    //! Shader program for interface rendering
    GLuint m_interfaceProgram = 0;
    //! Shader program for shadow rendering
    GLuint m_shadowProgram = 0;

    //! Autocolobot perf: one buffer + vertex array per vertex type for DrawPrimitive* (was: one 4 MB buffer for all)
    DynamicBuffer m_acDynamic[3];
    //! Autocolobot perf: what was last sent, so that an unchanged value is not sent again
    struct AcUniformValue
    {
        unsigned char tag = 0;      // 0 = not sent yet; otherwise the kind of value
        unsigned char data[64] = {};
    };
    std::vector<AcUniformValue> m_acUniforms[3];        // per program (m_mode), by uniform location
    std::unordered_map<GLuint, unsigned int> m_acTexWrap;       // texture -> its wrap modes
    GLenum m_acActiveTexture = GL_TEXTURE0;
    GLenum m_acFrontFace = GL_CCW;
    bool m_acDepthBias = false;
    bool m_acAttrColorKnown = false;
    Color m_acAttrColor;
    //! Autocolobot perf: the batch. Quads held back between AcBatchBegin and AcBatchEnd, as triangles in world space
    struct AcBatchVertex
    {
        float x, y, z;
        float r, g, b, a;
        float u, v;
    };
    std::vector<AcBatchVertex> m_acBatch, m_acBatchOut;
    bool m_acBatchAllowed = true;       // COLOBOT_BATCH=0 switches it off
    bool m_acBatchOn = false;           // between AcBatchBegin and AcBatchEnd
    int m_acBatchMix = 0;               // the texture mix mode of the quads held back
    GLuint m_acBatchVao = 0, m_acBatchVbo = 0;
    //! The world matrix / the texture mix of stage 0 as last set are not in the program's uniforms yet
    bool m_acWorldDirty = false, m_acMixDirty = false;

    //! Autocolobot perf (2026-12-23): the normal program's variants. One program with the look's level and the kind
    //! of surface as uniforms cost a phone's GPU (Mali-G610) for the branches it did not take, so the program is
    //! compiled once per (level, kind) in use, with both as constants (fs_normal.glsl LOOK_LEVEL / LOOK_KIND). The
    //! normal program's uniforms are kept here by name, in slots (for mode 0, m_uniforms[0] and m_lookUniforms hold
    //! slot numbers, not locations), and a variant is brought up to date before a draw (AcVariantSync): what
    //! changed since it was last used is sent to it. Look knob "variants" 0 = one program, level and kind read
    //! from uni_Look as before.
    struct AcSlot
    {
        std::string name;
        unsigned char tag = 0;      // 0 = never set; 1 = int, 2 = float, 3 = vec2, 4 = vec4, 5 = mat4, 7 = two mat4
        unsigned int version = 0;   // counts the changes of value
        GLint i = 0;
        GLfloat f[32] = {};
    };
    struct AcVariant
    {
        GLuint program = 0;
        GLuint shaders[2] = { 0, 0 };
        int level = 0, kind = 0;
        bool linked = false;                // its link status was read and its uniforms looked up
        std::vector<GLint> loc;             // slot -> location in this program (-1 = not in it)
        std::vector<unsigned int> applied;  // slot -> the version this program has
        unsigned long long epoch = 0;       // m_acSlotEpoch when it was last brought up to date
    };
    std::vector<AcSlot> m_acSlots;
    std::map<std::string, int> m_acSlotIds;
    std::map<int, std::unique_ptr<AcVariant>> m_acVariants;     // by level * 32 + kind (+ 16: with the alpha test)
    AcVariant* m_acVariant = nullptr;                           // the one in use for normal rendering
    unsigned long long m_acSlotEpoch = 1;
    int m_acLookSlot = -1;                                      // "uni_Look"
    int m_acShaderMax = 2;
    bool m_acVariantsOn = true;
    std::string m_acDefines;                                    // the defines every variant gets
    std::string m_acNormalSource[2];                            // vs_normal.glsl, fs_normal.glsl
    int AcSlotId(const char* name);
    bool AcSlotSet(int slot, unsigned char tag, const void* data, unsigned int bytes);
    void AcVariantKey(int& level, int& kind) const;
    AcVariant* AcVariantStart(int level, int kind);
    bool AcVariantFinish(AcVariant& v);
    AcVariant* AcVariantGet(int level, int kind);
    void AcVariantWarm(int level);
    void AcVariantSync();
    void AcUseNormal();

    //! Current mode
    unsigned int m_mode = 0;
    //! Uniform locations for all modes
    UniformLocations m_uniforms[3];
    //! Uniform locations for current mode
    UniformLocations* m_uni = nullptr;
};

} // namespace Gfx
