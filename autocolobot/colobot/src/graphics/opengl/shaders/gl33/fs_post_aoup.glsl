/*
 * Autocolobot (GPLv3, as the engine): look 2, ambient occlusion, the last step: the blurred half-size occlusion
 * brought to the scene's size (its 4 nearest texels, weighted by how close their depth is to this pixel's, so a
 * unit's darkening does not bleed over its outline) and multiplied into the scene.
 */

// FRAGMENT SHADER - POST AO UPSAMPLE
#version 330 core

uniform sampler2D uni_Scene;       // the blurred occlusion and its depth, half size
uniform highp sampler2D uni_Depth; // the scene's depth
uniform vec4 uni_Params;           // x = 1/near, y = 1/far

in vec2 v_uv;
out vec4 out_FragColor;

void main()
{
    float zc = uni_Params.y / mix(uni_Params.x, uni_Params.y, texelFetch(uni_Depth, ivec2(gl_FragCoord.xy), 0).r);   // fraction of the far plane
    vec2 q = gl_FragCoord.xy * 0.5f - 0.5f;
    ivec2 b = ivec2(floor(q)), last = textureSize(uni_Scene, 0) - 1;
    vec2 f = q - vec2(b);
    float sum = 0.0f, wsum = 0.0f;
    for (int i = 0; i < 4; i++)
    {
        ivec2 o = ivec2(i & 1, i >> 1);
        vec4 s = texelFetch(uni_Scene, clamp(b + o, ivec2(0), last), 0);
        float w = (o.x == 1 ? f.x : 1.0f - f.x) * (o.y == 1 ? f.y : 1.0f - f.y)
                * (max(0.0f, 1.0f - abs(s.g + s.b / 255.0f - zc) / (0.04f * zc + 0.0004f)) + 0.001f);
        sum += s.r * w;
        wsum += w;
    }
    float ao = sum / max(wsum, 0.000001f);
    // shadowed creases lean cool, as the rest of the look's shadows
    out_FragColor = vec4(mix(vec3(0.80f, 0.88f, 1.06f) * ao, vec3(1.0f), ao), 1.0f);
}
