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


#include "ui/controls/interface.h"

#include "app/app.h"

#include "level/robotmain.h"

#include "ui/controls/button.h"
#include "ui/controls/check.h"
#include "ui/controls/color.h"
#include "ui/controls/control.h"
#include "ui/controls/edit.h"
#include "ui/controls/editvalue.h"
#include "ui/controls/enumslider.h"
#include "ui/controls/group.h"
#include "ui/controls/image.h"
#include "ui/controls/key.h"
#include "ui/controls/label.h"
#include "ui/controls/list.h"
#include "ui/controls/map.h"
#include "ui/controls/scroll.h"
#include "ui/controls/shortcut.h"
#include "ui/controls/slider.h"
#include "ui/controls/target.h"
#include "ui/controls/window.h"

#include <boost/range/adaptor/reversed.hpp>

#include <algorithm>
#include <cmath>


namespace Ui
{


CInterface::CInterface()
{
    m_event  = CApplication::GetInstancePointer()->GetEventQueue();
    m_engine = Gfx::CEngine::GetInstancePointer();
}

// Object's destructor.

CInterface::~CInterface()
{
}


// Purge all controls.

void CInterface::Flush()
{
    for (auto& control : m_controls)
    {
        control.reset();
    }
}

int CInterface::GetNextFreeControl()
{
    for (int i = 10; i < static_cast<int>(m_controls.size()) - 1; i++)
    {
        if (m_controls[i] == nullptr)
            return i;
    }
    return -1;
}

template <typename ControlClass>
ControlClass* CInterface::CreateControl(Math::Point pos, Math::Point dim, int icon, EventType eventMsg)
{
    if (eventMsg == EVENT_NULL)
        eventMsg = GetUniqueEventType();

    int index = GetNextFreeControl();
    if (index < 0)
        return nullptr;

    auto control = MakeUnique<ControlClass>();
    control->Create(pos, dim, icon, eventMsg);
    auto* controlPtr = control.get();
    m_controls[index] = std::move(control);
    return controlPtr;
}


// Creates a new button.

CWindow* CInterface::CreateWindows(Math::Point pos, Math::Point dim, int icon, EventType eventMsg)
{
    if (eventMsg == EVENT_NULL)
        eventMsg = GetUniqueEventType();

    int index = -1;
    switch (eventMsg)
    {
        case EVENT_WINDOW0: index = 0; break;
        case EVENT_WINDOW1: index = 1; break;
        case EVENT_WINDOW2: index = 2; break;
        case EVENT_WINDOW3: index = 3; break;
        case EVENT_WINDOW4: index = 4; break;
        case EVENT_WINDOW5: index = 5; break;
        case EVENT_WINDOW6: index = 6; break;
        case EVENT_WINDOW7: index = 7; break;
        case EVENT_WINDOW8: index = 8; break;
        case EVENT_WINDOW9: index = 9; break;
        case EVENT_TOOLTIP: index = m_controls.size() - 1; break;
        default: index = GetNextFreeControl(); break;
    }

    if (index < 0)
        return nullptr;

    auto window = MakeUnique<CWindow>();
    window->Create(pos, dim, icon, eventMsg);
    auto* windowPtr = window.get();
    m_controls[index] = std::move(window);
    return windowPtr;
}

// Creates a new button.

CButton* CInterface::CreateButton(Math::Point pos, Math::Point dim, int icon, EventType eventMsg)
{
    return CreateControl<CButton>(pos, dim, icon, eventMsg);
}

// Creates a new button.

CColor* CInterface::CreateColor(Math::Point pos, Math::Point dim, int icon, EventType eventMsg)
{
    return CreateControl<CColor>(pos, dim, icon, eventMsg);
}

// Creates a new button.

CCheck* CInterface::CreateCheck(Math::Point pos, Math::Point dim, int icon, EventType eventMsg)
{
    return CreateControl<CCheck>(pos, dim, icon, eventMsg);
}

// Creates a new button.

CKey* CInterface::CreateKey(Math::Point pos, Math::Point dim, int icon, EventType eventMsg)
{
    return CreateControl<CKey>(pos, dim, icon, eventMsg);
}

// Creates a new button.

CGroup* CInterface::CreateGroup(Math::Point pos, Math::Point dim, int icon, EventType eventMsg)
{
    return CreateControl<CGroup>(pos, dim, icon, eventMsg);
}

// Creates a new button.

CImage* CInterface::CreateImage(Math::Point pos, Math::Point dim, int icon, EventType eventMsg)
{
    return CreateControl<CImage>(pos, dim, icon, eventMsg);
}

// Creates a new label.

CLabel* CInterface::CreateLabel(Math::Point pos, Math::Point dim, int icon, EventType eventMsg, std::string name)
{
    CLabel* pc = CreateControl<CLabel>(pos, dim, icon, eventMsg);
    if (pc != nullptr)
        pc->SetName(name);
    return pc;
}

// Creates a new pave editable.

CEdit* CInterface::CreateEdit(Math::Point pos, Math::Point dim, int icon, EventType eventMsg)
{
    return CreateControl<CEdit>(pos, dim, icon, eventMsg);
}

// Creates a new pave editable.

CEditValue* CInterface::CreateEditValue(Math::Point pos, Math::Point dim, int icon, EventType eventMsg)
{
    CEditValue* ev = CreateControl<CEditValue>(pos, dim, icon, eventMsg);
    ev->SetInterface(this);
    return ev;
}

// Creates a new lift.

CScroll* CInterface::CreateScroll(Math::Point pos, Math::Point dim, int icon, EventType eventMsg)
{
    return CreateControl<CScroll>(pos, dim, icon, eventMsg);
}

// Creates a new cursor.

CSlider* CInterface::CreateSlider(Math::Point pos, Math::Point dim, int icon, EventType eventMsg)
{
    return CreateControl<CSlider>(pos, dim, icon, eventMsg);
}

CEnumSlider* CInterface::CreateEnumSlider(Math::Point pos, Math::Point dim, int icon, EventType eventMsg)
{
    return CreateControl<CEnumSlider>(pos, dim, icon, eventMsg);
}

// Creates a new list.
// if expand is less then zero, then the list would try to use expand's absolute value,
// and try to scale items to some size, so that dim of the list would not change after
// adjusting

CList* CInterface::CreateList(Math::Point pos, Math::Point dim, int icon, EventType eventMsg, float expand)
{
    if (eventMsg == EVENT_NULL)
        eventMsg = GetUniqueEventType();

    int index = GetNextFreeControl();
    if (index < 0)
        return nullptr;

    auto list = MakeUnique<CList>();
    list->Create(pos, dim, icon, eventMsg, expand);
    auto* listPtr = list.get();
    m_controls[index] = std::move(list);
    return listPtr;
}

// Creates a new shortcut.

CShortcut* CInterface::CreateShortcut(Math::Point pos, Math::Point dim, int icon, EventType eventMsg)
{
    return CreateControl<CShortcut>(pos, dim, icon, eventMsg);
}

// Creates a new target.

CTarget* CInterface::CreateTarget(Math::Point pos, Math::Point dim, int icon, EventType eventMsg)
{
    return CreateControl<CTarget>(pos, dim, icon, eventMsg);
}

// Creates a new map.

CMap* CInterface::CreateMap(Math::Point pos, Math::Point dim, int icon, EventType eventMsg)
{
    return CreateControl<CMap>(pos, dim, icon, eventMsg);
}

// Removes a control.

bool CInterface::DeleteControl(EventType eventMsg)
{
    for (auto& control : m_controls)
    {
        if (control != nullptr &&
            eventMsg == control->GetEventType())
        {
            control.reset();
            return true;
        }
    }
    return false;
}

// Gives a control.

CControl* CInterface::SearchControl(EventType eventMsg)
{
    for (auto& control : m_controls)
    {
        if (control != nullptr &&
            eventMsg == control->GetEventType())
        {
            return control.get();
        }
    }
    return nullptr;
}

// Autocolobot: where a top-level control is drawn (interface.h): x' = v[0]*x + v[2], y' = v[1]*y + v[3], its texts
// scaled by v[4]; false = where its layout says.
bool CInterface::AcView(CControl* control, float* v)
{
    v[0] = v[1] = v[4] = 1.0f; v[2] = v[3] = 0.0f;
    if (control == nullptr) return false;
    const EventType id = control->GetEventType();
    const Math::Point pos = control->GetPos(), dim = control->GetDim();
    if (id == EVENT_WINDOW5 || id == EVENT_WINDOW9 || id == EVENT_WINDOW4)   // a menu's screen, a dialog, the SatCom: as large as fits, up to m_acMenu
    {
        if (m_acMenu <= 1.0f || dim.x <= 0.0f || dim.y <= 0.0f) return false;
        const float k = std::min(m_acMenu, std::min(1.0f / dim.x, 1.0f / dim.y));
        if (k <= 1.001f) return false;
        v[0] = v[1] = v[4] = k;
        // about its own middle, then pushed back inside the screen
        v[2] = (pos.x + dim.x * 0.5f) * (1.0f - k);
        v[3] = (pos.y + dim.y * 0.5f) * (1.0f - k);
        if (k * pos.x + v[2] < 0.0f) v[2] = -k * pos.x;
        if (k * (pos.x + dim.x) + v[2] > 1.0f) v[2] = 1.0f - k * (pos.x + dim.x);
        if (k * pos.y + v[3] < 0.0f) v[3] = -k * pos.y;
        if (k * (pos.y + dim.y) + v[3] > 1.0f) v[3] = 1.0f - k * (pos.y + dim.y);
        return true;
    }
    if (id == EVENT_TOOLTIP)   // a tooltip: its letters as large as a menu's, inside the screen
    {
        const float k = std::min(m_acMenu, 1.4f);
        if (k <= 1.001f || dim.x <= 0.0f || dim.y <= 0.0f || k * dim.x > 1.0f) return false;
        v[0] = v[1] = v[4] = k;
        v[2] = (pos.x + dim.x * 0.5f) * (1.0f - k);
        v[3] = pos.y * (1.0f - k);
        if (k * pos.x + v[2] < 0.0f) v[2] = -k * pos.x;
        if (k * (pos.x + dim.x) + v[2] > 1.0f) v[2] = 1.0f - k * (pos.x + dim.x);
        if (k * (pos.y + dim.y) + v[3] > 1.0f) v[3] = 1.0f - k * (pos.y + dim.y);
        return true;
    }
    if (id == EVENT_AC_CHEATLIST || id == EVENT_AC_CHEATCLOSE) return false;   // the list of cheat codes and its button stay together
    if (m_acScale == 1.0f && m_acScaleX == 1.0f) return false;
    int ax, ay;   // what it holds on to: -1 the left or bottom edge, 0 the middle, 1 the right or top edge
    if (id == EVENT_WINDOW0) { ax = -1; ay = -1; }        // the object's bar
    else if (id == EVENT_WINDOW1) { ax = 1; ay = -1; }    // the map
    else if (id == EVENT_WINDOW2) { ax = 0; ay = 1; }     // the messages
    else if ((id >= EVENT_WINDOW3 && id <= EVENT_WINDOW9) || id == EVENT_TOOLTIP) return false;
    else
    {
        if (dim.y > 0.5f) return false;
        ay = (pos.y + dim.y * 0.5f >= 0.5f) ? 1 : -1;
        ax = (pos.x + dim.x * 0.5f >= 0.5f) ? 1 : -1;
    }
    // The bar, the map and the messages are scaled across by m_acScaleX. The shortcuts and the other loose buttons
    // are small squares already on a wide screen: they grow across as they grow up.
    const bool loose = !(id >= EVENT_WINDOW0 && id <= EVENT_WINDOW2);
    v[0] = loose ? m_acScale : m_acScaleX;
    v[1] = m_acScale;
    v[2] = ax < 0 ? 0.0f : (ax > 0 ? 1.0f - v[0] : 0.5f * (1.0f - v[0]));
    v[3] = ay < 0 ? 0.0f : 1.0f - m_acScale;
    if (m_acHudText > 0.0f) v[4] = m_acHudText;
    else
    {
        // letters a fifth larger than a 4:3 layout as wide as this has them (the HUD's texts have the room), never
        // higher than the rows grew
        const Math::IntPoint size = m_engine->GetWindowSize();
        const float diag = std::sqrt(static_cast<float>(size.x) * size.x + static_cast<float>(size.y) * size.y);
        v[4] = std::min(m_acScale, v[0] * 1.25f * (diag > 0.0f ? size.x / diag : 0.8f) * 1.2f);
    }
    return true;
}

void CInterface::AcSetScale(float scale)
{
    m_acScale = scale < 0.4f ? 0.4f : (scale > 2.5f ? 2.5f : scale);
}

float CInterface::AcGetScale()
{
    return m_acScale;
}

void CInterface::AcSetScaleX(float scale)
{
    m_acScaleX = scale < 0.4f ? 0.4f : (scale > 2.5f ? 2.5f : scale);
}

void CInterface::AcSetHudText(float scale)
{
    m_acHudText = scale <= 0.0f ? 0.0f : (scale < 0.4f ? 0.4f : (scale > 2.5f ? 2.5f : scale));
}

void CInterface::AcSetMenu(float scale)
{
    m_acMenu = scale < 1.0f ? 1.0f : (scale > 2.5f ? 2.5f : scale);
}

Math::Point CInterface::AcUnwarp(EventType id, Math::Point pos)
{
    float v[5];
    if (AcView(SearchControl(id), v)) { pos.x = (pos.x - v[2]) / v[0]; pos.y = (pos.y - v[3]) / v[1]; }
    return pos;
}

// Where a point of the top-level control `id`'s layout is drawn (the page's tests ask: acweb_ui_place)
Math::Point CInterface::AcPlace(EventType id, Math::Point pos)
{
    float v[5];
    if (AcView(SearchControl(id), v)) { pos.x = pos.x * v[0] + v[2]; pos.y = pos.y * v[1] + v[3]; }
    return pos;
}

// What is on the screen, one line per visible control: its event number, its class, the rectangle it is drawn in
// (left, top, width, height in parts of the canvas, from the top left corner), enabled 0/1, its name. A window's
// own controls follow it. Read only (acweb_ui_dump: the page's tests find and measure buttons with it).
void CInterface::AcDump(std::string &out)
{
    for (auto& control : m_controls)
    {
        if (control == nullptr) continue;
        float v[5];
        AcView(control.get(), v);
        control->AcDump(out, v);
    }
}

int CInterface::AcKindAt(Math::Point pos)
{
    for (auto& control : boost::adaptors::reverse(m_controls))
    {
        if (control == nullptr) continue;
        float v[5];
        Math::Point p = pos;
        if (AcView(control.get(), v)) { p.x = (p.x - v[2]) / v[0]; p.y = (p.y - v[3]) / v[1]; }
        int kind = control->AcKindAt(p);
        if (kind != 0) return kind;
    }
    return 0;
}

// Management of an event.

bool CInterface::EventProcess(const Event &event)
{
    if (event.type == EVENT_MOUSE_MOVE || event.type == EVENT_MOUSE_BUTTON_DOWN || event.type == EVENT_MOUSE_BUTTON_UP)
    {
        m_engine->SetMouseType(Gfx::ENG_MOUSE_NORM);
    }

    // Autocolobot: with the HUD's scale on, a warped control gets the mouse position taken back to its own layout
    // (and the event gets its own back after). Original: the loop's body is the two lines calling EventProcess.
    const Math::Point mousePos = event.mousePos;
    for (auto& control : boost::adaptors::reverse(m_controls))
    {
        if (control != nullptr && control->TestState(STATE_ENABLE))
        {
            float v[5];
            bool warp = AcView(control.get(), v);
            if (warp) const_cast<Event&>(event).mousePos = Math::Point((mousePos.x - v[2]) / v[0], (mousePos.y - v[3]) / v[1]);
            bool go = control->EventProcess(event);
            if (warp) const_cast<Event&>(event).mousePos = mousePos;
            if (! go)
                return false;
        }
    }

    return true;
}


// Gives the tooltip binding to the window.

bool CInterface::GetTooltip(Math::Point pos, std::string &name)
{
    for (auto& control : boost::adaptors::reverse(m_controls))
    {
        if (control != nullptr)
        {
            float v[5];
            Math::Point p = pos;
            if (AcView(control.get(), v)) { p.x = (p.x - v[2]) / v[0]; p.y = (p.y - v[3]) / v[1]; }   // Autocolobot: a placed control. Original: pos.
            if (control->GetTooltip(p, name))
                return true;
        }
    }
    return false;
}


// Draws all buttons.

void CInterface::Draw()
{
    for (auto& control : m_controls)
    {
        if (control != nullptr)
        {
            float v[5];
            bool warp = AcView(control.get(), v);   // Autocolobot: a placed control. Original: control->Draw() only.
            if (warp) m_engine->AcInterfaceView(v[0], v[1], v[2], v[3], v[4]);
            control->Draw();
            if (warp) m_engine->AcInterfaceView(1.0f, 1.0f, 0.0f, 0.0f, 1.0f);
        }
    }
}

void CInterface::SetFocus(CControl* focusControl)
{
    for (auto& control : m_controls)
    {
        if (control != nullptr)
        {
            control->SetFocus(focusControl);
        }
    }
}


} // namespace Ui
