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

#include "app/controller.h"


#include "common/make_unique.h"

#include "app/app.h"
#include "level/player_profile.h"
#include "level/robotmain.h"

#include "common/logger.h"
#include "object/object_manager.h"
#include "object/object.h"



CController::CController()
{
    m_main = MakeUnique<CRobotMain>();
}

CController::~CController()
{
}

CRobotMain* CController::GetRobotMain()
{
    return m_main.get();
}

void CController::StartApp()
{
    m_main->ChangePhase(PHASE_PLAYER_SELECT);
}

void CController::StartGame(LevelCategory cat, int chap, int lvl)
{
    // Autocolobot: --runscene in autocolobot mode (--autocolobot / COLOBOT_AUTOCOLOBOT=1) always loads
    // the manually saved volcano game (its data.sav names the level), whatever the scene. Without the
    // switch: the stock behaviour, the named level.
    if (!CApplication::GetInstancePointer()->IsAutocolobotMode())
    {
        m_main->SetLevel(cat, chap, lvl);
        m_main->ChangePhase(PHASE_SIMUL);
        return;
    }

    // Skips intro (see StartApp above).
    auto savedir = "savegame/thiago/saveTropica3";
    m_main->GetPlayerProfile()->LoadScene(savedir);

    //m_main->m_camera->SetType(static_cast<Gfx::CameraType>(4));
    m_main->SetCodeBattleSpectatorMode(false);
    //m_main->m_engine->SetRenderInterface(false);
    //m_main->ToggleAutocolobot();

    GetLogger()->Info("Autocolobot identifying all objects:\n");
    for (CObject* object : CObjectManager::GetInstancePointer()->GetAllObjects())
    {
        GetLogger()->Info("** object: %d\n", object->GetType());
    }
}

void CController::ProcessEvent(Event& event)
{
    m_main->ProcessEvent(event);
}
