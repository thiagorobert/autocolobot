/*
 * Autocolobot look settings (2026-12-19): named float knobs of the renderer's look (lighting level, post
 * effects), render only. Start values come from the environment: COLOBOT_LOOK=<level> (the knob "look") and
 * COLOBOT_LOOKSET="name=value,name=value"; the web page changes them at run time (Module._acweb_look).
 * Knobs: look (0 stock shading, 1 the duel's lighting), post (0 off, 1 grade + vignette, 2 + FXAA + bloom),
 * bloom, vignette, saturation, contrast, fxaa.
 */

#pragma once

#include <string>

namespace Gfx
{
float LookGet(const std::string& name, float def);
void LookSet(const std::string& name, float value);
}
