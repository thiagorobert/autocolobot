/*
 * Autocolobot (GPLv3, as the engine): post-processing, a full-screen triangle from gl_VertexID.
 */

// VERTEX SHADER - POST
#version 330 core

out vec2 v_uv;

void main()
{
    vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
    v_uv = p;
    gl_Position = vec4(p * 2.0f - 1.0f, 0.0f, 1.0f);
}
