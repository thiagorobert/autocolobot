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

#include "common/system/system_other.h"

#ifdef __EMSCRIPTEN__
#include "common/logger.h"

#include <emscripten.h>
#endif


void CSystemUtilsOther::Init()
{
}

SystemDialogResult CSystemUtilsOther::SystemDialog(SystemDialogType type, const std::string& title, const std::string& message)
{
#ifdef __EMSCRIPTEN__
    // Autocolobot web: no console to answer from (reading stdin would open a browser prompt()).
    // Log it and answer OK. Only used for fatal errors.
    GetLogger()->Error("%s: %s\n", title.c_str(), message.c_str());
    return SDR_OK;
#else
    return ConsoleSystemDialog(type, title, message);
#endif
}

void CSystemUtilsOther::GetCurrentTimeStamp(SystemTimeStamp* stamp)
{
    stamp->sdlTicks = SDL_GetTicks();
#ifdef __EMSCRIPTEN__
    stamp->ms = emscripten_get_now();
#endif
}

long long int CSystemUtilsOther::TimeStampExactDiff(SystemTimeStamp* before, SystemTimeStamp* after)
{
#ifdef __EMSCRIPTEN__
    return static_cast<long long>((after->ms - before->ms) * 1000000.0); // Autocolobot web: ms -> ns
#else
    return (after->sdlTicks - before->sdlTicks) * 1000000ll;
#endif
}

void CSystemUtilsOther::Usleep(int usec)
{
    SDL_Delay(usec / 1000); // close enough
}
