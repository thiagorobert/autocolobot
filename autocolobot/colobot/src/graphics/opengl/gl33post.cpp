/*
 * Autocolobot (2026-12-19): post-processing of the 3D scene for the GL 3.3 / WebGL 2 device
 * (CGL33Device::PostProcess): the scene framebuffer (resolved if multisampled) -> bright pass at 1/4 size ->
 * gaussian blur (1/4 and 1/8 size) -> the final pass to the screen (FXAA, bloom, grade, vignette, dither).
 * Shaders: shaders/gl33/vs_post.glsl, fs_post_*.glsl. Render only. The interface is drawn after it, untouched.
 */

#include "graphics/opengl/gl33device.h"

#include "common/logger.h"

#include "graphics/opengl/glframebuffer.h"
#include "graphics/opengl/glutil.h"

namespace Gfx
{

namespace
{
struct PostTarget
{
    GLuint fbo = 0, tex = 0;
    int w = 0, h = 0;
};

struct PostState
{
    bool tried = false, ok = false;
    GLuint vao = 0;
    GLuint bright = 0, blur = 0, final = 0;
    GLint brightScene = -1, brightParams = -1;
    GLint blurScene = -1, blurParams = -1;
    GLint finalScene = -1, finalBloom = -1, finalBloomWide = -1, finalParams = -1, finalGrade = -1;
    PostTarget scene, q[2], e[2];   // full size; 1/4 ping-pong; 1/8 ping-pong
};
PostState g_post;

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

bool PostResize(PostTarget& t, int w, int h)
{
    w = w < 1 ? 1 : w;
    h = h < 1 ? 1 : h;
    if (t.fbo != 0 && t.w == w && t.h == h) return true;
    if (t.tex == 0) glGenTextures(1, &t.tex);
    if (t.fbo == 0) glGenFramebuffers(1, &t.fbo);
    glBindTexture(GL_TEXTURE_2D, t.tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindFramebuffer(GL_FRAMEBUFFER, t.fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t.tex, 0);
    bool ok = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    t.w = w;
    t.h = h;
    return ok;
}

void PostPass(const PostTarget* target, int screenW, int screenH)
{
    glBindFramebuffer(GL_FRAMEBUFFER, target != nullptr ? target->fbo : 0);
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
    bool ok = PostResize(p.scene, w, h);
    if (bloom)
    {
        for (int i = 0; i < 2; i++) ok = PostResize(p.q[i], w / 4, h / 4) && PostResize(p.e[i], w / 8, h / 8) && ok;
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
    glBlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);

    GLboolean depthTest = glIsEnabled(GL_DEPTH_TEST), blend = glIsEnabled(GL_BLEND), cull = glIsEnabled(GL_CULL_FACE);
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
    glUniform4f(p.finalGrade, params.contrast, params.saturation, params.vignette, params.splitTone);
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
    glDepthMask(GL_TRUE);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, w, h);
    return true;
}

} // namespace Gfx
