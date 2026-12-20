/*
 * Autocolobot (GPLv3, as the engine): the half-size ambient occlusion, blurred (4 x 4 taps that stop at depth
 * edges) and multiplied into the scene. See CGL33Device::LookDepthPass.
 */

// FRAGMENT SHADER - POST AO BLUR
#version 330 core

uniform sampler2D uni_Scene;       // the occlusion, half size
uniform highp sampler2D uni_Depth;
uniform vec4 uni_Params;           // x = 1/near, y = 1/far, zw = occlusion texel size

in vec2 v_uv;
out vec4 out_FragColor;

float Z(vec2 uv) { return 1.0f / mix(uni_Params.x, uni_Params.y, texture(uni_Depth, uv).r); }

void main()
{
    float zc = Z(v_uv);
    float sum = 0.0f, wsum = 0.0f;
    for (int y = 0; y < 4; y++)
    {
        for (int x = 0; x < 4; x++)
        {
            vec2 uv = v_uv + (vec2(float(x), float(y)) - 1.5f) * uni_Params.zw;
            float w = max(0.0f, 1.0f - abs(Z(uv) - zc) / (0.04f * zc + 0.5f)) + 0.001f;
            sum += texture(uni_Scene, uv).r * w;
            wsum += w;
        }
    }
    float ao = sum / wsum;
    // shadowed creases lean cool, as the rest of the look's shadows
    out_FragColor = vec4(mix(vec3(0.80f, 0.88f, 1.06f) * ao, vec3(1.0f), ao), 1.0f);
}
