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


#include "object/task/task.h"



class CTaskFire : public CForegroundTask
{
public:
    CTaskFire(COldObject* object);
    ~CTaskFire();

    bool        EventProcess(const Event &event) override;

    Error       Start(float delay);
    Error       IsEnded() override;
    bool        Abort() override;
    bool        IsPilot() override;

    //! Autocolobot (log only): fire() bursts ended normally so far, those that ended with no bullet, and the
    //! bullets emitted by the "a fire() always fires" rule (a burst's last step, no bullet before)
    static int  AcBursts() { return s_acBursts; }
    static int  AcEmptyBursts() { return s_acEmpty; }
    static int  AcLateBullets() { return s_acLate; }

protected:
    static int  s_acBursts;
    static int  s_acEmpty;
    static int  s_acLate;
    int         m_acBullets = 0;     // Autocolobot (log only): bullets of this burst
    bool        m_bFired = false;    // Autocolobot: this burst has emitted a bullet (see EventProcess)
    float       m_delay = 0.0f;
    float       m_progress = 0.0f;
    bool        m_bError = false;
    bool        m_bRay = false;
    bool        m_bOrganic = false;
    float       m_time = 0.0f;
    float       m_speed = 0.0f;
    float       m_lastParticle = 0.0f;
    float       m_lastSound = 0.0f;
    int     m_soundChannel = 0;
};
