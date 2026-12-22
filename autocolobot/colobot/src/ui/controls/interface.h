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

#pragma once

#include "common/event.h"

#include "math/point.h"

#include <array>
#include <memory>
#include <string>

namespace Gfx
{
class CEngine;
} // namespace Gfx

namespace Ui
{

class CButton;
class CCheck;
class CColor;
class CControl;
class CEdit;
class CEditValue;
class CEnumSlider;
class CGroup;
class CImage;
class CKey;
class CLabel;
class CList;
class CMap;
class CScroll;
class CShortcut;
class CSlider;
class CTarget;
class CWindow;

const int MAXCONTROL = 100;

class CInterface
{
public:
    CInterface();
    ~CInterface();

    bool        EventProcess(const Event &event);
    bool        GetTooltip(Math::Point pos, std::string &name);

    void        Flush();
    CButton*    CreateButton(Math::Point pos, Math::Point dim, int icon, EventType eventMsg);
    CColor*     CreateColor(Math::Point pos, Math::Point dim, int icon, EventType eventMsg);
    CCheck*     CreateCheck(Math::Point pos, Math::Point dim, int icon, EventType eventMsg);
    CKey*       CreateKey(Math::Point pos, Math::Point dim, int icon, EventType eventMsg);
    CGroup*     CreateGroup(Math::Point pos, Math::Point dim, int icon, EventType eventMsg);
    CImage*     CreateImage(Math::Point pos, Math::Point dim, int icon, EventType eventMsg);
    CEdit*      CreateEdit(Math::Point pos, Math::Point dim, int icon, EventType eventMsg);
    CEditValue* CreateEditValue(Math::Point pos, Math::Point dim, int icon, EventType eventMsg);
    CScroll*    CreateScroll(Math::Point pos, Math::Point dim, int icon, EventType eventMsg);
    CSlider*    CreateSlider(Math::Point pos, Math::Point dim, int icon, EventType eventMsg);
    CEnumSlider* CreateEnumSlider(Math::Point pos, Math::Point dim, int icon, EventType eventMsg);
    CShortcut*  CreateShortcut(Math::Point pos, Math::Point dim, int icon, EventType eventMsg);
    CTarget*    CreateTarget(Math::Point pos, Math::Point dim, int icon, EventType eventMsg);
    CMap*       CreateMap(Math::Point pos, Math::Point dim, int icon, EventType eventMsg);

    CWindow*    CreateWindows(Math::Point pos, Math::Point dim, int icon, EventType eventMsg);
    CList*      CreateList(Math::Point pos, Math::Point dim, int icon, EventType eventMsg, float expand=1.2f);
    CLabel*     CreateLabel(Math::Point pos, Math::Point dim, int icon, EventType eventMsg, std::string name);

    bool        DeleteControl(EventType eventMsg);
    CControl*   SearchControl(EventType eventMsg);

    void        Draw();

    void        SetFocus(CControl* focusControl);

    // Autocolobot (phones): where the top-level controls are drawn. The engine lays its interface out in a fixed 4:3
    // space stretched over the window: on a phone held sideways a button is wide enough and half as high as a finger.
    //  - The in-game HUD (the object's bar, the map, the shortcuts, the messages) is scaled by AcSetScaleX across and
    //    AcSetScale up, each part holding on to its own edge or corner of the screen (the bar bottom left, the map
    //    bottom right, the shortcuts and messages the top).
    //  - A menu's screen and a dialog (EVENT_WINDOW5, EVENT_WINDOW9) are drawn as large as the screen holds, at most
    //    AcSetMenu times, the same across and up.
    // Texts are never stretched: they keep their place and their letters grow the same in both directions (for the
    // HUD by AcSetHudText; 0 = worked out from the two scales). Mouse positions are taken back the same way. The
    // program editor and the SatCom fill the screen and are not touched. All 1 = the original.
    void        AcSetScale(float scale);
    float       AcGetScale();
    void        AcSetScaleX(float scale);
    void        AcSetHudText(float scale);
    void        AcSetMenu(float scale);
    //! A mouse position as the top-level control `id` lays itself out (the inverse of its placement)
    Math::Point AcUnwarp(EventType id, Math::Point pos);
    //! Where a point of the top-level control `id`'s layout is drawn
    Math::Point AcPlace(EventType id, Math::Point pos);
    //! What is on the screen (interface.cpp)
    void        AcDump(std::string &out);
    //! What a finger at pos would touch (CControl::AcKindAt), 0 = the world
    int         AcKindAt(Math::Point pos);

protected:
    bool        AcView(CControl* control, float* v);
    float       m_acScale = 1.0f, m_acScaleX = 1.0f, m_acHudText = 0.0f, m_acMenu = 1.0f;

    int GetNextFreeControl();

    template <typename ControlClass>
    ControlClass* CreateControl(Math::Point pos, Math::Point dim, int icon, EventType eventMsg);

    CEventQueue* m_event;
    Gfx::CEngine* m_engine;
    std::array<std::unique_ptr<CControl>, MAXCONTROL> m_controls;
};


} // namespace Ui
