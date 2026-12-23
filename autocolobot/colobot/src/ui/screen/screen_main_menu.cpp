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

#include "ui/screen/screen_main_menu.h"

#include "app/app.h"

#include "common/logger.h"
#include "common/restext.h"

#include "level/parser/parser.h"

#include "sound/sound.h"

#include "ui/controls/button.h"
#include "ui/controls/group.h"
#include "ui/controls/interface.h"
#include "ui/controls/label.h"
#include "ui/controls/window.h"

#include "ui/screen/screen_setup.h"

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

extern "C" { bool g_acLevelsStock = false; }   // Autocolobot (web): see EVENT_INTERFACE_USER below; set by acweb_levels

namespace Ui
{

CScreenMainMenu::CScreenMainMenu()
{
}

void CScreenMainMenu::CreateInterface()
{
    CWindow*        pw;
    CLabel*         pl;
    CButton*        pb;
    CGroup*         pg;
    Math::Point     pos, ddim;
    std::string     name;

    if (AcTouchLayout())   // Autocolobot (a phone held sideways): the same buttons in two columns. Original: no such test.
    {
        CreateInterfaceTouch();
        return;
    }

    pos.x  = 0.35f;
    pos.y  = 0.10f;
    ddim.x = 0.30f;
    ddim.y = 0.80f;
    pw = m_interface->CreateWindows(pos, ddim, 10, EVENT_WINDOW5);

    GetResource(RES_TEXT, RT_TITLE_APPNAME, name);
    pw->SetName(name);

    pos.x  = 0.35f;
    pos.y  = 0.60f;
    ddim.x = 0.30f;
    ddim.y = 0.30f;
    pw->CreateGroup(pos, ddim, 5, EVENT_INTERFACE_GLINTl);  // orange corner
    pos.x  = 0.35f;
    pos.y  = 0.10f;
    ddim.x = 0.30f;
    ddim.y = 0.30f;
    pw->CreateGroup(pos, ddim, 4, EVENT_INTERFACE_GLINTr);  // blue corner

    ddim.x = 0.20f;
    pos.x = 0.40f;
    ddim.y = dim.y*2.0f;
    pos.y = oy+sy*9.5f;
    pg = pw->CreateGroup(pos, ddim, 23, EVENT_LABEL1);  // missions + freegame
    pg->SetState(STATE_SHADOW);
    ddim.y = dim.y*2.95f;
    pos.y = oy+sy*6.7f;
    pg = pw->CreateGroup(pos, ddim, 24, EVENT_LABEL1);  // exercises + challenges
    pg->SetState(STATE_SHADOW);
    ddim.y = dim.y*1.6f;
    pos.y = oy+sy*3.4f;
    pg = pw->CreateGroup(pos, ddim, 25, EVENT_LABEL1);  // change player + settings
    pg->SetState(STATE_SHADOW);
    ddim.y = dim.y*1.2f;
    pos.y = oy+sy*1.9f;
    pg = pw->CreateGroup(pos, ddim, 26, EVENT_LABEL1);  // quit
    pg->SetState(STATE_SHADOW);

    ddim.x = 0.18f;
    ddim.y = dim.y*0.8f;
    pos.x = 0.41f;

    pos.y = oy+sy*10.5f;
    pb = pw->CreateButton(pos, ddim, -1, EVENT_INTERFACE_MISSION);
    pb->SetState(STATE_SHADOW);

    pos.y = oy+sy*9.6f;
    pb = pw->CreateButton(pos, ddim, -1, EVENT_INTERFACE_FREE);
    pb->SetState(STATE_SHADOW);

    pos.y = oy+sy*8.6f;
    pb = pw->CreateButton(pos, ddim, -1, EVENT_INTERFACE_TRAINER);
    pb->SetState(STATE_SHADOW);

    pos.y = oy+sy*7.7f;
    pb = pw->CreateButton(pos, ddim, -1, EVENT_INTERFACE_DEFI);
    pb->SetState(STATE_SHADOW);

    pos.y = oy+sy*6.8f;
    pb = pw->CreateButton(pos, ddim, -1, EVENT_INTERFACE_CODE_BATTLES);
    pb->SetState(STATE_SHADOW);

    pos.y = oy+sy*5.8f;
    pb = pw->CreateButton(pos, ddim, -1, EVENT_INTERFACE_USER);
    pb->SetState(STATE_SHADOW);
    try
    {
        CLevelParser levelParser("levels/custom/config.txt");
        if (levelParser.Exists())
        {
            levelParser.Load();
            CLevelParserLine* line = levelParser.Get("Button");
            if (line->GetParam("name")->IsDefined())
                pb->SetName(line->GetParam("name")->AsString());
            if (line->GetParam("tooltip")->IsDefined())
                pb->SetTooltip(line->GetParam("tooltip")->AsString());
        }
    }
    catch (CLevelParserException& e)
    {
        GetLogger()->Error("Failed loading userlevel button name: %s\n", e.what());
    }

    ddim.y = dim.y*0.5f;
    pos.y = oy+sy*4.35f;
    pb = pw->CreateButton(pos, ddim, -1, EVENT_INTERFACE_NAME);
    pb->SetState(STATE_SHADOW);

    ddim.y = dim.y*0.75f;
    pos.y = oy+sy*3.5f;
    pb = pw->CreateButton(pos, ddim, -1, EVENT_INTERFACE_SETUP);
    pb->SetState(STATE_SHADOW);

    ddim.y = dim.y*1;
    pos.y = oy+sy*2.0f;
    pb = pw->CreateButton(pos, ddim, -1, EVENT_INTERFACE_QUIT);
    pb->SetState(STATE_SHADOW);

    pos.x  = 0.40f;
    ddim.x = 0.20f;
    pos.y  =  26.0f/480.0f;
    ddim.y =  12.0f/480.0f;
    pg = pw->CreateGroup(pos, ddim, 1, EVENT_LABEL1);
    pg->SetState(STATE_SHADOW);
    pos.y -=  5.0f/480.0f;
    pl = pw->CreateLabel(pos, ddim, 0, EVENT_LABEL1, "TerranovaTeam");
    pl->SetFontType(Gfx::FONT_STUDIO);
    pl->SetFontSize(Gfx::FONT_SIZE_SMALL);

    // SatCom button
    pos.x = ox+sx*4.3f;
    pos.y = oy+sy*4.3f;
    ddim.x = dim.x*1.2f;
    ddim.y = dim.y*1.2f;
    pb = pw->CreateButton(pos, ddim, 128+60, EVENT_INTERFACE_SATCOM);
    pb->SetState(STATE_SHADOW);

    SetBackground("textures/interface/interface.png");
    CreateVersionDisplay();
}

// Autocolobot (web): the page says that fingers play (index.html: Module.acwebTouchLayout). Asked when the screen is
// made, so the first screen has it too.
bool CScreenMainMenu::AcTouchLayout()
{
#ifdef __EMSCRIPTEN__
    return EM_ASM_INT({ return (typeof Module !== 'undefined' && Module.acwebTouchLayout) ? 1 : 0; }) != 0;
#else
    return false;
#endif
}

// Autocolobot: the main menu for a finger. The stock menu is one column of nine buttons in 0.8 of the screen's
// height: on a phone held sideways each is ~25 CSS px high, and the column cannot be drawn larger. Here the same
// buttons (same events, names and tooltips) stand in two columns of five rows, each a full 34 rows high, in a window
// 0.56 of the height: the interface draws it 1.5 times larger (Ui::CInterface::AcSetMenu) and it still fits.
void CScreenMainMenu::CreateInterfaceTouch()
{
    CWindow*        pw;
    CLabel*         pl;
    CButton*        pb;
    Math::Point     pos, ddim;
    std::string     name;

    const float left = 0.18f, bottom = 0.22f, width = 0.64f, height = 0.56f;
    pos = Math::Point(left, bottom);
    ddim = Math::Point(width, height);
    pw = m_interface->CreateWindows(pos, ddim, 10, EVENT_WINDOW5);
    GetResource(RES_TEXT, RT_TITLE_APPNAME, name);
    pw->SetName(name);

    ddim = Math::Point(width * 0.5f, height * 0.5f);
    pw->CreateGroup(Math::Point(left, bottom + height * 0.5f), ddim, 5, EVENT_INTERFACE_GLINTl);  // orange corner
    pw->CreateGroup(Math::Point(left + width * 0.5f, bottom), ddim, 4, EVENT_INTERFACE_GLINTr);   // blue corner

    const float colX[2] = { left + 18.0f/640.0f, left + width - (18.0f + 180.0f)/640.0f };
    const float rowY0 = bottom + height - (30.0f + 8.0f + 34.0f)/480.0f, rowStep = 42.0f/480.0f;
    ddim = Math::Point(180.0f/640.0f, 34.0f/480.0f);
    const EventType buttons[2][5] =
    {
        { EVENT_INTERFACE_MISSION, EVENT_INTERFACE_FREE, EVENT_INTERFACE_TRAINER, EVENT_INTERFACE_DEFI, EVENT_INTERFACE_CODE_BATTLES },
        { EVENT_INTERFACE_USER, EVENT_INTERFACE_NAME, EVENT_INTERFACE_SETUP, EVENT_INTERFACE_SATCOM, EVENT_INTERFACE_QUIT },
    };
    for (int col = 0; col < 2; col++)
    {
        for (int row = 0; row < 5; row++)
        {
            pos = Math::Point(colX[col], rowY0 - rowStep * row);
            if (buttons[col][row] == EVENT_INTERFACE_SATCOM)
            {
                // the SatCom's own picture, as wide as it is high on a 4:3 layout, in the middle of its place
                Math::Point d(46.0f/640.0f, 34.0f/480.0f);
                pb = pw->CreateButton(Math::Point(pos.x + (ddim.x - d.x) * 0.5f, pos.y), d, 128+60, EVENT_INTERFACE_SATCOM);
            }
            else
            {
                pb = pw->CreateButton(pos, ddim, -1, buttons[col][row]);
            }
            pb->SetState(STATE_SHADOW);
            if (buttons[col][row] == EVENT_INTERFACE_USER)
            {
                try
                {
                    CLevelParser levelParser("levels/custom/config.txt");
                    if (levelParser.Exists())
                    {
                        levelParser.Load();
                        CLevelParserLine* line = levelParser.Get("Button");
                        if (line->GetParam("name")->IsDefined())
                            pb->SetName(line->GetParam("name")->AsString());
                        if (line->GetParam("tooltip")->IsDefined())
                            pb->SetTooltip(line->GetParam("tooltip")->AsString());
                    }
                }
                catch (CLevelParserException& e)
                {
                    GetLogger()->Error("Failed loading userlevel button name: %s\n", e.what());
                }
            }
        }
    }

    pos = Math::Point(0.40f, bottom + 4.0f/480.0f);
    ddim = Math::Point(0.20f, 12.0f/480.0f);
    pl = pw->CreateLabel(pos, ddim, 0, EVENT_LABEL1, "TerranovaTeam");
    pl->SetFontType(Gfx::FONT_STUDIO);
    pl->SetFontSize(Gfx::FONT_SIZE_SMALL);

    SetBackground("textures/interface/interface.png");
    CreateVersionDisplay();
}

bool CScreenMainMenu::EventProcess(const Event &event)
{
    switch (event.type)
    {
        case EVENT_KEY_DOWN:
            if ( event.GetData<KeyEventData>()->key == KEY(ESCAPE) )
            {
            m_eventQueue->AddEvent(Event(EVENT_QUIT));

//                m_sound->Play(SOUND_TZOING);
//                m_main->ChangePhase(PHASE_QUIT_SCREEN);
//                return false;
            }
            return true;
            break;

        case EVENT_INTERFACE_QUIT:
            m_sound->Play(SOUND_TZOING);
            m_main->ChangePhase(PHASE_QUIT_SCREEN);
            break;

        case EVENT_INTERFACE_TRAINER:
            m_main->SetLevel(LevelCategory::Exercises, 0, 0);
            m_main->ChangePhase(PHASE_LEVEL_LIST);
            break;

        case EVENT_INTERFACE_DEFI:
            m_main->SetLevel(LevelCategory::Challenges, 0, 0);
            m_main->ChangePhase(PHASE_LEVEL_LIST);
            break;

        case EVENT_INTERFACE_MISSION:
            m_main->SetLevel(LevelCategory::Missions, 0, 0);
            m_main->ChangePhase(PHASE_LEVEL_LIST);
            break;

        case EVENT_INTERFACE_FREE:
            m_main->SetLevel(LevelCategory::FreeGame, 0, 0);
            m_main->ChangePhase(PHASE_LEVEL_LIST);
            break;

        case EVENT_INTERFACE_CODE_BATTLES:
            m_main->SetLevel(LevelCategory::CodeBattles, 0, 0);
            m_main->ChangePhase(PHASE_LEVEL_LIST);
            break;

        case EVENT_INTERFACE_USER:
#ifdef __EMSCRIPTEN__
            // Autocolobot (web): the page shows its list of community levels first (index.html: Module.acwebLevels;
            // each is fetched when the player asks for it). acweb_levels with a chapter to open sets g_acLevelsStock:
            // the stock list opens, once.
            if (!g_acLevelsStock && EM_ASM_INT({ return (typeof Module !== 'undefined' && Module.acwebLevels && Module.acwebLevels()) ? 1 : 0; }) != 0) break;
            g_acLevelsStock = false;
#endif
            m_main->SetLevel(LevelCategory::CustomLevels, 0, 0);
            m_main->ChangePhase(PHASE_LEVEL_LIST);
            break;

        case EVENT_INTERFACE_SETUP:
            if (CScreenSetup::AcPageOptions()) break;   // Autocolobot (web, a finger): the page's short options
            m_main->ChangePhase(CScreenSetup::GetTab());
            break;

        case EVENT_INTERFACE_NAME:
            m_main->ChangePhase(PHASE_PLAYER_SELECT);
            break;

        case EVENT_INTERFACE_SATCOM:
            m_main->ChangePhase(PHASE_SATCOM);
            break;

        default:
            return true;
    }
    return false;
}

} // namespace Ui
