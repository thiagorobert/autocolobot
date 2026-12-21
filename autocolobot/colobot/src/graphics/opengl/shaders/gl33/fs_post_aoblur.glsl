/*
 * Autocolobot (GPLv3, as the engine): look 2, ambient occlusion, the blur: 3 x 3 at the occlusion's own (half) size,
 * weighted by depth so it does not cross edges. The occlusion's noise (interleaved gradient noise, fs_post_ao.glsl)
 * is even over any 3 x 3 block. In and out: r = occlusion, g and b = depth (16 bits of the far plane).
 */

// FRAGMENT SHADER - POST AO BLUR
#version 330 core

uniform sampler2D uni_Scene;       // the occlusion and its depth, half size

in vec2 v_uv;
out vec4 out_FragColor;

void main()
{
    ivec2 c = ivec2(gl_FragCoord.xy), last = textureSize(uni_Scene, 0) - 1;
    vec4 m = texelFetch(uni_Scene, c, 0);
    float zc = m.g + m.b / 255.0f;
    float sum = 0.0f, wsum = 0.0f;
    for (int y = -1; y <= 1; y++)
    {
        for (int x = -1; x <= 1; x++)
        {
            vec4 s = texelFetch(uni_Scene, clamp(c + ivec2(x, y), ivec2(0), last), 0);
            float w = max(0.0f, 1.0f - abs(s.g + s.b / 255.0f - zc) / (0.04f * zc + 0.0004f)) + 0.001f;
            sum += s.r * w;
            wsum += w;
        }
    }
    out_FragColor = vec4(sum / wsum, m.g, m.b, 1.0f);
}
