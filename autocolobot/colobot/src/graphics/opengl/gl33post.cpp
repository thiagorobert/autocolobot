/*
 * Autocolobot (2026-12-19): post-processing of the 3D scene for the GL 3.3 / WebGL 2 device
 * (CGL33Device::PostProcess): the scene framebuffer (resolved if multisampled) -> bright pass at 1/4 size ->
 * gaussian blur (1/4 and 1/8 size) -> the final pass to the screen (FXAA, bloom, grade, vignette, dither).
 * Shaders: shaders/gl33/vs_post.glsl, fs_post_*.glsl. Render only. The interface is drawn after it, untouched.
 */

#include "graphics/opengl/gl33device.h"

#include <vector>

#include "common/logger.h"

#include "graphics/opengl/glframebuffer.h"
#include "graphics/opengl/glutil.h"

#include "graphics/engine/look.h"

// Autocolobot perf: the device remembers the active texture unit (gl33device.cpp), so changes go through it
#define glActiveTexture(unit) AcActiveTexture(unit)

namespace Gfx
{

namespace
{
struct PostTarget
{
    GLuint fbo = 0, tex = 0;
    int w = 0, h = 0, fmt = -1;
};

struct PostState
{
    bool tried = false, ok = false;
    GLuint vao = 0;
    GLuint bright = 0, blur = 0, final = 0;
    GLint brightScene = -1, brightParams = -1;
    GLint blurScene = -1, blurParams = -1;
    GLint finalScene = -1, finalBloom = -1, finalBloomWide = -1, finalParams = -1, finalGrade = -1, finalDepth = -1, finalDof = -1;
    GLint finalHdr = -1, brightHdr = -1;
    PostTarget scene, q[2], e[2];   // full size; 1/4 ping-pong; 1/8 ping-pong
};
PostState g_post;

struct DepthState
{
    bool tried = false, ok = false;
    GLuint vao = 0;
    GLuint aoProgram = 0, blurProgram = 0, upProgram = 0;
    GLint aoDepth = -1, aoParams = -1, aoParams2 = -1;
    GLint blurScene = -1;
    GLint upScene = -1, upDepth = -1, upParams = -1;
    GLuint depthFbo = 0, depthTex = 0;
    int w = 0, h = 0;
    PostTarget ao, ao2; // half size: the occlusion, and blurred
    float invNear = 0.0f, invFar = 0.0f;
    bool fresh = false;     // the depth texture is this frame's
};
DepthState g_depth;

GLuint PostProgram(const char* fragment)
{
    GLint shaders[2];
    shaders[0] = LoadShader(GL_VERTEX_SHADER, "shaders/gl33/vs_post.glsl");
    shaders[1] = LoadShader(GL_FRAGMENT_SHADER, fragment);
    if (shaders[0] == 0 || shaders[1] == 0)
    {
        GetLogger()->Error("Post-processing: could not load %s: %s\n", fragment, GetLastShaderError().c_str());
        return 0;
    }
    GLuint program = LinkProgram(2, shaders);
    glDeleteShader(shaders[0]);
    glDeleteShader(shaders[1]);
    if (program == 0) GetLogger()->Error("Post-processing: could not link %s: %s\n", fragment, GetLastShaderError().c_str());
    return program;
}

// fmt: FramebufferParams::colorFormat (0 = RGBA8, 1 = R11F_G11F_B10F, 2 = RGBA16F)
bool PostResize(PostTarget& t, int w, int h, int fmt = 0)
{
    w = w < 1 ? 1 : w;
    h = h < 1 ? 1 : h;
    if (t.fbo != 0 && t.w == w && t.h == h && t.fmt == fmt) return true;
    if (t.tex == 0) glGenTextures(1, &t.tex);
    if (t.fbo == 0) glGenFramebuffers(1, &t.fbo);
    glBindTexture(GL_TEXTURE_2D, t.tex);
    if (fmt == 2) glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, w, h, 0, GL_RGBA, GL_HALF_FLOAT, nullptr);
    else if (fmt == 1) glTexImage2D(GL_TEXTURE_2D, 0, GL_R11F_G11F_B10F, w, h, 0, GL_RGB, GL_UNSIGNED_INT_10F_11F_11F_REV, nullptr);
    else glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindFramebuffer(GL_FRAMEBUFFER, t.fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t.tex, 0);
    bool ok = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    t.w = w;
    t.h = h;
    t.fmt = fmt;
    return ok;
}

// Autocolobot (2026-12-21), phones: a tiled GPU keeps a framebuffer's pixels in memory between passes: it reads them
// back in when a pass starts on a target that was not cleared, and writes all of them out when it ends, the depth
// and every sample of a multisampled buffer too. glInvalidateFramebuffer says which of them nobody needs (WebGL 2 /
// GLES 3; a desktop GPU ignores it). Look knob "inval": 0 = off, to compare.
bool PostInvalidate()
{
#ifdef __EMSCRIPTEN__
    return LookGet("inval", 1.0f) > 0.5f;
#else
    return false;
#endif
}

void PostDiscard(GLenum target, bool color, bool depth)
{
#ifdef __EMSCRIPTEN__
    GLenum list[2];
    int n = 0;
    if (color) list[n++] = GL_COLOR_ATTACHMENT0;
    if (depth) list[n++] = GL_DEPTH_ATTACHMENT;
    if (n > 0 && PostInvalidate()) glInvalidateFramebuffer(target, n, list);
#else
    (void)target; (void)color; (void)depth;
#endif
}

void PostPass(const PostTarget* target, int screenW, int screenH)
{
    glBindFramebuffer(GL_FRAMEBUFFER, target != nullptr ? target->fbo : 0);
    // (the pass draws every pixel of its target: what the target held need not be read back in)
    if (target != nullptr) PostDiscard(GL_FRAMEBUFFER, true, false);
    glViewport(0, 0, target != nullptr ? target->w : screenW, target != nullptr ? target->h : screenH);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}
}

bool CGL33Device::PostProcess(CFramebuffer* source, const PostParams& params)
{
    PostState& p = g_post;
    if (source == nullptr || source->IsDefault()) return false;
    if (!p.tried)
    {
        p.tried = true;
        p.bright = PostProgram("shaders/gl33/fs_post_bright.glsl");
        p.blur = PostProgram("shaders/gl33/fs_post_blur.glsl");
        p.final = PostProgram("shaders/gl33/fs_post_final.glsl");
        p.ok = p.bright != 0 && p.blur != 0 && p.final != 0;
        if (p.ok)
        {
            glGenVertexArrays(1, &p.vao);
            p.brightScene = glGetUniformLocation(p.bright, "uni_Scene");
            p.brightParams = glGetUniformLocation(p.bright, "uni_Params");
            p.blurScene = glGetUniformLocation(p.blur, "uni_Scene");
            p.blurParams = glGetUniformLocation(p.blur, "uni_Params");
            p.finalScene = glGetUniformLocation(p.final, "uni_Scene");
            p.finalBloom = glGetUniformLocation(p.final, "uni_Bloom");
            p.finalBloomWide = glGetUniformLocation(p.final, "uni_BloomWide");
            p.finalParams = glGetUniformLocation(p.final, "uni_Params");
            p.finalGrade = glGetUniformLocation(p.final, "uni_Grade");
            p.finalDepth = glGetUniformLocation(p.final, "uni_Depth");
            p.finalDof = glGetUniformLocation(p.final, "uni_Dof");
            p.finalHdr = glGetUniformLocation(p.final, "uni_Hdr");
            p.brightHdr = glGetUniformLocation(p.bright, "uni_Hdr");
            GetLogger()->Info("Post-processing: on (FXAA, bloom, grade, vignette)\n");
        }
        else
            GetLogger()->Error("Post-processing: off (shaders failed); the scene is copied to the screen as before\n");
        if (m_mode == 0) glUseProgram(m_normalProgram);
        else if (m_mode == 1) glUseProgram(m_interfaceProgram);
        else glUseProgram(m_shadowProgram);
    }
    if (!p.ok) return false;

    int w = source->GetWidth(), h = source->GetHeight();
    bool bloom = params.bloom > 0.001f;
    glActiveTexture(GL_TEXTURE0);
    // (the resolve below needs the same format on both sides; the glow's small targets hold light above white too)
    const int hdr = params.hdr;
    bool ok = PostResize(p.scene, w, h, hdr);
    if (bloom)
    {
        for (int i = 0; i < 2; i++) ok = PostResize(p.q[i], w / 4, h / 4, hdr) && PostResize(p.e[i], w / 8, h / 8, hdr) && ok;
    }
    if (!ok)
    {
        p.ok = false;
        GetLogger()->Error("Post-processing: off (framebuffer incomplete)\n");
        glBindTexture(GL_TEXTURE_2D, m_currentTextures[0].id);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        return false;
    }

    // the scene (resolved if multisampled) -> a texture
    glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<CGLFramebuffer*>(source)->GetFBO());
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, p.scene.fbo);
    // (the scene is finished: its depth is not kept, and after the copy neither are its colour samples)
    PostDiscard(GL_READ_FRAMEBUFFER, false, true);
    glBlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    PostDiscard(GL_READ_FRAMEBUFFER, true, false);

    const bool depthTest = m_acDepthTest, blend = m_acBlend, cull = m_acCull;     // not glIsEnabled: see m_acBlend
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glDepthMask(GL_FALSE);
    GLuint vao = m_currentVAO;
    glBindVertexArray(p.vao);

    if (bloom)
    {
        glUseProgram(p.bright);
        glUniform1i(p.brightScene, 0);
        glUniform4f(p.brightParams, 1.0f / w, 1.0f / h, params.bloomThreshold, 0.12f);
        glUniform4f(p.brightHdr, hdr != 0 ? 1.0f : 0.0f, params.exposure, 0.0f, 0.0f);
        glBindTexture(GL_TEXTURE_2D, p.scene.tex);
        PostPass(&p.q[0], w, h);

        glUseProgram(p.blur);
        glUniform1i(p.blurScene, 0);
        glUniform4f(p.blurParams, 1.0f / p.q[0].w, 0.0f, 0.0f, 0.0f);
        glBindTexture(GL_TEXTURE_2D, p.q[0].tex);
        PostPass(&p.q[1], w, h);
        glUniform4f(p.blurParams, 0.0f, 1.0f / p.q[0].h, 0.0f, 0.0f);
        glBindTexture(GL_TEXTURE_2D, p.q[1].tex);
        PostPass(&p.q[0], w, h);
        // the wide glow: the blurred 1/4 image blurred again at 1/8 size, twice as wide
        glUniform4f(p.blurParams, 2.0f / p.e[0].w, 0.0f, 0.0f, 0.0f);
        glBindTexture(GL_TEXTURE_2D, p.q[0].tex);
        PostPass(&p.e[1], w, h);
        glUniform4f(p.blurParams, 0.0f, 2.0f / p.e[0].h, 0.0f, 0.0f);
        glBindTexture(GL_TEXTURE_2D, p.e[1].tex);
        PostPass(&p.e[0], w, h);
    }

    glUseProgram(p.final);
    glUniform1i(p.finalScene, 0);
    glUniform1i(p.finalBloom, 1);
    glUniform1i(p.finalBloomWide, 2);
    glUniform4f(p.finalParams, 1.0f / w, 1.0f / h, bloom ? params.bloom : 0.0f, params.fxaa ? 1.0f : 0.0f);
    glUniform4f(p.finalHdr, hdr != 0 ? 1.0f : 0.0f, params.exposure, params.shoulder, 0.0f);
    glUniform4f(p.finalGrade, params.contrast, params.saturation, params.vignette, params.splitTone);
    // depth of field: the background blurs behind a close subject (needs this frame's depth texture)
    bool dof = params.dofFocus > 0.0f && params.dofRadius > 0.0f && g_depth.ok && g_depth.fresh && g_depth.w == w && g_depth.h == h;
    g_depth.fresh = false;
    glUniform1i(p.finalDepth, 3);
    glUniform4f(p.finalDof, g_depth.invNear, g_depth.invFar, dof ? params.dofFocus : 0.0f, params.dofRadius);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, bloom ? p.q[0].tex : p.scene.tex);
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, bloom ? p.e[0].tex : p.scene.tex);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, p.scene.tex);
    PostPass(nullptr, w, h);

    // back to the device's state
    for (int i = 0; i < 3 && i < static_cast<int>(m_currentTextures.size()); i++)
    {
        glActiveTexture(GL_TEXTURE0 + i);
        glBindTexture(GL_TEXTURE_2D, m_currentTextures[i].id);
    }
    glActiveTexture(GL_TEXTURE0);
    glBindVertexArray(vao);
    if (m_mode == 0) glUseProgram(m_normalProgram);
    else if (m_mode == 1) glUseProgram(m_interfaceProgram);
    else glUseProgram(m_shadowProgram);
    if (depthTest) glEnable(GL_DEPTH_TEST);
    if (blend) glEnable(GL_BLEND);
    if (cull) glEnable(GL_CULL_FACE);
    glDepthMask(m_acDepthMask ? GL_TRUE : GL_FALSE);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, w, h);
    return true;
}

bool CGL33Device::LookSky(const LookSkyParams& params)
{
    static bool tried = false;
    static GLuint program = 0, skyVao = 0;
    static GLint uRight = -1, uUp = -1, uFwd = -1, uSun = -1, uEye = -1, uFog = -1, uMode = -1;
    if (!tried)
    {
        tried = true;
        program = PostProgram("shaders/gl33/fs_post_sky.glsl");
        if (program != 0)
        {
            glGenVertexArrays(1, &skyVao);
            uRight = glGetUniformLocation(program, "uni_Right");
            uUp = glGetUniformLocation(program, "uni_Up");
            uFwd = glGetUniformLocation(program, "uni_Fwd");
            uSun = glGetUniformLocation(program, "uni_Sun");
            uEye = glGetUniformLocation(program, "uni_Eye");
            uFog = glGetUniformLocation(program, "uni_Fog");
            uMode = glGetUniformLocation(program, "uni_Mode");
        }
    }
    if (program == 0) return false;

    const bool depthTest = m_acDepthTest, blend = m_acBlend, cull = m_acCull;     // not glIsEnabled: see m_acBlend
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glDepthMask(GL_FALSE);
    GLuint vao = m_currentVAO;
    glBindVertexArray(skyVao);
    glUseProgram(program);
    glUniform4f(uRight, params.right[0], params.right[1], params.right[2], params.farSea);
    glUniform4f(uUp, params.up[0], params.up[1], params.up[2], params.volcano);
    glUniform4f(uFwd, params.fwd[0], params.fwd[1], params.fwd[2], params.skyFoot);
    glUniform4f(uSun, params.sun[0], params.sun[1], params.sun[2], params.time);
    if (uEye >= 0) glUniform4f(uEye, params.eye[0], params.eye[1], params.eye[2], params.water);
    if (uFog >= 0) glUniform4f(uFog, params.fogStart, params.fogEnd, params.hdrMax, params.dither ? 1.0f : 0.0f);
    if (uMode >= 0) glUniform4f(uMode, params.plain ? 1.0f : 0.0f, params.horizon[0], params.horizon[1], params.horizon[2]);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(vao);
    if (m_mode == 0) glUseProgram(m_normalProgram);
    else if (m_mode == 1) glUseProgram(m_interfaceProgram);
    else glUseProgram(m_shadowProgram);
    if (depthTest) glEnable(GL_DEPTH_TEST);
    if (blend) glEnable(GL_BLEND);
    if (cull) glEnable(GL_CULL_FACE);
    glDepthMask(m_acDepthMask ? GL_TRUE : GL_FALSE);
    return true;
}

// Autocolobot look 2 for phones: the ground's noise as a texture on unit 4 (fs_post_noise.glsl draws it, once;
// fs_normal.glsl uni_LookNoise reads it where uni_LookQ.x is 2). False = not available: the shader computes it.
bool CGL33Device::LookNoise()
{
    static bool tried = false, ok = false;
    if (tried) return ok;
    tried = true;
    const int SIZE = 512;
    GLuint program = PostProgram("shaders/gl33/fs_post_noise.glsl");
    if (program != 0)
    {
        GLuint tex = 0, fbo = 0, noiseVao = 0;
        glGenTextures(1, &tex);
        glGenFramebuffers(1, &fbo);
        glGenVertexArrays(1, &noiseVao);
        glActiveTexture(GL_TEXTURE4);
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, SIZE, SIZE, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        GLint bound = 0;     // (once: the scene's framebuffer is bound when the engine asks)
        glGetIntegerv(GL_FRAMEBUFFER_BINDING, &bound);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE)
        {
            const bool depthTest = m_acDepthTest, blend = m_acBlend, cull = m_acCull;
            glDisable(GL_DEPTH_TEST);
            glDisable(GL_BLEND);
            glDisable(GL_CULL_FACE);
            glDepthMask(GL_FALSE);
            GLuint vao = m_currentVAO;
            glBindVertexArray(noiseVao);
            glUseProgram(program);
            GLint viewport[4];
            glGetIntegerv(GL_VIEWPORT, viewport);
            glViewport(0, 0, SIZE, SIZE);
            glDrawArrays(GL_TRIANGLES, 0, 3);
            glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
            glGenerateMipmap(GL_TEXTURE_2D);
            glBindVertexArray(vao);
            if (depthTest) glEnable(GL_DEPTH_TEST);
            if (blend) glEnable(GL_BLEND);
            if (cull) glEnable(GL_CULL_FACE);
            glDepthMask(m_acDepthMask ? GL_TRUE : GL_FALSE);
            glUseProgram(m_normalProgram);
            glUniform1i(glGetUniformLocation(m_normalProgram, "uni_LookNoise"), 4);
            ok = true;
            GetLogger()->Info("Look: the ground's noise as a texture (%d x %d)\n", SIZE, SIZE);
        }
        else
            GetLogger()->Error("Look: no noise texture (framebuffer incomplete); the shader computes the noise\n");
        glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(bound));
        glDeleteFramebuffers(1, &fbo);
        glDeleteVertexArrays(1, &noiseVao);
        glDeleteProgram(program);
        glActiveTexture(GL_TEXTURE0);
    }
    if (m_mode == 0) glUseProgram(m_normalProgram);
    else if (m_mode == 1) glUseProgram(m_interfaceProgram);
    else glUseProgram(m_shadowProgram);
    return ok;
}

// Autocolobot look 2: the ground's map as a texture on unit 5 (fs_normal.glsl uni_LookMap). Half floats (the
// normals of smooth snow need more than 8 bits), filtered, with mip levels made here (a float texture cannot be
// relied on as a render target in WebGL 2, which glGenerateMipmap would need).
bool CGL33Device::LookGroundMap(const float* rgba, int size)
{
    static GLuint tex = 0;
    if (rgba == nullptr || size <= 0) return false;
    if (!m_acBatch.empty()) AcBatchFlush();
    if (tex == 0) glGenTextures(1, &tex);
    glActiveTexture(GL_TEXTURE5);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    std::vector<float> level(rgba, rgba + static_cast<size_t>(size) * size * 4), next;
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);     // (left at the last loaded image's width by CreateTexture)
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    int lod = 0;
    for (int s = size; ; s /= 2, lod++)
    {
        glTexImage2D(GL_TEXTURE_2D, lod, GL_RGBA16F, s, s, 0, GL_RGBA, GL_FLOAT, level.data());
        if (s <= 1) break;
        const int h = s / 2;
        next.resize(static_cast<size_t>(h) * h * 4);
        for (int y = 0; y < h; y++)
            for (int x = 0; x < h; x++)
                for (int c = 0; c < 4; c++)
                    next[(x + y * h) * 4 + c] = 0.25f * (level[(2 * x + 2 * y * s) * 4 + c] + level[(2 * x + 1 + 2 * y * s) * 4 + c]
                                                       + level[(2 * x + (2 * y + 1) * s) * 4 + c] + level[(2 * x + 1 + (2 * y + 1) * s) * 4 + c]);
        level.swap(next);
    }
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, lod);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glActiveTexture(GL_TEXTURE0);
    glUseProgram(m_normalProgram);
    glUniform1i(glGetUniformLocation(m_normalProgram, "uni_LookMap"), 5);
    if (m_mode == 1) glUseProgram(m_interfaceProgram);
    else if (m_mode == 2) glUseProgram(m_shadowProgram);
    GetLogger()->Info("Look: the ground's map as a texture (%d x %d)\n", size, size);
    return true;
}

bool CGL33Device::LookDepthPass(CFramebuffer* scene, const LookDepthParams& params)
{
    DepthState& p = g_depth;
    if (scene == nullptr || scene->IsDefault()) return false;
    if (!p.tried)
    {
        p.tried = true;
        p.aoProgram = PostProgram("shaders/gl33/fs_post_ao.glsl");
        p.blurProgram = PostProgram("shaders/gl33/fs_post_aoblur.glsl");
        p.upProgram = PostProgram("shaders/gl33/fs_post_aoup.glsl");
        p.ok = p.aoProgram != 0 && p.blurProgram != 0 && p.upProgram != 0;
        if (p.ok)
        {
            glGenVertexArrays(1, &p.vao);
            p.aoDepth = glGetUniformLocation(p.aoProgram, "uni_Depth");
            p.aoParams = glGetUniformLocation(p.aoProgram, "uni_Params");
            p.aoParams2 = glGetUniformLocation(p.aoProgram, "uni_Params2");
            p.blurScene = glGetUniformLocation(p.blurProgram, "uni_Scene");
            p.upScene = glGetUniformLocation(p.upProgram, "uni_Scene");
            p.upDepth = glGetUniformLocation(p.upProgram, "uni_Depth");
            p.upParams = glGetUniformLocation(p.upProgram, "uni_Params");
            glUseProgram(m_normalProgram);
            glUniform1i(glGetUniformLocation(m_normalProgram, "uni_LookDepth"), 3);
            GetLogger()->Info("Depth pass: on (ambient occlusion, soft particles, water thickness)\n");
        }
        else
            GetLogger()->Error("Depth pass: off (shaders failed)\n");
        if (m_mode == 0) glUseProgram(m_normalProgram);
        else if (m_mode == 1) glUseProgram(m_interfaceProgram);
        else glUseProgram(m_shadowProgram);
    }
    if (!p.ok) return false;

    int w = scene->GetWidth(), h = scene->GetHeight();
    GLuint sceneFbo = static_cast<CGLFramebuffer*>(scene)->GetFBO();
    glActiveTexture(GL_TEXTURE0);
    if (p.depthFbo == 0 || p.w != w || p.h != h)
    {
        if (p.depthTex == 0) glGenTextures(1, &p.depthTex);
        if (p.depthFbo == 0) glGenFramebuffers(1, &p.depthFbo);
        glBindTexture(GL_TEXTURE_2D, p.depthTex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, w, h, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_NONE);
        glBindFramebuffer(GL_FRAMEBUFFER, p.depthFbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, p.depthTex, 0);
        GLenum none = GL_NONE;
        glDrawBuffers(1, &none);
        glReadBuffer(GL_NONE);
        p.w = w;
        p.h = h;
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE || !PostResize(p.ao, w / 2, h / 2) || !PostResize(p.ao2, w / 2, h / 2))
        {
            p.ok = false;
            GetLogger()->Error("Depth pass: off (framebuffer incomplete)\n");
            glBindTexture(GL_TEXTURE_2D, m_currentTextures[0].id);
            glBindFramebuffer(GL_FRAMEBUFFER, sceneFbo);
            return false;
        }
    }

    // the scene's depth (resolved if multisampled) -> a texture
    glBindFramebuffer(GL_READ_FRAMEBUFFER, sceneFbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, p.depthFbo);
    glBlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_DEPTH_BUFFER_BIT, GL_NEAREST);

    if (params.ao > 0.001f)
    {
        const bool depthTest = m_acDepthTest, blend = m_acBlend, cull = m_acCull;     // not glGet*: see m_acBlend
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_BLEND);
        glDisable(GL_CULL_FACE);
        glDepthMask(GL_FALSE);
        GLuint vao = m_currentVAO;
        glBindVertexArray(p.vao);

        glUseProgram(p.aoProgram);
        glUniform1i(p.aoDepth, 0);
        glUniform4f(p.aoParams, params.invNear, params.invFar, params.tanX, params.tanY);
        glUniform4f(p.aoParams2, params.aoRadius, params.ao, 1.0f / w, 1.0f / h);
        glBindTexture(GL_TEXTURE_2D, p.depthTex);
        PostPass(&p.ao, w, h);

        // blurred at its own (half) size, then brought to the scene's size and multiplied into it. (Until 2026-12-21
        // the blur ran at the scene's size, 33 texture reads per pixel: over half of what look 2 cost the GPU.)
        glUseProgram(p.blurProgram);
        glUniform1i(p.blurScene, 0);
        glBindTexture(GL_TEXTURE_2D, p.ao.tex);
        PostPass(&p.ao2, w, h);

        glUseProgram(p.upProgram);
        glUniform1i(p.upScene, 0);
        glUniform1i(p.upDepth, 1);
        glUniform4f(p.upParams, params.invNear, params.invFar, 0.0f, 0.0f);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, p.depthTex);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, p.ao2.tex);
        glEnable(GL_BLEND);
        glBlendFunc(GL_ZERO, GL_SRC_COLOR);
        glBindFramebuffer(GL_FRAMEBUFFER, sceneFbo);
        glViewport(0, 0, w, h);
        glDrawArrays(GL_TRIANGLES, 0, 3);

        glBlendFunc(m_acBlendSrc, m_acBlendDst);
        if (!blend) glDisable(GL_BLEND);
        if (depthTest) glEnable(GL_DEPTH_TEST);
        if (cull) glEnable(GL_CULL_FACE);
        glDepthMask(m_acDepthMask ? GL_TRUE : GL_FALSE);
        glBindVertexArray(vao);
        if (m_mode == 0) glUseProgram(m_normalProgram);
        else if (m_mode == 1) glUseProgram(m_interfaceProgram);
        else glUseProgram(m_shadowProgram);
        for (int i = 0; i < 2 && i < static_cast<int>(m_currentTextures.size()); i++)
        {
            glActiveTexture(GL_TEXTURE0 + i);
            glBindTexture(GL_TEXTURE_2D, m_currentTextures[i].id);
        }
    }

    p.invNear = params.invNear;
    p.invFar = params.invFar;
    p.fresh = true;

    // the depth texture stays on unit 3 for the rest of the scene (fs_normal.glsl: uni_LookDepth)
    glActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_2D, p.depthTex);
    glActiveTexture(GL_TEXTURE0);
    glBindFramebuffer(GL_FRAMEBUFFER, sceneFbo);
    glViewport(0, 0, w, h);
    return true;
}

} // namespace Gfx
