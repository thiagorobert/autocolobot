/*
 * Autocolobot look settings (2026-12-19): named float knobs of the renderer's look (lighting level, post
 * effects), render only. Start values come from the environment: COLOBOT_LOOK=<level> (the knob "look") and
 * COLOBOT_LOOKSET="name=value,name=value"; the web page changes them at run time (Module._acweb_look).
 * Knobs: look (0 stock shading, 1 the duel's lighting), post (0 off, 1 grade + vignette, 2 + FXAA + bloom),
 * bloom, vignette, saturation, contrast, fxaa.
 * Look 2 (2026-12-20; "look" >= 2, needs "post" >= 1 for the depth pass): sky (1 = the look's own sky), depth (1 = the
 * mid-scene depth pass: soft particles, water thickness), ao (occlusion strength, 0 = off; post 2 only), aoradius
 * (world units), dof (1 = depth of field on close shots), dofradius (pixels at 1080p), fxlights (1 = shots and
 * explosions light the scene), fxsmoke (1 = a destroyed unit's flash, shock ring, smoke and scorch mark).
 */

#pragma once

#include <string>

namespace Gfx
{
float LookGet(const std::string& name, float def);
void LookSet(const std::string& name, float value);
}
