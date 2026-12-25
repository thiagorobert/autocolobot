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


#include "graphics/engine/particle.h"

#include "app/app.h"

#include "common/logger.h"

#include "graphics/core/device.h"

#include "graphics/engine/engine.h"
#include "graphics/engine/look.h"
#include "graphics/engine/terrain.h"
#include "graphics/engine/text.h"
#include "graphics/engine/water.h"

#include "level/robotmain.h"

#include "math/geometry.h"

#include "object/object.h"
#include "object/object_manager.h"

#include "object/interface/damageable_object.h"
#include "object/interface/destroyable_object.h"
#include "object/interface/transportable_object.h"

#include "object/subclass/shielder.h"

#include "sound/sound.h"

#include "common/acrules.h"

#include <algorithm>
#include <cstring>


// Graphics module namespace
namespace Gfx
{


const float FOG_HSUP    = 10.0f;
const float FOG_HINF    = 100.0f;

// Autocolobot (2026-12-12): every random draw of the particle system (the simulation in FrameParticle, a particle's
// spin when created, the sparks particles spawn) comes from its own generator (Math::VisualRand), not rand(): how
// many draws a step makes depends on which particles live, and that differs between a game with a window and a
// headless one (codebattle README §4l: one smoke particle lived a step longer at t=1.9 s, one wind draw more per
// step). On rand() that shifted the game's and CBOT's random numbers; now the same seed plays the same game in both.
// The particles that hit objects (the guns' PARTIGUN*, the phazer's PARTITRACK11) draw only their wind drift here,
// at wind sensitivity 0. Original: Math::Rand() and rand().
static float PartRand()
{
    return Math::VisualRand(Math::VisualStream::Particle);
}


//! Check if an object is a destroyable enemy
static bool IsAlien(ObjectType type)
{
    return ( type == OBJECT_ANT      ||
             type == OBJECT_SPIDER   ||
             type == OBJECT_BEE      ||
             type == OBJECT_WORM     ||
             type == OBJECT_MOTHER   ||
             type == OBJECT_NEST     ||
             type == OBJECT_BULLET   ||
             type == OBJECT_EGG      ||
             type == OBJECT_MOBILEtg ||
             type == OBJECT_TEEN28   ||
             type == OBJECT_TEEN31   );
}

CParticle::CParticle(CEngine* engine)
    : m_engine(engine)
{
    std::fill_n(m_frameUpdate, SH_MAX, true);
}

CParticle::~CParticle()
{
}

void CParticle::SetDevice(CDevice* device)
{
    m_device = device;
}

void CParticle::FlushParticle()
{
    for (int i = 0; i < MAXPARTICULE*MAXPARTITYPE; i++)
        m_particle[i].used = false;

    for (int i = 0; i < MAXPARTITYPE; i++)
    {
        for (int j = 0; j < SH_MAX; j++)
        {
            m_totalInterface[i][j] = 0;
        }
    }

    for (int i = 0; i < MAXTRACK; i++)
        m_track[i].used = false;

    m_wheelTraceTotal = 0;
    m_wheelTraceIndex = 0;

    for (int i = 0; i < SH_MAX; i++)
        m_frameUpdate[i] = true;

    m_fogTotal = 0;
    m_exploGunCounter = 0;
}

void CParticle::FlushParticle(int sheet)
{
    for (int i = 0; i < MAXPARTICULE*MAXPARTITYPE; i++)
    {
        if (!m_particle[i].used) continue;
        if (m_particle[i].sheet != sheet) continue;

        m_particle[i].used = false;
    }

    for (int i = 0; i < MAXPARTITYPE; i++)
        m_totalInterface[i][sheet] = 0;

    for (int i = 0; i < MAXTRACK; i++)
        m_track[i].used = false;

    if (sheet == SH_WORLD)
    {
        m_wheelTraceTotal = 0;
        m_wheelTraceIndex = 0;
    }
}


//! Returns file name of the effect effectNN.png, with NN = number
static void NameParticle(std::string &name, int num)
{
         if (num == 1)  name = "effect00.png";
    else if (num == 2)  name = "effect01.png";
    else if (num == 3)  name = "effect02.png";
    else if (num == 4)  name = "effect03.png";
    else                name = "";
}

//! Returns random letter for use as virus particle
static char RandomLetter()
{
    static std::vector<char> chars;
    if (chars.empty())
    {
        // Add each special character once
        chars.push_back('{');
        chars.push_back('}');
        chars.push_back('(');
        chars.push_back(')');
        chars.push_back('<');
        chars.push_back('>');
        chars.push_back('+');
        chars.push_back('-');
        chars.push_back('=');
        chars.push_back('!');

        // Add each letter once
        for(char c = 'A'; c <= 'Z'; c++) chars.push_back(c);

        // Add each number 4 times
        for(char c = '0'; c <= '9'; c++) for(int i = 0; i < 4; i++) chars.push_back(c);
    }

    return chars[static_cast<size_t>(PartRand()*chars.size()) % chars.size()];   // Autocolobot: was rand()
}

/** Returns the channel of the particle created or -1 on error. */
int CParticle::CreateParticle(Math::Vector pos, Math::Vector speed, Math::Point dim,
                              ParticleType type,
                              float duration, float mass,
                              float windSensitivity, int sheet)
{
    if (m_main == nullptr)
        m_main = CRobotMain::GetInstancePointer();

    int t = -1;
    if ( type == PARTIEXPLOT   ||
         type == PARTIEXPLOO   ||
         type == PARTIMOTOR    ||
         type == PARTIBLITZ    ||
         type == PARTICRASH    ||
         type == PARTIVAPOR    ||
         type == PARTIGAS      ||
         type == PARTIBASE     ||
         type == PARTIFIRE     ||
         type == PARTIFIREZ    ||
         type == PARTIBLUE     ||
         type == PARTIROOT     ||
         type == PARTIRECOVER  ||
         type == PARTIEJECT    ||
         type == PARTISCRAPS   ||
         type == PARTIGUN2     ||
         type == PARTIGUN3     ||
         type == PARTIGUN4     ||
         type == PARTIQUEUE    ||
         type == PARTIORGANIC1 ||
         type == PARTIORGANIC2 ||
         type == PARTIFLAME    ||
         type == PARTIBUBBLE   ||
         type == PARTIERROR    ||
         type == PARTIWARNING  ||
         type == PARTIINFO     ||
         type == PARTISPHERE1  ||
         type == PARTISPHERE2  ||
         type == PARTISPHERE4  ||
         type == PARTISPHERE5  ||
         type == PARTISPHERE6  ||
         type == PARTIPLOUF0   ||
         type == PARTITRACK1   ||
         type == PARTITRACK2   ||
         type == PARTITRACK3   ||
         type == PARTITRACK4   ||
         type == PARTITRACK5   ||
         type == PARTITRACK6   ||
         type == PARTITRACK7   ||
         type == PARTITRACK8   ||
         type == PARTITRACK9   ||
         type == PARTITRACK10  ||
         type == PARTITRACK11  ||
         type == PARTITRACK12  ||
         type == PARTILENS1    ||
         type == PARTILENS2    ||
         type == PARTILENS3    ||
         type == PARTILENS4    ||
         type == PARTIGFLAT    ||
         type == PARTIDROP     ||
         type == PARTIWATER    ||
         type == PARTILIMIT1   ||
         type == PARTILIMIT2   ||
         type == PARTILIMIT3   ||
         type == PARTIEXPLOG1  ||
         type == PARTIEXPLOG2  )
    {
        t = 1;  // effect00
    }
    if ( type == PARTIGLINT   ||
         type == PARTIGLINTb  ||
         type == PARTIGLINTr  ||
         type == PARTITOTO    ||
         type == PARTISELY    ||
         type == PARTISELR    ||
         type == PARTIQUARTZ  ||
         type == PARTIGUNDEL  ||
         type == PARTICONTROL ||
         type == PARTISHOW    ||
         type == PARTICHOC    ||
         type == PARTIFOG4    ||
         type == PARTIFOG5    ||
         type == PARTIFOG6    ||
         type == PARTIFOG7    )
    {
        t = 2;  // effect01
    }
    if ( type == PARTIGUN1    ||
         type == PARTIFLIC    ||
         type == PARTISPHERE0 ||
         type == PARTISPHERE3 ||
         type == PARTIFOG0    ||
         type == PARTIFOG1    ||
         type == PARTIFOG2    ||
         type == PARTIFOG3    )
    {
        t = 3;  // effect02
    }
    if ( type == PARTISMOKE1  ||
         type == PARTISMOKE2  ||
         type == PARTISMOKE3  ||
         type == PARTIBLOOD   ||
         type == PARTIBLOODM  )
    {
        t = 4;  // effect03 (ENG_RSTATE_TTEXTURE_WHITE)
    }
    if ( type == PARTIVIRUS )
    {
        t = 5; // text render
    }
    if (t >= MAXPARTITYPE) return -1;
    if (t == -1) return -1;

    for (int j = 0; j < MAXPARTICULE; j++)
    {
        int i = MAXPARTICULE*t+j;

        if (! m_particle[i].used)
        {
            m_particle[i] = Particle();
            m_particle[i].used      = true;
            m_particle[i].ray       = false;
            m_particle[i].uniqueStamp = m_uniqueStamp++;
            m_particle[i].sheet     = sheet;
            m_particle[i].mass      = mass;
            m_particle[i].duration  = duration;
            m_particle[i].pos       = pos;
            m_particle[i].goal      = pos;
            m_particle[i].speed     = speed;
            m_particle[i].windSensitivity = windSensitivity;
            m_particle[i].dim       = dim;
            m_particle[i].zoom      = 1.0f;
            m_particle[i].angle     = 0.0f;
            m_particle[i].intensity = 1.0f;
            m_particle[i].type      = type;
            m_particle[i].phase     = PARPHSTART;
            m_particle[i].texSup.x  = 0.0f;
            m_particle[i].texSup.y  = 0.0f;
            m_particle[i].texInf.x  = 0.0f;
            m_particle[i].texInf.y  = 0.0f;
            m_particle[i].time      = 0.0f;
            m_particle[i].phaseTime = 0.0f;
            m_particle[i].testTime  = 0.0f;
            m_particle[i].objLink   = nullptr;
            m_particle[i].objFather = nullptr;
            m_particle[i].trackRank = -1;

            m_totalInterface[t][sheet] ++;

            if ( type == PARTIEXPLOT ||
                 type == PARTIEXPLOO )
            {
                m_particle[i].angle = PartRand()*Math::PI*2.0f;
            }

            if ( type == PARTIGUN1 ||
                 type == PARTIGUN4 )
            {
                m_particle[i].testTime = 1.0f;  // impact immediately
            }

            if ( type == PARTIVIRUS )
            {
                m_particle[i].text = RandomLetter();
            }

            if ( type >= PARTIFOG0 &&
                 type <= PARTIFOG7 )
            {
                if (m_fogTotal < MAXPARTIFOG)
                m_fog[m_fogTotal++] = i;
            }

            return i | ((m_particle[i].uniqueStamp&0xffff)<<16);
        }
    }

    return -1;
}

/** Returns the channel of the particle created or -1 on error */
int CParticle::CreateFrag(Math::Vector pos, Math::Vector speed,
                          EngineTriangle *triangle,
                          ParticleType type,
                          float duration, float mass,
                          float windSensitivity, int sheet)
{
    int t = 0;
    for (int j = 0; j < MAXPARTICULE; j++)
    {
        int i = MAXPARTICULE*t+j;

        if (!m_particle[i].used)
        {
            m_particle[i] = Particle();
            m_particle[i].used      = true;
            m_particle[i].ray       = false;
            m_particle[i].uniqueStamp = m_uniqueStamp++;
            m_particle[i].sheet     = sheet;
            m_particle[i].mass      = mass;
            m_particle[i].duration  = duration;
            m_particle[i].pos       = pos;
            m_particle[i].goal      = pos;
            m_particle[i].speed     = speed;
            m_particle[i].windSensitivity = windSensitivity;
            m_particle[i].zoom      = 1.0f;
            m_particle[i].angle     = 0.0f;
            m_particle[i].intensity = 1.0f;
            m_particle[i].type      = type;
            m_particle[i].phase     = PARPHSTART;
            m_particle[i].texSup.x  = 0.0f;
            m_particle[i].texSup.y  = 0.0f;
            m_particle[i].texInf.x  = 0.0f;
            m_particle[i].texInf.y  = 0.0f;
            m_particle[i].time      = 0.0f;
            m_particle[i].phaseTime = 0.0f;
            m_particle[i].testTime  = 0.0f;
            m_particle[i].objLink   = nullptr;
            m_particle[i].objFather = nullptr;
            m_particle[i].trackRank = -1;
            m_triangle[i] = *triangle;

            m_totalInterface[t][sheet] ++;

            Math::Vector    p1;
            p1.x = m_triangle[i].triangle[0].coord.x;
            p1.y = m_triangle[i].triangle[0].coord.y;
            p1.z = m_triangle[i].triangle[0].coord.z;

            Math::Vector p2;
            p2.x = m_triangle[i].triangle[1].coord.x;
            p2.y = m_triangle[i].triangle[1].coord.y;
            p2.z = m_triangle[i].triangle[1].coord.z;

            Math::Vector p3;
            p3.x = m_triangle[i].triangle[2].coord.x;
            p3.y = m_triangle[i].triangle[2].coord.y;
            p3.z = m_triangle[i].triangle[2].coord.z;

            float l1 = Math::Distance(p1, p2);
            float l2 = Math::Distance(p2, p3);
            float l3 = Math::Distance(p3, p1);
            float dx = fabs(Math::Min(l1, l2, l3))*0.5f;
            float dy = fabs(Math::Max(l1, l2, l3))*0.5f;
            p1 = Math::Vector(-dx,  dy, 0.0f);
            p2 = Math::Vector( dx,  dy, 0.0f);
            p3 = Math::Vector(-dx, -dy, 0.0f);

            m_triangle[i].triangle[0].coord.x = p1.x;
            m_triangle[i].triangle[0].coord.y = p1.y;
            m_triangle[i].triangle[0].coord.z = p1.z;

            m_triangle[i].triangle[1].coord.x = p2.x;
            m_triangle[i].triangle[1].coord.y = p2.y;
            m_triangle[i].triangle[1].coord.z = p2.z;

            m_triangle[i].triangle[2].coord.x = p3.x;
            m_triangle[i].triangle[2].coord.y = p3.y;
            m_triangle[i].triangle[2].coord.z = p3.z;

            Math::Vector n(0.0f, 0.0f, -1.0f);

            m_triangle[i].triangle[0].normal.x = n.x;
            m_triangle[i].triangle[0].normal.y = n.y;
            m_triangle[i].triangle[0].normal.z = n.z;

            m_triangle[i].triangle[1].normal.x = n.x;
            m_triangle[i].triangle[1].normal.y = n.y;
            m_triangle[i].triangle[1].normal.z = n.z;

            m_triangle[i].triangle[2].normal.x = n.x;
            m_triangle[i].triangle[2].normal.y = n.y;
            m_triangle[i].triangle[2].normal.z = n.z;

            if (type == PARTIFRAG)
                m_particle[i].angle = PartRand()*Math::PI*2.0f;

            return i | ((m_particle[i].uniqueStamp&0xffff)<<16);
        }
    }

    return -1;
}


/** Returns the channel of the particle created or -1 on error */
int CParticle::CreatePart(Math::Vector pos, Math::Vector speed,
                          ParticleType type,
                          float duration, float mass, float weight,
                          float windSensitivity, int sheet)
{
    int t = 0;
    for (int j = 0; j < MAXPARTICULE; j++)
    {
        int i = MAXPARTICULE*t+j;

        if (!m_particle[i].used)
        {
            m_particle[i] = Particle();
            m_particle[i].used      = true;
            m_particle[i].ray       = false;
            m_particle[i].uniqueStamp = m_uniqueStamp++;
            m_particle[i].sheet     = sheet;
            m_particle[i].mass      = mass;
            m_particle[i].weight    = weight;
            m_particle[i].duration  = duration;
            m_particle[i].pos       = pos;
            m_particle[i].goal      = pos;
            m_particle[i].speed     = speed;
            m_particle[i].windSensitivity = windSensitivity;
            m_particle[i].zoom      = 1.0f;
            m_particle[i].angle     = 0.0f;
            m_particle[i].intensity = 1.0f;
            m_particle[i].type      = type;
            m_particle[i].phase     = PARPHSTART;
            m_particle[i].texSup.x  = 0.0f;
            m_particle[i].texSup.y  = 0.0f;
            m_particle[i].texInf.x  = 0.0f;
            m_particle[i].texInf.y  = 0.0f;
            m_particle[i].time      = 0.0f;
            m_particle[i].phaseTime = 0.0f;
            m_particle[i].testTime  = 0.0f;
            m_particle[i].trackRank = -1;

            m_totalInterface[t][sheet] ++;

            return i | ((m_particle[i].uniqueStamp&0xffff)<<16);
        }
    }

    return -1;
}

/** Returns the channel of the particle created or -1 on error */
int CParticle::CreateRay(Math::Vector pos, Math::Vector goal,
                          ParticleType type, Math::Point dim,
                          float duration, int sheet)
{
    int t = -1;
    if ( type == PARTIRAY1 ||
         type == PARTIRAY2 ||
         type == PARTIRAY3 )
    {
        t = 3;  // effect02
    }
    if (t >= MAXPARTITYPE) return -1;
    if (t == -1) return -1;

    for (int j = 0; j < MAXPARTICULE; j++)
    {
        int i = MAXPARTICULE*t+j;

        if (!m_particle[i].used)
        {
            m_particle[i] = Particle();
            m_particle[i].used      = true;
            m_particle[i].ray       = true;
            m_particle[i].uniqueStamp = m_uniqueStamp++;
            m_particle[i].sheet     = sheet;
            m_particle[i].mass      = 0.0f;
            m_particle[i].duration  = duration;
            m_particle[i].pos       = pos;
            m_particle[i].goal      = goal;
            m_particle[i].speed     = Math::Vector(0.0f, 0.0f, 0.0f);
            m_particle[i].windSensitivity = 0.0f;
            m_particle[i].dim       = dim;
            m_particle[i].zoom      = 1.0f;
            m_particle[i].angle     = 0.0f;
            m_particle[i].intensity = 1.0f;
            m_particle[i].type      = type;
            m_particle[i].phase     = PARPHSTART;
            m_particle[i].texSup.x  = 0.0f;
            m_particle[i].texSup.y  = 0.0f;
            m_particle[i].texInf.x  = 0.0f;
            m_particle[i].texInf.y  = 0.0f;
            m_particle[i].time      = 0.0f;
            m_particle[i].phaseTime = 0.0f;
            m_particle[i].testTime  = 0.0f;
            m_particle[i].objLink   = nullptr;
            m_particle[i].objFather = nullptr;
            m_particle[i].trackRank = -1;

            m_totalInterface[t][sheet] ++;

            return i | ((m_particle[i].uniqueStamp&0xffff)<<16);
        }
    }

    return -1;
}

/** "length" is the length of the tail of drag (in seconds)! */
int CParticle::CreateTrack(Math::Vector pos, Math::Vector speed, Math::Point dim,
                           ParticleType type, float duration, float mass,
                           float length, float width)
{
    // Creates the normal particle.
    int channel = CreateParticle(pos, speed, dim, type, duration, mass, 0.0f, 0);
    if (channel == -1) return -1;

    // Seeks a streak free.
    for (int i = 0; i < MAXTRACK; i++)
    {
        if (!m_track[i].used)  // free?
        {
            int rank = channel;
            if (!CheckChannel(rank)) return -1;
            m_particle[rank].trackRank = i;

            m_track[i].used = true;
            m_track[i].step = (length/duration) / MAXTRACKLEN;
            m_track[i].last = 0.0f;
            m_track[i].intensity = 1.0f;
            m_track[i].width = width;
            m_track[i].posUsed = 1;
            m_track[i].head = 0;
            m_track[i].pos[0] = pos;
            break;
        }
    }

    return channel;
}

void CParticle::CreateWheelTrace(const Math::Vector &p1, const Math::Vector &p2,
                                 const Math::Vector &p3, const Math::Vector &p4,
                                 TraceColor color)
{
    int max = MAXWHEELTRACE;
    int i = m_wheelTraceIndex++;
    if (m_wheelTraceIndex > max)  m_wheelTraceIndex = 0;

    m_wheelTrace[i].color = color;
    m_wheelTrace[i].pos[0] = p1;  // ul
    m_wheelTrace[i].pos[1] = p2;  // dl
    m_wheelTrace[i].pos[2] = p3;  // ur
    m_wheelTrace[i].pos[3] = p4;  // dr

    if (m_terrain == nullptr)
        m_terrain = m_main->GetTerrain();

    m_terrain->AdjustToFloor(m_wheelTrace[i].pos[0]);
    m_wheelTrace[i].pos[0].y += 0.2f;  // just above the ground

    m_terrain->AdjustToFloor(m_wheelTrace[i].pos[1]);
    m_wheelTrace[i].pos[1].y += 0.2f;  // just above the ground

    m_terrain->AdjustToFloor(m_wheelTrace[i].pos[2]);
    m_wheelTrace[i].pos[2].y += 0.2f;  // just above the ground

    m_terrain->AdjustToFloor(m_wheelTrace[i].pos[3]);
    m_wheelTrace[i].pos[3].y += 0.2f;  // just above the ground

    if (m_wheelTraceTotal < max)
        m_wheelTraceTotal++;
    else
        m_wheelTraceTotal = max;
}



/** Adapts the channel so it can be used as an offset in m_particle */
bool CParticle::CheckChannel(int &channel)
{
    int uniqueStamp = (channel>>16)&0xffff;
    channel &= 0xffff;

    if (channel < 0)  return false;
    if (channel >= MAXPARTICULE*MAXPARTITYPE) return false;

    if (!m_particle[channel].used)
    {
        GetLogger()->Trace("Particle %d:%d doesn't exist anymore (used=false)\n", channel, uniqueStamp);
        return false;
    }

    if (m_particle[channel].uniqueStamp != uniqueStamp)
    {
        GetLogger()->Trace("Particle %d:%d doesn't exist anymore (uniqueStamp changed)\n", channel, uniqueStamp);
        return false;
    }

    return true;
}

void CParticle::DeleteRank(int rank)
{
    if (m_totalInterface[rank/MAXPARTICULE][m_particle[rank].sheet] > 0)
        m_totalInterface[rank/MAXPARTICULE][m_particle[rank].sheet]--;

    int i = m_particle[rank].trackRank;
    if (i != -1)  // drag associated?
        m_track[i].used = false;  // frees the drag

    m_particle[rank].used = false;
}

void CParticle::DeleteParticle(ParticleType type)
{
    for (int i = 0; i < MAXPARTICULE*MAXPARTITYPE; i++)
    {
        if (!m_particle[i].used) continue;
        if (m_particle[i].type != type) continue;

        DeleteRank(i);
    }
}

void CParticle::DeleteParticle(int channel)
{
    if (!CheckChannel(channel)) return;

    if (m_totalInterface[channel/MAXPARTICULE][m_particle[channel].sheet] > 0 )
        m_totalInterface[channel/MAXPARTICULE][m_particle[channel].sheet]--;

    int i = m_particle[channel].trackRank;
    if (i != -1)  // drag associated?
        m_track[i].used = false;  // frees the drag

    m_particle[channel].used = false;
}

void CParticle::SetObjectLink(int channel, CObject *object)
{
    if (!CheckChannel(channel))  return;
    m_particle[channel].objLink = object;
}

std::map<int, AcGunStats>& AcGunStatsMap()
{
    static std::map<int, AcGunStats> stats;
    return stats;
}

void CParticle::SetObjectFather(int channel, CObject *object)
{
    if (!CheckChannel(channel))  return;
    m_particle[channel].objFather = object;
    // Autocolobot: count gun particles per shooter (log only).
    if (object != nullptr && m_particle[channel].type == PARTIGUN1)
    {
        m_particle[channel].acFatherId = object->GetID();
        AcGunStatsMap()[object->GetID()].fired++;
    }
}

void CParticle::SetPosition(int channel, Math::Vector pos)
{
    if (!CheckChannel(channel))  return;
    m_particle[channel].pos = pos;
}

void CParticle::SetDimension(int channel, Math::Point dim)
{
    if (!CheckChannel(channel))  return;
    m_particle[channel].dim = dim;
}

void CParticle::SetZoom(int channel, float zoom)
{
    if (!CheckChannel(channel))  return;
    m_particle[channel].zoom = zoom;
}

void CParticle::SetAngle(int channel, float angle)
{
    if (!CheckChannel(channel))  return;
    m_particle[channel].angle = angle;
}

void CParticle::SetIntensity(int channel, float intensity)
{
    if (!CheckChannel(channel))  return;
    m_particle[channel].intensity = intensity;
}

void CParticle::SetParam(int channel, Math::Vector pos, Math::Point dim, float zoom,
                          float angle, float intensity)
{
    if (!CheckChannel(channel))  return;
    m_particle[channel].pos       = pos;
    m_particle[channel].dim       = dim;
    m_particle[channel].zoom      = zoom;
    m_particle[channel].angle     = angle;
    m_particle[channel].intensity = intensity;
}

void CParticle::SetPhase(int channel, ParticlePhase phase, float duration)
{
    if (!CheckChannel(channel))  return;
    m_particle[channel].phase = phase;
    m_particle[channel].duration = duration;
    m_particle[channel].phaseTime = m_particle[channel].time;
}

bool CParticle::GetPosition(int channel, Math::Vector &pos)
{
    if (!CheckChannel(channel))  return false;
    pos = m_particle[channel].pos;
    return true;
}

void CParticle::SetFrameUpdate(int sheet, bool update)
{
    m_frameUpdate[sheet] = update;
}

void CParticle::FrameParticle(float rTime)
{
    if (m_main == nullptr)
        m_main = CRobotMain::GetInstancePointer();

    bool pause = (m_engine->GetPause() && !m_main->GetInfoLock());

    if (m_terrain == nullptr)
        m_terrain = m_main->GetTerrain();

    if (m_water == nullptr)
        m_water = m_engine->GetWater();

    if (!pause)
    {
        m_lastTimeGunDel += rTime;
        m_absTime += rTime;
    }

    Math::Vector wind = m_terrain->GetWind();
    Math::Vector eye = m_engine->GetEyePt();

    Math::Point ts, ti;
    Math::Vector pos;

    for (int i = 0; i < MAXPARTICULE*MAXPARTITYPE; i++)
    {
        if (!m_particle[i].used) continue;
        if (!m_frameUpdate[m_particle[i].sheet]) continue;

        if (m_particle[i].type != PARTISHOW)
        {
            if (pause && m_particle[i].sheet != SH_INTERFACE) continue;
        }

        if (m_particle[i].type != PARTIQUARTZ)
            m_particle[i].pos += m_particle[i].speed*rTime;

        if (m_particle[i].sheet == SH_WORLD)
        {
            // Autocolobot (2026-12-25): a part that flies off an exploding object carries that object (ExploStart ties
            // each part to a PARTIPART, COldObject::PartiFrame puts the part where the particle is), and goto()'s
            // obstacle map and flight avoidance read every object's crash spheres, dying or not. So a part's wind
            // drift may not come from the display's generator, which differs between a game with a window and a
            // headless one (a dying alien egg was 0.001 units off in Chrome for its 20 s): it takes the draw as
            // before, so every other particle looks the same, and drifts by the draw's mean. Original: PartRand().
            float draw = PartRand();
            if (m_particle[i].type == PARTIPART) draw = 0.5f;
            float h = rTime*m_particle[i].windSensitivity*draw*2.0f;
            m_particle[i].pos += wind*h;
        }

        float progress = (m_particle[i].time-m_particle[i].phaseTime)/m_particle[i].duration;

        // Manages the particles with mass that bounce.
        if ( m_particle[i].mass != 0.0f        &&
             m_particle[i].type != PARTIQUARTZ )
        {
            m_particle[i].speed.y -= m_particle[i].mass*rTime;

            float h;
            if (m_particle[i].sheet == SH_INTERFACE)
                h = 0.0f;
            else
                h = m_terrain->GetFloorLevel(m_particle[i].pos, true);

            h += m_particle[i].dim.y*0.75f;
            if (m_particle[i].pos.y < h)  // impact with the ground?
            {
                if ( m_particle[i].type == PARTIPART &&
                     m_particle[i].weight > 3.0f &&  // heavy enough?
                     m_particle[i].bounce < 3 )
                {
                    float amplitude = m_particle[i].weight*0.1f;
                    amplitude *= 1.0f-0.3f*m_particle[i].bounce;
                    if (amplitude > 1.0f)  amplitude = 1.0f;
                    if (amplitude > 0.0f)
                    {
                        Play(SOUND_BOUM, m_particle[i].pos, amplitude);
                    }
                }

                if (m_particle[i].bounce < 3)
                {
                    m_particle[i].pos.y = h;
                    m_particle[i].speed.y *= -0.4f;
                    m_particle[i].speed.x *=  0.4f;
                    m_particle[i].speed.z *=  0.4f;
                    m_particle[i].bounce ++;  // more impact
                }
                else    // disappears after 3 bounces?
                {
                    if ( m_particle[i].pos.y < h-10.0f ||
                         m_particle[i].time >= 20.0f   )
                    {
                        DeleteRank(i);
                        continue;
                    }
                }
            }
        }

        // Manages drag associated.
        int r = m_particle[i].trackRank;
        if (r != -1)  // drag exists?
        {
            if (TrackMove(r, m_particle[i].pos, progress))
            {
                DeleteRank(i);
                continue;
            }

            m_track[r].drawParticle = (progress < 1.0f);
        }

        if (m_particle[i].type == PARTITRACK1)  // explosion technique?
        {
            m_particle[i].zoom = 1.0f-(m_particle[i].time-m_particle[i].duration);

            ts.x = 0.375f;
            ts.y = 0.000f;
            ti.x = ts.x+0.125f;
            ti.y = ts.y+0.125f;
        }

        if (m_particle[i].type == PARTITRACK2)  // spray blue?
        {
            m_particle[i].zoom = 1.0f-(m_particle[i].time-m_particle[i].duration);

            ts.x = 0.500f;
            ts.y = 0.000f;
            ti.x = ts.x+0.125f;
            ti.y = ts.y+0.125f;
        }

        if (m_particle[i].type == PARTITRACK3)  // spider?
        {
            m_particle[i].zoom = 1.0f-(m_particle[i].time-m_particle[i].duration);

            ts.x = 0.500f;
            ts.y = 0.750f;
            ti.x = ts.x+0.125f;
            ti.y = ts.y+0.125f;
        }

        if (m_particle[i].type == PARTITRACK4)  // insect explosion?
        {
            m_particle[i].zoom = 1.0f-(m_particle[i].time-m_particle[i].duration);

            ts.x = 0.625f;
            ts.y = 0.000f;
            ti.x = ts.x+0.125f;
            ti.y = ts.y+0.125f;
        }

        if (m_particle[i].type == PARTITRACK5)  // derrick?
        {
            m_particle[i].zoom = 1.0f-(m_particle[i].time-m_particle[i].duration);

            ts.x = 0.750f;
            ts.y = 0.000f;
            ti.x = ts.x+0.125f;
            ti.y = ts.y+0.125f;
        }

        if (m_particle[i].type == PARTITRACK6)  // reset in/out?
        {
            ts.x = 0.0f;
            ts.y = 0.0f;
            ti.x = 0.0f;
            ti.y = 0.0f;
        }

        if ( m_particle[i].type == PARTITRACK7  ||  // win-1 ?
             m_particle[i].type == PARTITRACK8  ||  // win-2 ?
             m_particle[i].type == PARTITRACK9  ||  // win-3 ?
             m_particle[i].type == PARTITRACK10 )   // win-4 ?
        {
            m_particle[i].zoom = 1.0f-(m_particle[i].time-m_particle[i].duration);

            ts.x = 0.25f*(m_particle[i].type-PARTITRACK7);
            ts.y = 0.25f;
            ti.x = ts.x+0.25f;
            ti.y = ts.y+0.25f;
        }

        if (m_particle[i].type == PARTITRACK11)  // phazer shot?
        {
            CObject* object = SearchObjectGun(m_particle[i].goal, m_particle[i].pos, m_particle[i].type, m_particle[i].objFather);
            m_particle[i].goal = m_particle[i].pos;
            if (object != nullptr && object->Implements(ObjectInterfaceType::Damageable))
            {
                dynamic_cast<CDamageableObject*>(object)->DamageObject(DamageType::Phazer, 0.002f, m_particle[i].objFather);
            }

            m_particle[i].zoom = 1.0f-(m_particle[i].time-m_particle[i].duration);

            ts.x = 0.375f;
            ts.y = 0.000f;
            ti.x = ts.x+0.125f;
            ti.y = ts.y+0.125f;
        }

        if (m_particle[i].type == PARTITRACK12)  // drag reactor?
        {
            m_particle[i].zoom = 1.0f;

            ts.x = 0.375f;
            ts.y = 0.000f;
            ti.x = ts.x+0.125f;
            ti.y = ts.y+0.125f;
        }

        if (m_particle[i].type == PARTIMOTOR)
        {
            if (progress >= 1.0f)
            {
                DeleteRank(i);
                continue;
            }

            m_particle[i].zoom = 1.0f-progress;
            m_particle[i].intensity = 1.0f-progress;

            ts.x = 0.000f;
            ts.y = 0.750f;
            ti.x = ts.x+0.125f;
            ti.y = ts.y+0.125f;
        }

        if (m_particle[i].type == PARTIBLITZ)
        {
            if (progress >= 1.0f)
            {
                DeleteRank(i);
                continue;
            }

            m_particle[i].zoom = 1.0f-progress;
            m_particle[i].angle = PartRand()*Math::PI*2.0f;

            ts.x = 0.125f;
            ts.y = 0.750f;
            ti.x = ts.x+0.125f;
            ti.y = ts.y+0.125f;
        }

        if (m_particle[i].type == PARTICRASH)
        {
            if (progress >= 1.0f)
            {
                DeleteRank(i);
                continue;
            }

            if (progress < 0.25f)
                m_particle[i].zoom = progress/0.25f;
            else
                m_particle[i].intensity = 1.0f-(progress-0.25f)/0.75f;

            ts.x = 0.000f;
            ts.y = 0.750f;
            ti.x = ts.x+0.125f;
            ti.y = ts.y+0.125f;
        }

        if (m_particle[i].type == PARTIVAPOR)
        {
            if (progress >= 1.0f)
            {
                DeleteRank(i);
                continue;
            }

            m_particle[i].intensity = 1.0f-progress;
            m_particle[i].zoom = 1.0f+progress*3.0f;

            ts.x = 0.000f;
            ts.y = 0.750f;
            ti.x = ts.x+0.125f;
            ti.y = ts.y+0.125f;
        }

        if (m_particle[i].type == PARTIGAS)
        {
            if (progress >= 1.0f)
            {
                DeleteRank(i);
                continue;
            }

            m_particle[i].zoom = 1.0f-progress;

            ts.x = 0.375f;
            ts.y = 0.750f;
            ti.x = ts.x+0.125f;
            ti.y = ts.y+0.125f;
        }

        if (m_particle[i].type == PARTIBASE)
        {
            if (progress >= 1.0f)
            {
                DeleteRank(i);
                continue;
            }

            m_particle[i].zoom = 1.0f+progress*7.0f;
            m_particle[i].intensity = powf(1.0f-progress, 3.0f);

            ts.x = 0.375f;
            ts.y = 0.750f;
            ti.x = ts.x+0.125f;
            ti.y = ts.y+0.125f;
        }

        if ( m_particle[i].type == PARTIFIRE  ||
             m_particle[i].type == PARTIFIREZ )
        {
            if (progress >= 1.0f)
            {
                DeleteRank(i);
                continue;
            }

            if (m_particle[i].type == PARTIFIRE)
                m_particle[i].zoom = 1.0f-progress;
            else
                m_particle[i].zoom = progress;

            ts.x = 0.500f;
            ts.y = 0.750f;
            ti.x = ts.x+0.125f;
            ti.y = ts.y+0.125f;
        }

        if (m_particle[i].type == PARTIGUN1)  // fireball shot?
        {
            if (progress >= 1.0f)
            {
                if (m_particle[i].acFatherId >= 0) AcGunStatsMap()[m_particle[i].acFatherId].expired++;  // Autocolobot
                DeleteRank(i);
                continue;
            }

            if (m_particle[i].testTime >= 0.05f)
            {
                m_particle[i].testTime = 0.0f;

                // DEBUG: log new particles to see speed direction
                static int dbgCount = 0;
                if (m_particle[i].time < 0.1f && dbgCount < 30)
                {
                    dbgCount++;
                    GetLogger()->Info("GUN1: pos=(%.0f,%.0f,%.0f) spd=(%.0f,%.0f,%.0f)\n",
                        m_particle[i].pos.x, m_particle[i].pos.y, m_particle[i].pos.z,
                        m_particle[i].speed.x, m_particle[i].speed.y, m_particle[i].speed.z);
                }
                if (m_terrain->GetHeightToFloor(m_particle[i].pos, true) < -2.0f)  // Normal terrain check: let lasers pass through terrain for ground combat
                {
                    if (m_particle[i].acFatherId >= 0) AcGunStatsMap()[m_particle[i].acFatherId].ground++;  // Autocolobot
                    m_exploGunCounter++;

                    if (m_exploGunCounter % 2 == 0)
                    {
                        pos = m_particle[i].goal;
                        m_terrain->AdjustToFloor(pos, true);
                        Math::Vector speed;
                        speed.x = 0.0f;
                        speed.z = 0.0f;
                        speed.y = 0.0f;
                        Math::Point dim;
                        dim.x = PartRand()*6.0f+6.0f;
                        dim.y = dim.x;
                        float duration = PartRand()*1.0f+1.0f;
                        float mass = 0.0f;
                        CreateParticle(pos, speed, dim, PARTIEXPLOG1, duration, mass, 1.0f);

                        pos.y += 1.0f;
                        int total = static_cast<int>(2.0f*m_engine->GetParticleDensity());
                        for (int j = 0; j < total; j++)
                        {
                            speed.x = (PartRand()-0.5f)*20.0f;
                            speed.z = (PartRand()-0.5f)*20.0f;
                            speed.y = PartRand()*20.0f;
                            dim.x = 1.0f;
                            dim.y = dim.x;
                            duration = PartRand()*1.0f+1.0f;
                            mass = PartRand()*10.0f+15.0f;
                            CreateParticle(pos, speed, dim, PARTIEXPLOG1, duration, mass, 1.0f);
                        }
                    }

                    if (m_exploGunCounter % 4 == 0)
                        Play(SOUND_EXPLOg1, pos, 0.5f);

                    DeleteRank(i);
                    continue;
                }

                CObject* object = SearchObjectGun(m_particle[i].goal, m_particle[i].pos, m_particle[i].type, m_particle[i].objFather);
                m_particle[i].goal = m_particle[i].pos;
                int acPendingKillId = -1;  // Autocolobot
                if (object != nullptr && m_particle[i].acFatherId >= 0)  // Autocolobot: hit counters (log only)
                {
                    AcGunStats& st = AcGunStatsMap()[m_particle[i].acFatherId];
                    ObjectType ht = object->GetType();
                    if (ht == OBJECT_ANT)
                    {
                        st.ant++;
                        bool dyingBefore = object->Implements(ObjectInterfaceType::Destroyable) &&
                                           dynamic_cast<CDestroyableObject*>(object)->IsDying();
                        if (!dyingBefore) acPendingKillId = object->GetID();
                    }
                    else if (ht == OBJECT_MOTHER) st.queen++;
                    else if (ht == OBJECT_MOBILEfc || ht == OBJECT_MOBILEtc || ht == OBJECT_MOBILEwc ||
                             ht == OBJECT_MOBILEic || ht == OBJECT_HUMAN) st.bot++;
                    else st.other++;
                }
                if (object != nullptr)
                {
                    if (object->Implements(ObjectInterfaceType::Damageable))
                    {
                        ObjectType hitType = object->GetType();
                        if (hitType == OBJECT_MOTHER)
                            GetLogger()->Info("QUEEN_DAMAGE: before shield check\n");
                        bool damaged = dynamic_cast<CDamageableObject*>(object)->DamageObject(DamageType::Fire, 0.001f, m_particle[i].objFather);
                        if (acPendingKillId >= 0 && acPendingKillId == object->GetID())  // Autocolobot
                        {
                            if (object->Implements(ObjectInterfaceType::Destroyable) &&
                                dynamic_cast<CDestroyableObject*>(object)->IsDying())
                                AcGunStatsMap()[m_particle[i].acFatherId].antKill++;
                        }
                        acPendingKillId = -1;
                        if (hitType == OBJECT_MOTHER)
                            GetLogger()->Info("QUEEN_DAMAGE: result=%d\n", damaged ? 1 : 0);
                    }
                    else if (object->GetType() == OBJECT_MOTHER)
                    {
                        GetLogger()->Info("QUEEN NOT DAMAGEABLE!\n");
                    }

                    m_exploGunCounter++;

                    if (m_exploGunCounter % 2 == 0)
                    {
                        pos = m_particle[i].pos;
                        Math::Vector speed;
                        speed.x = 0.0f;
                        speed.z = 0.0f;
                        speed.y = 0.0f;
                        Math::Point dim;
                        dim.x = PartRand()*6.0f+6.0f;
                        dim.y = dim.x;
                        float duration = PartRand()*1.0f+1.0f;
                        float mass = 0.0f;
                        CreateParticle(pos, speed, dim, PARTIEXPLOG1, duration, mass, 1.0f);

                        pos.y += 1.0f;
                        int total = static_cast<int>(2.0f*m_engine->GetParticleDensity());
                        for (int j = 0; j < total; j++)
                        {
                            speed.x = (PartRand()-0.5f)*20.0f;
                            speed.z = (PartRand()-0.5f)*20.0f;
                            speed.y = PartRand()*20.0f;
                            dim.x = 1.0f;
                            dim.y = dim.x;
                            duration = PartRand()*1.0f+1.0f;
                            mass = PartRand()*10.0f+15.0f;
                            CreateParticle(pos, speed, dim, PARTIEXPLOG1, duration, mass, 1.0f);
                        }
                    }

                    if (m_exploGunCounter % 4 == 0)
                        Play(SOUND_EXPLOg1, pos, 0.5f);

                    DeleteRank(i);
                    continue;
                }
            }



            m_particle[i].angle -= rTime*Math::PI*8.0f;
            m_particle[i].zoom = 1.0f-progress;

            ts.x = 0.00f;
            ts.y = 0.50f;
            ti.x = ts.x+0.25f;
            ti.y = ts.y+0.25f;
        }

        if (m_particle[i].type == PARTIGUN2)  // ant shot?
        {
            if (progress >= 1.0f)
            {
                DeleteRank(i);
                continue;
            }

            if (m_particle[i].testTime >= 0.1f)
            {
                m_particle[i].testTime = 0.0f;
                CObject* object = SearchObjectGun(m_particle[i].goal, m_particle[i].pos, m_particle[i].type, m_particle[i].objFather);
                m_particle[i].goal = m_particle[i].pos;
                if (object != nullptr)
                {
                    if (object->GetType() == OBJECT_MOBILErs && dynamic_cast<CShielder*>(object)->GetActiveShieldRadius() > 0.0f)  // protected by shield?
                    {
                        CreateParticle(m_particle[i].pos, Math::Vector(0.0f, 0.0f, 0.0f), Math::Point(6.0f, 6.0f), PARTIGUNDEL, 2.0f);
                        if (m_lastTimeGunDel > 0.2f)
                        {
                            m_lastTimeGunDel = 0.0f;
                            Play(SOUND_GUNDEL, m_particle[i].pos, 1.0f);
                        }
                        DeleteRank(i);
                        continue;
                    }
                    else
                    {
                        if (object->GetType() != OBJECT_HUMAN)
                            Play(SOUND_TOUCH, m_particle[i].pos, 1.0f);

                        if (object->Implements(ObjectInterfaceType::Damageable))
                        {
                            dynamic_cast<CDamageableObject*>(object)->DamageObject(DamageType::Organic, 0.1f, m_particle[i].objFather);  // starts explosion
                        }
                    }
                }
            }

            m_particle[i].angle = PartRand()*Math::PI*2.0f;
            m_particle[i].zoom = 1.0f-progress;

            ts.x = 0.125f;
            ts.y = 0.875f;
            ti.x = ts.x+0.125f;
            ti.y = ts.y+0.125f;
        }

        if (m_particle[i].type == PARTIGUN3)  // spider suicides?
        {
            if (progress >= 1.0f)
            {
                DeleteRank(i);
                continue;
            }

            if (m_particle[i].testTime >= 0.1f)
            {
                m_particle[i].testTime = 0.0f;
                CObject* object = SearchObjectGun(m_particle[i].goal, m_particle[i].pos, m_particle[i].type, m_particle[i].objFather);
                m_particle[i].goal = m_particle[i].pos;
                if (object != nullptr)
                {
                    if (object->GetType() == OBJECT_MOBILErs && dynamic_cast<CShielder*>(object)->GetActiveShieldRadius() > 0.0f)
                    {
                        CreateParticle(m_particle[i].pos, Math::Vector(0.0f, 0.0f, 0.0f), Math::Point(6.0f, 6.0f), PARTIGUNDEL, 2.0f);
                        if (m_lastTimeGunDel > 0.2f)
                        {
                            m_lastTimeGunDel = 0.0f;
                            Play(SOUND_GUNDEL, m_particle[i].pos, 1.0f);
                        }
                        DeleteRank(i);
                        continue;
                    }
                    else
                    {
                        if (object->Implements(ObjectInterfaceType::Damageable))
                        {
                            dynamic_cast<CDamageableObject*>(object)->DamageObject(DamageType::Fire, std::numeric_limits<float>::infinity(), m_particle[i].objFather);  // starts explosion
                        }
                    }
                }
            }

            ts.x = 0.500f;
            ts.y = 0.750f;
            ti.x = ts.x+0.125f;
            ti.y = ts.y+0.125f;
        }

        if (m_particle[i].type == PARTIGUN4)  // orgaball shot?
        {
            if (progress >= 1.0f)
            {
                DeleteRank(i);
                continue;
            }

            if (m_particle[i].testTime >= 0.05f)
            {
                m_particle[i].testTime = 0.0f;

                if (m_terrain->GetHeightToFloor(m_particle[i].pos, true) < -2.0f)
                {
                    m_exploGunCounter ++;

                    if (m_exploGunCounter % 2 == 0)
                    {
                        pos = m_particle[i].goal;
                        m_terrain->AdjustToFloor(pos, true);
                        Math::Vector speed;
                        speed.x = 0.0f;
                        speed.z = 0.0f;
                        speed.y = 0.0f;
                        Math::Point dim;
                        dim.x = PartRand()*4.0f+2.0f;
                        dim.y = dim.x;
                        float duration = PartRand()*0.7f+0.7f;
                        float mass = 0.0f;
                        CreateParticle(pos, speed, dim, PARTIEXPLOG2, duration, mass, 1.0f);
                    }

                    if (m_exploGunCounter % 4 == 0)
                    {
                        Play(SOUND_EXPLOg2, pos, 0.5f);
                    }

                    DeleteRank(i);
                    continue;
                }

                CObject* object = SearchObjectGun(m_particle[i].goal, m_particle[i].pos, m_particle[i].type, m_particle[i].objFather);
                m_particle[i].goal = m_particle[i].pos;
                if (object != nullptr)
                {
                    if (object->Implements(ObjectInterfaceType::Damageable))
                    {
                        dynamic_cast<CDamageableObject*>(object)->DamageObject(DamageType::Organic, 0.001f, m_particle[i].objFather);
                    }

                    m_exploGunCounter ++;

                    if (m_exploGunCounter % 2 == 0)
                    {
                        pos = m_particle[i].pos;
                        Math::Vector speed;
                        speed.x = 0.0f;
                        speed.z = 0.0f;
                        speed.y = 0.0f;
                        Math::Point dim;
                        dim.x = PartRand()*4.0f+2.0f;
                        dim.y = dim.x;
                        float duration = PartRand()*0.7f+0.7f;
                        float mass = 0.0f;
                        CreateParticle(pos, speed, dim, PARTIEXPLOG2, duration, mass, 1.0f);
                    }

                    if (m_exploGunCounter % 4 == 0)
                        Play(SOUND_EXPLOg2, pos, 0.5f);

                    DeleteRank(i);
                    continue;
                }
            }

            m_particle[i].angle = PartRand()*Math::PI*2.0f;
            m_particle[i].zoom = 1.0f-progress;

            ts.x = 0.125f;
            ts.y = 0.875f;
            ti.x = ts.x+0.125f;
            ti.y = ts.y+0.125f;
        }

        if (m_particle[i].type == PARTIFLIC)
        {
            if (progress >= 1.0f)
            {
                DeleteRank(i);
                continue;
            }

            m_particle[i].zoom = 0.1f+progress;
            m_particle[i].intensity = 1.0f-progress;

            ts.x = 0.00f;
            ts.y = 0.75f;
            ti.x = ts.x+0.25f;
            ti.y = ts.y+0.25f;
        }

        if (m_particle[i].type == PARTISHOW)
        {
            if (progress >= 1.0f)
            {
                DeleteRank(i);
                continue;
            }

            if (progress < 0.5f) m_particle[i].intensity = progress/0.5f;
            else                 m_particle[i].intensity = 2.0f-progress/0.5f;
            m_particle[i].zoom = 1.0f-progress*0.8f;
            m_particle[i].angle -= rTime*Math::PI*0.5f;

            ts.x = 0.50f;
            ts.y = 0.00f;
            ti.x = ts.x+0.25f;
            ti.y = ts.y+0.25f;
        }

        if (m_particle[i].type == PARTICHOC)
        {
            if (progress >= 1.0f)
            {
                DeleteRank(i);
                continue;
            }

            m_particle[i].zoom = 0.1f+progress;
            m_particle[i].intensity = 1.0f-progress;

            ts.x = 0.50f;
            ts.y = 0.50f;
            ti.x = ts.x+0.25f;
            ti.y = ts.y+0.25f;
        }

        if (m_particle[i].type == PARTIGFLAT)
        {
            if (progress >= 1.0f)
            {
                DeleteRank(i);
                continue;
            }

            m_particle[i].zoom = 0.1f+progress;
            m_particle[i].intensity = 1.0f-progress;
            m_particle[i].angle -= rTime*Math::PI*2.0f;

            ts.x = 0.00f;
            ts.y = 0.50f;
            ti.x = ts.x+0.25f;
            ti.y = ts.y+0.25f;
        }

        if (m_particle[i].type == PARTILIMIT1)
        {
            if (progress >= 1.0f)
            {
                DeleteRank(i);
                continue;
            }

            m_particle[i].zoom = 1.0f;
            m_particle[i].intensity = 1.0f;

            ts.x = 0.000f;
            ts.y = 0.125f;
            ti.x = ts.x+0.125f;
            ti.y = ts.y+0.125f;
        }
        if (m_particle[i].type == PARTILIMIT2)
        {
            if (progress >= 1.0f)
            {
                DeleteRank(i);
                continue;
            }

            m_particle[i].zoom = 1.0f;
            m_particle[i].intensity = 1.0f;

            ts.x = 0.375f;
            ts.y = 0.125f;
            ti.x = ts.x+0.125f;
            ti.y = ts.y+0.125f;
        }
        if (m_particle[i].type == PARTILIMIT3)
        {
            if (progress >= 1.0f)
            {
                DeleteRank(i);
                continue;
            }

            m_particle[i].zoom = 1.0f;
            m_particle[i].intensity = 1.0f;

            ts.x = 0.500f;
            ts.y = 0.125f;
            ti.x = ts.x+0.125f;
            ti.y = ts.y+0.125f;
        }

        if (m_particle[i].type == PARTIFOG0)
        {
            m_particle[i].zoom = progress;
            m_particle[i].intensity = 0.3f+sinf(progress)*0.15f;
            m_particle[i].angle += rTime*0.05f;

            ts.x = 0.25f;
            ts.y = 0.75f;
            ti.x = ts.x+0.25f;
            ti.y = ts.y+0.25f;
        }
        if (m_particle[i].type == PARTIFOG1)
        {
            m_particle[i].zoom = progress;
            m_particle[i].intensity = 0.3f+sinf(progress)*0.15f;
            m_particle[i].angle -= rTime*0.07f;

            ts.x = 0.25f;
            ts.y = 0.75f;
            ti.x = ts.x+0.25f;
            ti.y = ts.y+0.25f;
        }

        if (m_particle[i].type == PARTIFOG2)
        {
            m_particle[i].zoom = progress;
            m_particle[i].intensity = 0.6f+sinf(progress)*0.15f;
            m_particle[i].angle += rTime*0.05f;

            ts.x = 0.75f;
            ts.y = 0.75f;
            ti.x = ts.x+0.25f;
            ti.y = ts.y+0.25f;
        }
        if (m_particle[i].type == PARTIFOG3)
        {
            m_particle[i].zoom = progress;
            m_particle[i].intensity = 0.6f+sinf(progress)*0.15f;
            m_particle[i].angle -= rTime*0.07f;

            ts.x = 0.75f;
            ts.y = 0.75f;
            ti.x = ts.x+0.25f;
            ti.y = ts.y+0.25f;
        }

        if (m_particle[i].type == PARTIFOG4)
        {
            m_particle[i].zoom = progress;
            m_particle[i].intensity = 0.5f+sinf(progress)*0.2f;
            m_particle[i].angle += rTime*0.05f;

            ts.x = 0.00f;
            ts.y = 0.25f;
            ti.x = ts.x+0.25f;
            ti.y = ts.y+0.25f;
        }
        if (m_particle[i].type == PARTIFOG5)
        {
            m_particle[i].zoom = progress;
            m_particle[i].intensity = 0.5f+sinf(progress)*0.2f;
            m_particle[i].angle -= rTime*0.07f;

            ts.x = 0.00f;
            ts.y = 0.25f;
            ti.x = ts.x+0.25f;
            ti.y = ts.y+0.25f;
        }

        if (m_particle[i].type == PARTIFOG6)
        {
            m_particle[i].zoom = progress;
            m_particle[i].intensity = 0.5f+sinf(progress)*0.2f;
            m_particle[i].angle += rTime*0.05f;

            ts.x = 0.50f;
            ts.y = 0.25f;
            ti.x = ts.x+0.25f;
            ti.y = ts.y+0.25f;
        }
        if (m_particle[i].type == PARTIFOG7)
        {
            m_particle[i].zoom = progress;
            m_particle[i].intensity = 0.5f+sinf(progress)*0.2f;
            m_particle[i].angle -= rTime*0.07f;

            ts.x = 0.50f;
            ts.y = 0.25f;
            ti.x = ts.x+0.25f;
            ti.y = ts.y+0.25f;
        }

        // Decreases the intensity if the camera
        // is almost at the same height (fog was eye level).
        if ( m_particle[i].type >= PARTIFOG0 &&
             m_particle[i].type <= PARTIFOG7 )
        {
            float h = 10.0f;

            if ( m_particle[i].pos.y >= eye.y   &&
                 m_particle[i].pos.y <  eye.y+h )
            {
                m_particle[i].intensity *= (m_particle[i].pos.y-eye.y)/h;
            }
            if ( m_particle[i].pos.y >  eye.y-h &&
                 m_particle[i].pos.y <  eye.y   )
            {
                m_particle[i].intensity *= (eye.y-m_particle[i].pos.y)/h;
            }
        }

        if ( m_particle[i].type == PARTIEXPLOT ||
             m_particle[i].type == PARTIEXPLOO )
        {
            if (progress >= 1.0f)
            {
                DeleteRank(i);
                continue;
            }

            m_particle[i].zoom = 1.0f-progress/2.0f;
            m_particle[i].intensity = 1.0f-progress;

            if (m_particle[i].type == PARTIEXPLOT)  ts.x = 0.750f;
            else                                    ts.x = 0.875f;
            ts.y = 0.750f;
            ti.x = ts.x+0.125f;
            ti.y = ts.y+0.125f;
        }

        if (m_particle[i].type == PARTIEXPLOG1)
        {
            if (progress >= 1.0f)
            {
                DeleteRank(i);
                continue;
            }

            m_particle[i].intensity = 1.0f-progress;

            ts.x = 0.375f;
            ts.y = 0.000f;
            ti.x = ts.x+0.125f;
            ti.y = ts.y+0.125f;
        }
        if (m_particle[i].type == PARTIEXPLOG2)
        {
            if (progress >= 1.0f)
            {
                DeleteRank(i);
                continue;
            }

            m_particle[i].intensity = 1.0f-progress;

            ts.x = 0.625f;
            ts.y = 0.000f;
            ti.x = ts.x+0.125f;
            ti.y = ts.y+0.125f;
        }

        if (m_particle[i].type == PARTIFLAME)
        {
            if (progress >= 1.0f)
            {
                DeleteRank(i);
                continue;
            }

            m_particle[i].zoom = 1.0f-progress/2.0f;
            if (progress < 0.5f)
            {
                m_particle[i].intensity = progress/0.5f;
            }
            else
            {
                m_particle[i].intensity = 2.0f-progress/0.5f;
            }

            ts.x = 0.750f;
            ts.y = 0.750f;
            ti.x = ts.x+0.125f;
            ti.y = ts.y+0.125f;
        }

        if (m_particle[i].type == PARTIBUBBLE)
        {
            if ( progress >= 1.0f ||
                 m_particle[i].pos.y >= m_water->GetLevel() )
            {
                DeleteRank(i);
                continue;
            }

            m_particle[i].zoom = 1.0f-progress/2.0f;
            m_particle[i].intensity = 1.0f-progress;

            ts.x = 0.250f;
            ts.y = 0.875f;
            ti.x = ts.x+0.125f;
            ti.y = ts.y+0.125f;
        }

        if ( m_particle[i].type == PARTISMOKE1 ||
             m_particle[i].type == PARTISMOKE2 ||
             m_particle[i].type == PARTISMOKE3 )
        {
            if (progress >= 1.0f)
            {
                DeleteRank(i);
                continue;
            }

            if (progress < 0.25f)
            {
                m_particle[i].zoom = progress/0.25f;
            }
            else
            {
                m_particle[i].intensity = 1.0f-(progress-0.25f)/0.75f;
            }

            ts.x = 0.500f+0.125f*(m_particle[i].type-PARTISMOKE1);
            ts.y = 0.750f;
            ti.x = ts.x+0.125f;
            ti.y = ts.y+0.125f;
        }

        if (m_particle[i].type == PARTIBLOOD)
        {
            if (progress >= 1.0f)
            {
                DeleteRank(i);
                continue;
            }

            m_particle[i].intensity = 1.0f-progress;

            ts.x = 0.750f+(static_cast<int>(PartRand()*2.0f)%2)*0.125f;   // Autocolobot: was rand()%2
            ts.y = 0.875f;
            ti.x = ts.x+0.125f;
            ti.y = ts.y+0.125f;
        }

        if (m_particle[i].type == PARTIBLOODM)
        {
            if (progress >= 1.0f)
            {
                DeleteRank(i);
                continue;
            }

            m_particle[i].intensity = 1.0f-progress;

            ts.x = 0.875f;
            ts.y = 0.750f;
            ti.x = ts.x+0.125f;
            ti.y = ts.y+0.125f;
        }

        if ( m_particle[i].type == PARTIVIRUS )
        {
            if (progress >= 1.0f)
            {
                DeleteRank(i);
                continue;
            }

            if (progress < 0.25f)
                m_particle[i].zoom = progress/0.25f;
            else
                m_particle[i].intensity = 1.0f-(progress-0.25f)/0.75f;

            m_particle[i].angle += rTime*Math::PI*1.0f;
        }

        if (m_particle[i].type == PARTIBLUE)
        {
            if (progress >= 1.0f)
            {
                DeleteRank(i);
                continue;
            }

            m_particle[i].zoom = 1.0f-progress;

            ts.x = 0.625f;
            ts.y = 0.750f;
            ti.x = ts.x+0.125f;
            ti.y = ts.y+0.125f;
        }

        if (m_particle[i].type == PARTIROOT)
        {
            if (progress >= 1.0f)
            {
                DeleteRank(i);
                continue;
            }

            if (progress < 0.25f)
            {
                m_particle[i].zoom = progress/0.25f;
            }
            else
            {
                m_particle[i].intensity = 1.0f-(progress-0.25f)/0.75f;
            }

            ts.x = 0.000f;
            ts.y = 0.000f;
            ti.x = ts.x+0.125f;
            ti.y = ts.y+0.125f;
        }

        if (m_particle[i].type == PARTIRECOVER)
        {
            if (progress >= 1.0f)
            {
                DeleteRank(i);
                continue;
            }

            if (progress < 0.25f)
            {
                m_particle[i].zoom = progress/0.25f;
            }
            else
            {
                m_particle[i].intensity = 1.0f-(progress-0.25f)/0.75f;
            }

            ts.x = 0.875f;
            ts.y = 0.000f;
            ti.x = ts.x+0.125f;
            ti.y = ts.y+0.125f;
        }

        if (m_particle[i].type == PARTIEJECT)
        {
            if (progress >= 1.0f)
            {
                DeleteRank(i);
                continue;
            }

            m_particle[i].zoom = 1.0f+powf(progress, 2.0f)*5.0f;
            m_particle[i].intensity = 1.0f-progress;

            ts.x = 0.625f;
            ts.y = 0.875f;
            ti.x = ts.x+0.125f;
            ti.y = ts.y+0.125f;
        }

        if (m_particle[i].type == PARTISCRAPS)
        {
            if (progress >= 1.0f)
            {
                DeleteRank(i);
                continue;
            }

            m_particle[i].zoom = 1.0f-progress;

            ts.x = 0.625f;
            ts.y = 0.875f;
            ti.x = ts.x+0.125f;
            ti.y = ts.y+0.125f;
        }

        if (m_particle[i].type == PARTIFRAG)
        {
            m_particle[i].angle += rTime*Math::PI*0.5f;

            ts.x = 0.0f;
            ts.y = 0.0f;
            ti.x = 0.0f;
            ti.y = 0.0f;
        }

        if (m_particle[i].type == PARTIPART)
        {
            ts.x = 0.0f;
            ts.y = 0.0f;
            ti.x = 0.0f;
            ti.y = 0.0f;
        }

        if (m_particle[i].type == PARTIQUEUE)
        {
            if (m_particle[i].testTime >= 0.05f)
            {
                m_particle[i].testTime = 0.0f;

                pos = m_particle[i].pos;
                Math::Vector speed = Math::Vector(0.0f, 0.0f, 0.0f);
                Math::Point dim;
                dim.x = 1.0f*(PartRand()*0.8f+0.6f);
                dim.y = dim.x;
                CreateParticle(pos, speed, dim, PARTIGAS, 0.5f);
            }

            ts.x = 0.375f;
            ts.y = 0.750f;
            ti.x = ts.x+0.125f;
            ti.y = ts.y+0.125f;
        }

        if (m_particle[i].type == PARTIORGANIC1)
        {
            if (progress >= 1.0f)
            {
                DeleteRank(i);

                pos = m_particle[i].pos;
                Math::Point dim;
                dim.x    = m_particle[i].dim.x/4.0f;
                dim.y    = dim.x;
                float duration = m_particle[i].duration;
                float mass     = m_particle[i].mass;
                int total = static_cast<int>((10.0f*m_engine->GetParticleDensity()));
                for (int j = 0; j < total; j++)
                {
                    Math::Vector speed;
                    speed.x = (PartRand()-0.5f)*20.0f;
                    speed.y = (PartRand()-0.5f)*20.0f;
                    speed.z = (PartRand()-0.5f)*20.0f;
                    CreateParticle(pos, speed, dim, PARTIORGANIC2, duration, mass);
                }
                total = static_cast<int>((5.0f*m_engine->GetParticleDensity()));
                for (int j = 0; j < total; j++)
                {
                    Math::Vector speed;
                    speed.x = (PartRand()-0.5f)*20.0f;
                    speed.y = (PartRand()-0.5f)*20.0f;
                    speed.z = (PartRand()-0.5f)*20.0f;
                    duration *= PartRand()+0.8f;
                    CreateTrack(pos, speed, dim, PARTITRACK4, duration, mass, duration*0.2f, dim.x*2.0f);
                }
                continue;
            }

            m_particle[i].zoom = (m_particle[i].time-m_particle[i].duration);

            ts.x = 0.125f;
            ts.y = 0.875f;
            ti.x = ts.x+0.125f;
            ti.y = ts.y+0.125f;
        }

        if (m_particle[i].type == PARTIORGANIC2)
        {
            if (progress >= 1.0f)
            {
                DeleteRank(i);
                continue;
            }

            m_particle[i].zoom = 1.0f-(m_particle[i].time-m_particle[i].duration);

            ts.x = 0.125f;
            ts.y = 0.875f;
            ti.x = ts.x+0.125f;
            ti.y = ts.y+0.125f;
        }

        if (m_particle[i].type == PARTIGLINT)
        {
            if (progress >= 1.0f)
            {
                DeleteRank(i);
                continue;
            }

            if (progress > 0.5f)
                m_particle[i].zoom = 1.0f-(progress-0.5f)*2.0f;

            m_particle[i].angle = m_particle[i].time*Math::PI;

            ts.x = 0.75f;
            ts.y = 0.25f;
            ti.x = ts.x+0.25f;
            ti.y = ts.y+0.25f;
        }

        if (m_particle[i].type == PARTIGLINTb)
        {
            if (progress >= 1.0f)
            {
                DeleteRank(i);
                continue;
            }

            if (progress > 0.5f)
                m_particle[i].zoom = 1.0f-(progress-0.5f)*2.0f;

            m_particle[i].angle = m_particle[i].time*Math::PI;

            ts.x = 0.75f;
            ts.y = 0.50f;
            ti.x = ts.x+0.25f;
            ti.y = ts.y+0.25f;
        }

        if (m_particle[i].type == PARTIGLINTr)
        {
            if (progress >= 1.0f)
            {
                DeleteRank(i);
                continue;
            }

            if (progress > 0.5f)
                m_particle[i].zoom = 1.0f-(progress-0.5f)*2.0f;

            m_particle[i].angle = m_particle[i].time*Math::PI;

            ts.x = 0.75f;
            ts.y = 0.00f;
            ti.x = ts.x+0.25f;
            ti.y = ts.y+0.25f;
        }

        if ( m_particle[i].type >= PARTILENS1 &&
             m_particle[i].type <= PARTILENS4 )
        {
            if (progress >= 1.0f)
            {
                DeleteRank(i);
                continue;
            }

            if (progress < 0.5f)
                m_particle[i].zoom = progress*2.0f;
            else
                m_particle[i].intensity = 1.0f-(progress-0.5f)*2.0f;

            ts.x = 0.25f*(m_particle[i].type-PARTILENS1);
            ts.y = 0.25f;
            ti.x = ts.x+0.25f;
            ti.y = ts.y+0.25f;
        }

        if (m_particle[i].type == PARTICONTROL)
        {
            if (progress >= 1.0f)
            {
                DeleteRank(i);
                continue;
            }

            if (progress < 0.3f)
            {
                m_particle[i].zoom = progress/0.3f;
            }
            else
            {
                m_particle[i].zoom = 1.0f;
                m_particle[i].intensity = 1.0f-(progress-0.3f)/0.7f;
            }

            ts.x = 0.00f;
            ts.y = 0.00f;
            ti.x = ts.x+0.25f;
            ti.y = ts.y+0.25f;
        }

        if (m_particle[i].type == PARTIGUNDEL)
        {
            if (progress >= 1.0f)
            {
                DeleteRank(i);
                continue;
            }

            if (progress > 0.5f)
                m_particle[i].zoom = 1.0f-(m_particle[i].time-m_particle[i].duration/2.0f);

            m_particle[i].angle = m_particle[i].time*Math::PI;

            ts.x = 0.75f;
            ts.y = 0.50f;
            ti.x = ts.x+0.25f;
            ti.y = ts.y+0.25f;
        }

        if (m_particle[i].type == PARTIQUARTZ)
        {
            if (progress >= 1.0f)
            {
                m_particle[i].time = 0.0f;
                m_particle[i].duration = 0.5f+PartRand()*2.0f;
                m_particle[i].pos.x = m_particle[i].speed.x + (PartRand()-0.5f)*m_particle[i].mass;
                m_particle[i].pos.y = m_particle[i].speed.y + (PartRand()-0.5f)*m_particle[i].mass;
                m_particle[i].pos.z = m_particle[i].speed.z + (PartRand()-0.5f)*m_particle[i].mass;
                m_particle[i].dim.x = 0.5f+PartRand()*1.5f;
                m_particle[i].dim.y = m_particle[i].dim.x;
                progress = 0.0f;
            }

            if (progress < 0.2f)
            {
                m_particle[i].zoom = progress/0.2f;
                m_particle[i].intensity = 1.0f;
            }
            else
            {
                m_particle[i].zoom = 1.0f;
                m_particle[i].intensity = 1.0f-(progress-0.2f)/0.8f;
            }

            ts.x = 0.25f;
            ts.y = 0.25f;
            ti.x = ts.x+0.25f;
            ti.y = ts.y+0.25f;
        }

        if (m_particle[i].type == PARTITOTO)
        {
            if (progress >= 1.0f)
            {
                DeleteRank(i);
                continue;
            }

            m_particle[i].zoom = 1.0f-progress;
            if (progress < 0.15f)
                m_particle[i].intensity = progress/0.15f;
            else
                m_particle[i].intensity = 1.0f-(progress-0.15f)/0.85f;

            m_particle[i].intensity *= 0.5f;

            ts.x = 0.25f;
            ts.y = 0.50f;
            ti.x = ts.x+0.25f;
            ti.y = ts.y+0.25f;
        }

        if (m_particle[i].type == PARTIERROR)
        {
            if (progress >= 1.0f)
            {
                DeleteRank(i);
                continue;
            }

            m_particle[i].zoom = progress*1.0f;
            m_particle[i].intensity = 1.0f-progress;

            ts.x = 0.500f;
            ts.y = 0.875f;
            ti.x = ts.x+0.125f;
            ti.y = ts.y+0.125f;
        }

        if (m_particle[i].type == PARTIWARNING)
        {
            if (progress >= 1.0f)
            {
                DeleteRank(i);
                continue;
            }

            m_particle[i].zoom = progress*1.0f;
            m_particle[i].intensity = 1.0f-progress;

            ts.x = 0.875f;
            ts.y = 0.875f;
            ti.x = ts.x+0.125f;
            ti.y = ts.y+0.125f;
        }

        if (m_particle[i].type == PARTIINFO)
        {
            if (progress >= 1.0f)
            {
                DeleteRank(i);
                continue;
            }

            m_particle[i].zoom = progress*1.0f;
            m_particle[i].intensity = 1.0f-progress;

            ts.x = 0.750f;
            ts.y = 0.875f;
            ti.x = ts.x+0.125f;
            ti.y = ts.y+0.125f;
        }

        if (m_particle[i].type == PARTISELY)
        {
            ts.x = 0.75f;
            ts.y = 0.25f;
            ti.x = ts.x+0.25f;
            ti.y = ts.y+0.25f;
        }
        if (m_particle[i].type == PARTISELR)
        {
            ts.x = 0.75f;
            ts.y = 0.00f;
            ti.x = ts.x+0.25f;
            ti.y = ts.y+0.25f;
        }

        if (m_particle[i].type == PARTISPHERE0)
        {
            if (progress >= 1.0f)
            {
                DeleteRank(i);
                continue;
            }

            m_particle[i].zoom = progress*m_particle[i].dim.x;

            if (progress < 0.65f)
                m_particle[i].intensity = progress/0.65f;
            else
                m_particle[i].intensity = 1.0f-(progress-0.65f)/0.35f;

            m_particle[i].intensity *= 0.5f;

            ts.x = 0.50f;
            ts.y = 0.75f;
            ti.x = ts.x+0.25f;
            ti.y = ts.y+0.25f;
        }

        if (m_particle[i].type == PARTISPHERE1)
        {
            if (progress >= 1.0f)
            {
                DeleteRank(i);
                continue;
            }

            if (progress < 0.30f)
                m_particle[i].intensity = progress/0.30f;
            else
                m_particle[i].intensity = 1.0f-(progress-0.30f)/0.70f;

            m_particle[i].zoom = progress*m_particle[i].dim.x;
            m_particle[i].angle = m_particle[i].time*Math::PI*2.0f;

            ts.x = 0.000f;
            ts.y = 0.000f;
            ti.x = ts.x+0.125f;
            ti.y = ts.y+0.125f;
        }

        if (m_particle[i].type == PARTISPHERE2)
        {
            if (progress >= 1.0f)
            {
                DeleteRank(i);
                continue;
            }

            if (progress < 0.20f)
                m_particle[i].intensity = 1.0f;
            else
                m_particle[i].intensity = 1.0f-(progress-0.20f)/0.80f;

            m_particle[i].zoom = progress*m_particle[i].dim.x;
            m_particle[i].angle = m_particle[i].time*Math::PI*2.0f;

            ts.x = 0.125f;
            ts.y = 0.000f;
            ti.x = ts.x+0.125f;
            ti.y = ts.y+0.125f;
        }

        if (m_particle[i].type == PARTISPHERE3)
        {
            if (m_particle[i].phase == PARPHEND &&
                progress >= 1.0f)
            {
                DeleteRank(i);
                continue;
            }

            if (m_particle[i].phase == PARPHSTART)
            {
                m_particle[i].intensity = progress;
                if (m_particle[i].intensity > 1.0f)
                    m_particle[i].intensity = 1.0f;
            }

            if (m_particle[i].phase == PARPHEND)
                m_particle[i].intensity = 1.0f-progress;

            m_particle[i].zoom = m_particle[i].dim.x;
            m_particle[i].angle = m_particle[i].time*Math::PI*0.2f;

            ts.x = 0.25f;
            ts.y = 0.75f;
            ti.x = ts.x+0.25f;
            ti.y = ts.y+0.25f;
        }

        if (m_particle[i].type == PARTISPHERE4)
        {
            if (progress >= 1.0f)
            {
                DeleteRank(i);
                continue;
            }

            m_particle[i].zoom = progress*m_particle[i].dim.x;

            if (progress < 0.65 )
                m_particle[i].intensity = progress/0.65f;
            else
                m_particle[i].intensity = 1.0f-(progress-0.65f)/0.35f;

            m_particle[i].intensity *= 0.5f;

            ts.x = 0.125f;
            ts.y = 0.000f;
            ti.x = ts.x+0.125f;
            ti.y = ts.y+0.125f;
        }

        if (m_particle[i].type == PARTISPHERE5)
        {
            m_particle[i].intensity = 0.7f+sinf(progress)*0.3f;
            m_particle[i].zoom = m_particle[i].dim.x*(1.0f+sinf(progress*0.7f)*0.01f);
            m_particle[i].angle = m_particle[i].time*Math::PI*0.2f;

            ts.x = 0.25f;
            ts.y = 0.50f;
            ti.x = ts.x+0.25f;
            ti.y = ts.y+0.25f;
        }

        if (m_particle[i].type == PARTISPHERE6)
        {
            if (progress >= 1.0f)
            {
                DeleteRank(i);
                continue;
            }

            m_particle[i].zoom = (1.0f-progress)*m_particle[i].dim.x;
            m_particle[i].intensity = progress*0.5f;

            ts.x = 0.125f;
            ts.y = 0.000f;
            ti.x = ts.x+0.125f;
            ti.y = ts.y+0.125f;
        }

        if (m_particle[i].type == PARTIPLOUF0)
        {
            if (progress >= 1.0f)
            {
                DeleteRank(i);
                continue;
            }

            m_particle[i].zoom = progress;
            m_particle[i].intensity = 1.0f-progress;

            ts.x = 0.50f;
            ts.y = 0.50f;
            ti.x = ts.x+0.25f;
            ti.y = ts.y+0.25f;
        }

        if (m_particle[i].type == PARTIDROP)
        {
            if (progress >= 1.0f ||
                m_particle[i].pos.y < m_water->GetLevel())
            {
                DeleteRank(i);
                continue;
            }

            m_particle[i].zoom = 1.0f-progress;
            m_particle[i].intensity = 1.0f-progress;

            ts.x = 0.750f;
            ts.y = 0.500f;
            ti.x = ts.x+0.125f;
            ti.y = ts.y+0.125f;
        }

        if (m_particle[i].type == PARTIWATER)
        {
            if (progress >= 1.0f ||
                m_particle[i].pos.y < m_water->GetLevel())
            {
                DeleteRank(i);
                continue;
            }

            m_particle[i].intensity = 1.0f-progress;

            ts.x = 0.125f;
            ts.y = 0.125f;
            ti.x = ts.x+0.125f;
            ti.y = ts.y+0.125f;
        }

        if (m_particle[i].type == PARTIRAY1)  // rayon tour ?
        {
            if (progress >= 1.0f)
            {
                DeleteRank(i);
                continue;
            }

            if (m_particle[i].testTime >= 0.2f)
            {
                m_particle[i].testTime = 0.0f;
                CObject* object = SearchObjectRay(m_particle[i].pos, m_particle[i].goal,
                                         m_particle[i].type, m_particle[i].objFather);
                if (object != nullptr)
                {
                    assert(object->Implements(ObjectInterfaceType::Damageable));
                    // (round 18, COLOBOT_RULES=towers) an enemy team's robot loses a part of its shield; stock: dead at once
                    float towerForce = std::numeric_limits<float>::infinity();
                    if (AcRule("towers") && object->GetTeam() != 0 && object->Implements(ObjectInterfaceType::Movable))
                    {
                        static const float dmg = AcRuleNum("COLOBOT_TOWER_DMG", 0.0075f);
                        towerForce = dmg;
                        GetLogger()->Info("ACTOWER t=%.2f tower=%d team=%d hit=%d hteam=%d shield=%.2f\n", m_main->GetGameTime(),
                                          m_particle[i].objFather != nullptr ? m_particle[i].objFather->GetID() : 0,
                                          m_particle[i].objFather != nullptr ? m_particle[i].objFather->GetTeam() : 0,
                                          object->GetID(), object->GetTeam(),
                                          object->Implements(ObjectInterfaceType::Shielded) ? dynamic_cast<CShieldedObject*>(object)->GetShield() : -1.0f);
                    }
                    dynamic_cast<CDamageableObject*>(object)->DamageObject(DamageType::Tower, towerForce, m_particle[i].objFather);
                }
            }

            ts.x = 0.00f;
            ts.y = 0.00f;
            ti.x = ts.x+0.25f;
            ti.y = ts.y+0.25f;
        }

        if (m_particle[i].type == PARTIRAY2 ||
            m_particle[i].type == PARTIRAY3)
        {
            if (progress >= 1.0f)
            {
                DeleteRank(i);
                continue;
            }

            ts.x = 0.00f;
            ts.y = 0.25f;
            ti.x = ts.x+0.25f;
            ti.y = ts.y+0.25f;
        }

        float dp = (1.0f/256.0f)/2.0f;
        m_particle[i].texSup.x = ts.x+dp;
        m_particle[i].texSup.y = ts.y+dp;
        m_particle[i].texInf.x = ti.x-dp;
        m_particle[i].texInf.y = ti.y-dp;
        m_particle[i].time     += rTime;
        m_particle[i].testTime += rTime;
    }
}

bool CParticle::TrackMove(int i, Math::Vector pos, float progress)
{
    if (i < 0 || i >= MAXTRACK)  return true;
    if (! m_track[i].used) return true;

    if (progress < 1.0f)  // particle exists?
    {
        int h = m_track[i].head;

        Math::Vector last;

        if ( m_track[i].posUsed == 1 ||
             m_track[i].last+m_track[i].step <= progress )
        {
            m_track[i].last = progress;
            last = m_track[i].pos[h];
            h ++;
            if (h == MAXTRACKLEN)  h = 0;
            if (m_track[i].posUsed < MAXTRACKLEN)  m_track[i].posUsed++;
        }
        else
        {
            int hh = h-1;
            if (hh < 0)  hh = MAXTRACKLEN-1;
            last = m_track[i].pos[hh];
        }
        m_track[i].pos[h] = pos;
        m_track[i].len[h] = Math::Distance(pos, last);

        m_track[i].head = h;

        m_track[i].intensity = 1.0f-progress;
    }
    else    // slow death of the track ?
    {
        m_track[i].intensity = 0.0f;
    }

    return (m_track[i].intensity <= 0.0f);
}

void CParticle::TrackDraw(int i, ParticleType type)
{
    // Calculates the total length memorized.
    float lTotal = 0.0f;
    int h = m_track[i].head;
    for (int counter = 0; counter < m_track[i].posUsed-1; counter++)
    {
        lTotal += m_track[i].len[h];
        h--;
        if (h < 0) h = MAXTRACKLEN-1;
    }

    Math::Matrix mat;
    mat.LoadIdentity();
    m_device->SetTransform(TRANSFORM_WORLD, mat);

    Math::Point texInf, texSup;

    if (type == PARTITRACK1)  // explosion technique?
    {
        texInf.x = 64.5f/256.0f;
        texInf.y = 21.0f/256.0f;
        texSup.x = 95.5f/256.0f;
        texSup.y = 22.0f/256.0f;  // orange
    }
    if (type == PARTITRACK2)  // blue spray?
    {
        texInf.x = 64.5f/256.0f;
        texInf.y = 13.0f/256.0f;
        texSup.x = 95.5f/256.0f;
        texSup.y = 14.0f/256.0f;  // blue
    }
    if (type == PARTITRACK3)  // spider?
    {
        texInf.x = 64.5f/256.0f;
        texInf.y =  5.0f/256.0f;
        texSup.x = 95.5f/256.0f;
        texSup.y =  6.0f/256.0f;  // brown
    }
    if (type == PARTITRACK4)  // insect explosion?
    {
        texInf.x = 64.5f/256.0f;
        texInf.y =  9.0f/256.0f;
        texSup.x = 95.5f/256.0f;
        texSup.y = 10.0f/256.0f;  // dark green
    }
    if (type == PARTITRACK5)  // derrick?
    {
        texInf.x = 64.5f/256.0f;
        texInf.y = 29.0f/256.0f;
        texSup.x = 95.5f/256.0f;
        texSup.y = 30.0f/256.0f;  // dark brown
    }
    if (type == PARTITRACK6)  // reset in/out?
    {
        texInf.x = 64.5f/256.0f;
        texInf.y = 17.0f/256.0f;
        texSup.x = 95.5f/256.0f;
        texSup.y = 18.0f/256.0f;  // cyan
    }
    if (type == PARTITRACK7)  // win-1?
    {
        texInf.x = 64.5f/256.0f;
        texInf.y = 41.0f/256.0f;
        texSup.x = 95.5f/256.0f;
        texSup.y = 42.0f/256.0f;  // orange
    }
    if (type == PARTITRACK8)  // win-2?
    {
        texInf.x = 64.5f/256.0f;
        texInf.y = 45.0f/256.0f;
        texSup.x = 95.5f/256.0f;
        texSup.y = 46.0f/256.0f;  // yellow
    }
    if (type == PARTITRACK9)  // win-3?
    {
        texInf.x = 64.5f/256.0f;
        texInf.y = 49.0f/256.0f;
        texSup.x = 95.5f/256.0f;
        texSup.y = 50.0f/256.0f;  // red
    }
    if (type == PARTITRACK10)  // win-4?
    {
        texInf.x = 64.5f/256.0f;
        texInf.y = 53.0f/256.0f;
        texSup.x = 95.5f/256.0f;
        texSup.y = 54.0f/256.0f;  // violet
    }
    if (type == PARTITRACK11)  // phazer shot?
    {
        texInf.x = 64.5f/256.0f;
        texInf.y = 21.0f/256.0f;
        texSup.x = 95.5f/256.0f;
        texSup.y = 22.0f/256.0f;  // orange
    }
    if (type == PARTITRACK12)  // drag reactor?
    {
        texInf.x = 64.5f/256.0f;
        texInf.y = 21.0f/256.0f;
        texSup.x = 95.5f/256.0f;
        texSup.y = 22.0f/256.0f;  // orange
    }

    h  = m_track[i].head;
    Math::Vector p1 = m_track[i].pos[h];
    float f1 = m_track[i].intensity;

    Math::Vector eye = m_engine->GetEyePt();
    float a = Math::RotateAngle(eye.x-p1.x, eye.z-p1.z);

    Vertex vertex[4];
    Math::Vector corner[4];

    for (int counter = 0; counter < m_track[i].posUsed-1; counter++)
    {
        float f2 = f1-(m_track[i].len[h]/lTotal);
        if (f2 < 0.0f) f2 = 0.0f;

        h --;
        if (h < 0) h = MAXTRACKLEN-1;

        Math::Vector p2 = m_track[i].pos[h];

        Math::Vector n = Normalize(p1-eye);

        Math::Vector p;
        Math::Point rot;

        p = p1;
        p.x += f1*m_track[i].width;
        rot = Math::RotatePoint(Math::Point(p1.x, p1.z), a+Math::PI/2.0f, Math::Point(p.x, p.z));
        corner[0].x = rot.x;
        corner[0].y = p1.y;
        corner[0].z = rot.y;
        rot = Math::RotatePoint(Math::Point(p1.x, p1.z), a-Math::PI/2.0f, Math::Point(p.x, p.z));
        corner[1].x = rot.x;
        corner[1].y = p1.y;
        corner[1].z = rot.y;

        p = p2;
        p.x += f2*m_track[i].width;
        rot = Math::RotatePoint(Math::Point(p2.x, p2.z), a+Math::PI/2.0f, Math::Point(p.x, p.z));
        corner[2].x = rot.x;
        corner[2].y = p2.y;
        corner[2].z = rot.y;
        rot = Math::RotatePoint(Math::Point(p2.x, p2.z), a-Math::PI/2.0f, Math::Point(p.x, p.z));
        corner[3].x = rot.x;
        corner[3].y = p2.y;
        corner[3].z = rot.y;

        if (p2.y < p1.y)
        {
            vertex[0] = Vertex(corner[1], n, Math::Point(texSup.x, texSup.y));
            vertex[1] = Vertex(corner[0], n, Math::Point(texInf.x, texSup.y));
            vertex[2] = Vertex(corner[3], n, Math::Point(texSup.x, texInf.y));
            vertex[3] = Vertex(corner[2], n, Math::Point(texInf.x, texInf.y));
        }
        else
        {
            vertex[0] = Vertex(corner[0], n, Math::Point(texSup.x, texSup.y));
            vertex[1] = Vertex(corner[1], n, Math::Point(texInf.x, texSup.y));
            vertex[2] = Vertex(corner[2], n, Math::Point(texSup.x, texInf.y));
            vertex[3] = Vertex(corner[3], n, Math::Point(texInf.x, texInf.y));
        }

        m_device->DrawPrimitive(PRIMITIVE_TRIANGLE_STRIP, vertex, 4);
        m_engine->AddStatisticTriangle(2);

        if (f2 < 0.0f) break;
        f1 = f2;
        p1 = p2;
    }
}

void CParticle::DrawParticleTriangle(int i)
{
    if (m_particle[i].zoom == 0.0f)  return;

    Math::Vector eye = m_engine->GetEyePt();
    Math::Vector pos = m_particle[i].pos;

    CObject* object = m_particle[i].objLink;
    if (object != nullptr)
        pos += object->GetPosition();

    Math::Vector angle;
    angle.x = -Math::RotateAngle(Math::DistanceProjected(pos, eye), pos.y-eye.y);
    angle.y = Math::RotateAngle(pos.z-eye.z, pos.x-eye.x);
    angle.z = m_particle[i].angle;

    Math::Matrix mat;
    Math::LoadRotationXZYMatrix(mat, angle);
    mat.Set(1, 4, pos.x);
    mat.Set(2, 4, pos.y);
    mat.Set(3, 4, pos.z);
    m_device->SetTransform(TRANSFORM_WORLD, mat);

    m_device->DrawPrimitive(PRIMITIVE_TRIANGLES, m_triangle[i].triangle, 3);
    m_engine->AddStatisticTriangle(1);
}

void CParticle::DrawParticleNorm(int i)
{
    float zoom = m_particle[i].zoom;

    if (zoom == 0.0f) return;
    if (m_particle[i].intensity == 0.0f) return;


    Math::Vector corner[4];
    Vertex vertex[4];

    if (m_particle[i].sheet == SH_INTERFACE)
    {
        Math::Vector pos = m_particle[i].pos;

        Math::Vector n(0.0f, 0.0f, -1.0f);

        Math::Point dim;
        dim.x = m_particle[i].dim.x * zoom;
        dim.y = m_particle[i].dim.y * zoom;

        corner[0].x = pos.x+dim.x;
        corner[0].y = pos.y+dim.y;
        corner[0].z = 0.0f;

        corner[1].x = pos.x-dim.x;
        corner[1].y = pos.y+dim.y;
        corner[1].z = 0.0f;

        corner[2].x = pos.x+dim.x;
        corner[2].y = pos.y-dim.y;
        corner[2].z = 0.0f;

        corner[3].x = pos.x-dim.x;
        corner[3].y = pos.y-dim.y;
        corner[3].z = 0.0f;

        vertex[0] = Vertex(corner[1], n, Math::Point(m_particle[i].texSup.x, m_particle[i].texSup.y));
        vertex[1] = Vertex(corner[0], n, Math::Point(m_particle[i].texInf.x, m_particle[i].texSup.y));
        vertex[2] = Vertex(corner[3], n, Math::Point(m_particle[i].texSup.x, m_particle[i].texInf.y));
        vertex[3] = Vertex(corner[2], n, Math::Point(m_particle[i].texInf.x, m_particle[i].texInf.y));

        m_device->DrawPrimitive(PRIMITIVE_TRIANGLE_STRIP, vertex, 4);
        m_engine->AddStatisticTriangle(2);
    }
    else
    {
        Math::Vector eye = m_engine->GetEyePt();
        Math::Vector pos = m_particle[i].pos;

        CObject* object = m_particle[i].objLink;
        if (object != nullptr)
            pos += object->GetPosition();

        Math::Vector angle;
        angle.x = -Math::RotateAngle(Math::DistanceProjected(pos, eye), pos.y-eye.y);
        angle.y = Math::RotateAngle(pos.z-eye.z, pos.x-eye.x);
        angle.z = m_particle[i].angle;

        Math::Matrix mat;
        Math::LoadRotationXZYMatrix(mat, angle);
        mat.Set(1, 4, pos.x);
        mat.Set(2, 4, pos.y);
        mat.Set(3, 4, pos.z);
        m_device->SetTransform(TRANSFORM_WORLD, mat);

        Math::Vector n(0.0f, 0.0f, -1.0f);

        Math::Point dim;
        dim.x = m_particle[i].dim.x * zoom;
        dim.y = m_particle[i].dim.y * zoom;

        corner[0].x =  dim.x;
        corner[0].y =  dim.y;
        corner[0].z =  0.0f;

        corner[1].x = -dim.x;
        corner[1].y =  dim.y;
        corner[1].z =  0.0f;

        corner[2].x =  dim.x;
        corner[2].y = -dim.y;
        corner[2].z =  0.0f;

        corner[3].x = -dim.x;
        corner[3].y = -dim.y;
        corner[3].z =  0.0f;

        vertex[0] = Vertex(corner[1], n, Math::Point(m_particle[i].texSup.x, m_particle[i].texSup.y));
        vertex[1] = Vertex(corner[0], n, Math::Point(m_particle[i].texInf.x, m_particle[i].texSup.y));
        vertex[2] = Vertex(corner[3], n, Math::Point(m_particle[i].texSup.x, m_particle[i].texInf.y));
        vertex[3] = Vertex(corner[2], n, Math::Point(m_particle[i].texInf.x, m_particle[i].texInf.y));

        m_device->DrawPrimitive(PRIMITIVE_TRIANGLE_STRIP, vertex, 4, m_particle[i].color);
        m_engine->AddStatisticTriangle(2);
    }
}

void CParticle::DrawParticleFlat(int i)
{
    if (m_particle[i].zoom == 0.0f) return;
    if (m_particle[i].intensity == 0.0f) return;

    Math::Vector pos = m_particle[i].pos;

    CObject* object = m_particle[i].objLink;
    if (object != nullptr)
        pos += object->GetPosition();

    Math::Vector angle;
    angle.x = Math::PI/2.0f;
    angle.y = 0.0f;
    angle.z = m_particle[i].angle;

    if (m_engine->GetRankView() == 1)  // underwater?
        pos.y -= 1.0f;

    Math::Vector eye = m_engine->GetEyePt();
    if (pos.y > eye.y)  // seen from below?
        angle.x = -Math::PI/2.0f;

    Math::Matrix mat;
    Math::LoadRotationXZYMatrix(mat, angle);
    mat.Set(1, 4, pos.x);
    mat.Set(2, 4, pos.y);
    mat.Set(3, 4, pos.z);
    m_device->SetTransform(TRANSFORM_WORLD, mat);

    Math::Vector n(0.0f, 0.0f, -1.0f);

    Math::Point dim;
    dim.x = m_particle[i].dim.x * m_particle[i].zoom;
    dim.y = m_particle[i].dim.y * m_particle[i].zoom;

    Math::Vector corner[4];
    corner[0].x =  dim.x;
    corner[0].y =  dim.y;
    corner[0].z =  0.0f;

    corner[1].x = -dim.x;
    corner[1].y =  dim.y;
    corner[1].z =  0.0f;

    corner[2].x =  dim.x;
    corner[2].y = -dim.y;
    corner[2].z =  0.0f;

    corner[3].x = -dim.x;
    corner[3].y = -dim.y;
    corner[3].z =  0.0f;

    Vertex vertex[4];
    vertex[0] = Vertex(corner[1], n, Math::Point(m_particle[i].texSup.x, m_particle[i].texSup.y));
    vertex[1] = Vertex(corner[0], n, Math::Point(m_particle[i].texInf.x, m_particle[i].texSup.y));
    vertex[2] = Vertex(corner[3], n, Math::Point(m_particle[i].texSup.x, m_particle[i].texInf.y));
    vertex[3] = Vertex(corner[2], n, Math::Point(m_particle[i].texInf.x, m_particle[i].texInf.y));

    m_device->DrawPrimitive(PRIMITIVE_TRIANGLE_STRIP, vertex, 4);
    m_engine->AddStatisticTriangle(2);
}

void CParticle::DrawParticleFog(int i)
{
    if (!m_engine->GetFog()) return;
    if (m_particle[i].intensity == 0.0f) return;

    Math::Vector pos = m_particle[i].pos;

    Math::Point dim;
    dim.x = m_particle[i].dim.x;
    dim.y = m_particle[i].dim.y;

    Math::Point zoom;

    if ( m_particle[i].type == PARTIFOG0 ||
         m_particle[i].type == PARTIFOG2 ||
         m_particle[i].type == PARTIFOG4 ||
         m_particle[i].type == PARTIFOG6 )
    {
        zoom.x = 1.0f+sinf(m_particle[i].zoom*2.0f)/6.0f;
        zoom.y = 1.0f+cosf(m_particle[i].zoom*2.7f)/6.0f;
    }
    if ( m_particle[i].type == PARTIFOG1 ||
         m_particle[i].type == PARTIFOG3 ||
         m_particle[i].type == PARTIFOG5 ||
         m_particle[i].type == PARTIFOG7 )
    {
        zoom.x = 1.0f+sinf(m_particle[i].zoom*3.0f)/6.0f;
        zoom.y = 1.0f+cosf(m_particle[i].zoom*3.7f)/6.0f;
    }

    dim.x *= zoom.x;
    dim.y *= zoom.y;

    CObject* object = m_particle[i].objLink;
    if (object != nullptr)
        pos += object->GetPosition();

    Math::Vector angle;
    angle.x = Math::PI/2.0f;
    angle.y = 0.0f;
    angle.z = m_particle[i].angle;

    if (m_engine->GetRankView() == 1)  // underwater?
        pos.y -= 1.0f;

    Math::Vector eye = m_engine->GetEyePt();
    if (pos.y > eye.y)  // seen from below?
        angle.x = -Math::PI/2.0f;

    Math::Matrix mat;
    Math::LoadRotationXZYMatrix(mat, angle);
    mat.Set(1, 4, pos.x);
    mat.Set(2, 4, pos.y);
    mat.Set(3, 4, pos.z);
    m_device->SetTransform(TRANSFORM_WORLD, mat);

    Math::Vector n(0.0f, 0.0f, -1.0f);

    Math::Vector corner[4];

    corner[0].x =  dim.x;
    corner[0].y =  dim.y;
    corner[0].z =  0.0f;

    corner[1].x = -dim.x;
    corner[1].y =  dim.y;
    corner[1].z =  0.0f;

    corner[2].x =  dim.x;
    corner[2].y = -dim.y;
    corner[2].z =  0.0f;

    corner[3].x = -dim.x;
    corner[3].y = -dim.y;
    corner[3].z =  0.0f;

    Vertex vertex[4];

    vertex[0] = Vertex(corner[1], n, Math::Point(m_particle[i].texSup.x, m_particle[i].texSup.y));
    vertex[1] = Vertex(corner[0], n, Math::Point(m_particle[i].texInf.x, m_particle[i].texSup.y));
    vertex[2] = Vertex(corner[3], n, Math::Point(m_particle[i].texSup.x, m_particle[i].texInf.y));
    vertex[3] = Vertex(corner[2], n, Math::Point(m_particle[i].texInf.x, m_particle[i].texInf.y));

    m_device->DrawPrimitive(PRIMITIVE_TRIANGLE_STRIP, vertex, 4);
    m_engine->AddStatisticTriangle(2);
}

// Autocolobot (2026-12-10): the jitter of ray particles (lightning, the flyer's beams) is drawn per rendered frame, so
// it uses its own generator, not rand(): a game with a UI then draws the same game random numbers as a headless one,
// and with the fixed step (COLOBOT_FIXED_STEP) a seeded game replays exactly at any frame rate. Original: PartRand().
static float RenderRand()
{
    static unsigned int state = 0x2545F491u;
    state = state * 1664525u + 1013904223u;   // LCG (Numerical Recipes)
    return (state >> 8) / 16777216.0f;        // [0, 1)
}

void CParticle::DrawParticleRay(int i)
{
    if (m_particle[i].zoom == 0.0f)  return;
    if (m_particle[i].intensity == 0.0f)  return;

    Math::Vector eye = m_engine->GetEyePt();
    Math::Vector pos = m_particle[i].pos;
    Math::Vector goal = m_particle[i].goal;

    CObject* object = m_particle[i].objLink;
    if (object != nullptr)
        pos += object->GetPosition();

    float a = Math::RotateAngle(Math::Point(pos.x,pos.z), Math::Point(goal.x,goal.z), Math::Point(eye.x,eye.z));
    bool left = (a < Math::PI);

    Math::Vector proj = Math::Projection(pos, goal, eye);
    Math::Vector angle;
    angle.x = -Math::RotateAngle(Math::DistanceProjected(proj, eye), proj.y-eye.y);
    angle.y = Math::RotateAngle(pos.z-goal.z, pos.x-goal.x)+Math::PI/2.0f;
    angle.z = -Math::RotateAngle(Math::DistanceProjected(pos, goal), pos.y-goal.y);
    if (left)  angle.x = -angle.x;

    Math::Matrix mat;
    Math::LoadRotationZXYMatrix(mat, angle);
    mat.Set(1, 4, pos.x);
    mat.Set(2, 4, pos.y);
    mat.Set(3, 4, pos.z);
    m_device->SetTransform(TRANSFORM_WORLD, mat);

    Math::Vector n(0.0f, 0.0f, left ? 1.0f : -1.0f);

    Math::Point dim;
    dim.x = m_particle[i].dim.x * m_particle[i].zoom;
    dim.y = m_particle[i].dim.y * m_particle[i].zoom;

    if (left) dim.y = -dim.y;

    float len = Math::Distance(pos, goal);
    float adv = 0.0f;

    int step = static_cast<int>((len/(dim.x*2.0f))+1);

    float vario1, vario2;

    if (step == 1)
    {
        vario1 = 1.0f;
        vario2 = 1.0f;
    }
    else
    {
        vario1 = 0.0f;
        vario2 = 2.0f;
    }

    int first, last;

    if (m_particle[i].type == PARTIRAY2)
    {
        first = 0;
        last  = step;
        vario1 = 0.0f;
        vario2 = 0.0f;
    }
    else if (m_particle[i].type == PARTIRAY3)
    {
        if (m_particle[i].time < m_particle[i].duration*0.40f)
        {
            float prop = m_particle[i].time / (m_particle[i].duration*0.40f);
            first = 0;
            last  = static_cast<int>(prop*step);
        }
        else if (m_particle[i].time < m_particle[i].duration*0.60f)
        {
            first = 0;
            last  = step;
        }
        else
        {
            float prop = (m_particle[i].time-m_particle[i].duration*0.60f) / (m_particle[i].duration*0.40f);
            first = static_cast<int>(prop*step);
            last  = step;
        }
    }
    else
    {
        if (m_particle[i].time < m_particle[i].duration*0.50f)
        {
            float prop = m_particle[i].time / (m_particle[i].duration*0.50f);
            first = 0;
            last  = static_cast<int>(prop*step);
        }
        else if (m_particle[i].time < m_particle[i].duration*0.75f)
        {
            first = 0;
            last  = step;
        }
        else
        {
            float prop = (m_particle[i].time-m_particle[i].duration*0.75f) / (m_particle[i].duration*0.25f);
            first = static_cast<int>(prop*step);
            last  = step;
        }
    }

    Math::Vector corner[4];

    corner[0].x = adv;
    corner[2].x = adv;
    corner[0].y =  dim.y;
    corner[2].y = -dim.y;
    corner[0].z = (RenderRand()-0.5f)*vario1;
    corner[1].z = (RenderRand()-0.5f)*vario1;
    corner[2].z = (RenderRand()-0.5f)*vario1;
    corner[3].z = (RenderRand()-0.5f)*vario1;

    Vertex vertex[4];

    for (int rank = 0; rank < step; rank++)
    {
        corner[1].x = corner[0].x;
        corner[3].x = corner[2].x;
        corner[0].x = adv+dim.x*2.0f+(RenderRand()-0.5f)*vario2;
        corner[2].x = adv+dim.x*2.0f+(RenderRand()-0.5f)*vario2;

        corner[1].y = corner[0].y;
        corner[3].y = corner[2].y;
        corner[0].y =  dim.y+(RenderRand()-0.5f)*vario2;
        corner[2].y = -dim.y+(RenderRand()-0.5f)*vario2;

        if (rank >= first && rank <= last)
        {
            Math::Point texInf = m_particle[i].texInf;
            Math::Point texSup = m_particle[i].texSup;

            int r = static_cast<int>(RenderRand()*16.0f) % 16;   // Autocolobot (2026-12-12): was rand() % 16, per drawn frame
            texInf.x += 0.25f*(r/4);
            texSup.x += 0.25f*(r/4);
            if (r % 2 < 1 && adv > 0.0f && m_particle[i].type != PARTIRAY1)
                Math::Swap(texInf.x, texSup.x);

            if (r % 4 < 2)
                Math::Swap(texInf.y, texSup.y);

            vertex[0] = Vertex(corner[1], n, Math::Point(texSup.x, texSup.y));
            vertex[1] = Vertex(corner[0], n, Math::Point(texInf.x, texSup.y));
            vertex[2] = Vertex(corner[3], n, Math::Point(texSup.x, texInf.y));
            vertex[3] = Vertex(corner[2], n, Math::Point(texInf.x, texInf.y));

            m_device->DrawPrimitive(PRIMITIVE_TRIANGLE_STRIP, vertex, 4);
            m_engine->AddStatisticTriangle(2);
        }
        adv += dim.x*2.0f;
    }
}

void CParticle::DrawParticleSphere(int i)
{
    float zoom = m_particle[i].zoom;

    if (zoom == 0.0f) return;

    m_engine->SetState(ENG_RSTATE_TTEXTURE_BLACK | ENG_RSTATE_2FACE | ENG_RSTATE_WRAP,
                       IntensityToColor(m_particle[i].intensity));

    Math::Matrix mat;
    mat.LoadIdentity();
    mat.Set(1, 1, zoom);
    mat.Set(2, 2, zoom);
    mat.Set(3, 3, zoom);
    mat.Set(1, 4, m_particle[i].pos.x);
    mat.Set(2, 4, m_particle[i].pos.y);
    mat.Set(3, 4, m_particle[i].pos.z);

    if (m_particle[i].angle != 0.0f)
    {
        Math::Vector angle;
        angle.x = m_particle[i].angle*0.4f;
        angle.y = m_particle[i].angle*1.0f;
        angle.z = m_particle[i].angle*0.7f;
        Math::Matrix rot;
        Math::LoadRotationZXYMatrix(rot, angle);
        mat = Math::MultiplyMatrices(mat, rot);
    }

    m_device->SetTransform(TRANSFORM_WORLD, mat);

    Math::Point ts, ti;
    ts.x = m_particle[i].texSup.x;
    ts.y = m_particle[i].texSup.y;
    ti.x = m_particle[i].texInf.x;
    ti.y = m_particle[i].texInf.y;

    int numRings, numSegments;

    // Choose a tesselation level.
    if ( m_particle[i].type == PARTISPHERE3 ||
         m_particle[i].type == PARTISPHERE5 )
    {
        numRings    = 16;
        numSegments = 16;
    }
    else
    {
        numRings    = 8;
        numSegments = 10;
    }

    // Establish constants used in sphere generation.
    float deltaRingAngle = Math::PI/numRings;
    float deltaSegAngle  = 2.0f*Math::PI/numSegments;

    Vertex vertex[2*16*(16+1)];

    // Generate the group of rings for the sphere.
    int j = 0;
    for (int ring = 0; ring < numRings; ring++)
    {
        float r0   = sinf((ring+0)*deltaRingAngle);
        float r1   = sinf((ring+1)*deltaRingAngle);

        Math::Vector v0, v1;

        v0.y = cosf((ring+0)*deltaRingAngle);
        v1.y = cosf((ring+1)*deltaRingAngle);

        float tv0 = (ring+0)/static_cast<float>(numRings);
        float tv1 = (ring+1)/static_cast<float>(numRings);
        tv0 = ts.y+(ti.y-ts.y)*tv0;
        tv1 = ts.y+(ti.y-ts.y)*tv1;

        // Generate the group of segments for the current ring.
        for (int seg = 0; seg < numSegments+1; seg++)
        {
            v0.x = r0*sinf(seg*deltaSegAngle);
            v0.z = r0*cosf(seg*deltaSegAngle);
            v1.x = r1*sinf(seg*deltaSegAngle);
            v1.z = r1*cosf(seg*deltaSegAngle);

            // Add two vertices to the strip which makes up the sphere.
            float tu0 = (static_cast<float>(seg))/numSegments;
            tu0 = ts.x+(ti.x-ts.x)*tu0;
            float tu1 = tu0;

            vertex[j++] = Vertex(v0, v0, Math::Point(tu0, tv0));
            vertex[j++] = Vertex(v1, v1, Math::Point(tu1, tv1));
        }
    }

    m_device->DrawPrimitive(PRIMITIVE_TRIANGLE_STRIP, vertex, j);
    m_engine->AddStatisticTriangle(j);

    m_engine->SetState(ENG_RSTATE_TTEXTURE_BLACK, IntensityToColor(m_particle[i].intensity));
}

//! Returns the height depending on the progress
static float ProgressCylinder(float progress)
{
    if (progress < 0.5f)
        return 1.0f - (powf(1.0f-progress*2.0f, 2.0f));
    else
        return 1.0f - (powf(progress*2.0f-1.0f, 2.0f));
}

void CParticle::DrawParticleCylinder(int i)
{
    float progress = m_particle[i].zoom;
    float zoom = m_particle[i].dim.x;
    float diam = m_particle[i].dim.y;
    if (progress >= 1.0f || zoom == 0.0f)  return;

    m_engine->SetState(ENG_RSTATE_TTEXTURE_BLACK | ENG_RSTATE_2FACE | ENG_RSTATE_WRAP,
                       IntensityToColor(m_particle[i].intensity));

    Math::Matrix mat;
    mat.LoadIdentity();
    mat.Set(1, 1, zoom);
    mat.Set(2, 2, zoom);
    mat.Set(3, 3, zoom);
    mat.Set(1, 4, m_particle[i].pos.x);
    mat.Set(2, 4, m_particle[i].pos.y);
    mat.Set(3, 4, m_particle[i].pos.z);
    m_device->SetTransform(TRANSFORM_WORLD, mat);

    Math::Point ts, ti;
    ts.x = m_particle[i].texSup.x;
    ts.y = m_particle[i].texSup.y;
    ti.x = m_particle[i].texInf.x;
    ti.y = m_particle[i].texInf.y;

    int numRings = 5;
    int numSegments = 10;
    float deltaSegAngle  = 2.0f*Math::PI/numSegments;

    float h[6] = { 0.0f };
    float d[6] = { 0.0f };

    if (m_particle[i].type == PARTIPLOUF0)
    {
        float p1 = progress;  // front
        float p2 = powf(progress, 5.0f);  // back

        for (int ring = 0; ring <= numRings; ring++)
        {
            float pp = p2+(p1-p2)*(static_cast<float>(ring)/numRings);
            d[ring] = diam/zoom+pp*2.0f;
            h[ring] = ProgressCylinder(pp);
        }
    }

    Vertex vertex[2*5*(10+1)];

    int j = 0;
    for (int ring = 0; ring < numRings; ring++)
    {
        Math::Vector v0, v1;

        float r0   = 1.0f*d[ring+0];  // radius at the base
        float r1   = 1.0f*d[ring+1];  // radius at the top

        v0.y = 1.0f*h[ring+0];  // bottom
        v1.y = 1.0f*h[ring+1];  // top

        float tv0 = 1.0f-(ring+0)*(1.0f/numRings);
        float tv1 = 1.0f-(ring+1)*(1.0f/numRings);
        tv0 = ts.y+(ti.y-ts.y)*tv0;
        tv1 = ts.y+(ti.y-ts.y)*tv1;

        for (int seg = 0; seg < numSegments+1; seg++)
        {
            v0.x = r0*sinf(seg*deltaSegAngle);
            v0.z = r0*cosf(seg*deltaSegAngle);
            v1.x = r1*sinf(seg*deltaSegAngle);
            v1.z = r1*cosf(seg*deltaSegAngle);

            float tu0 = (seg % 2) ? 0.0f : 1.0f;
            tu0 = ts.x+(ti.x-ts.x)*tu0;
            float tu1 = tu0;

            vertex[j++] = Vertex(v0, v0, Math::Point(tu0, tv0));
            vertex[j++] = Vertex(v1, v1, Math::Point(tu1, tv1));
        }
    }

    m_device->DrawPrimitive(PRIMITIVE_TRIANGLE_STRIP, vertex, j);
    m_engine->AddStatisticTriangle(j);

    m_engine->SetState(ENG_RSTATE_TTEXTURE_BLACK, IntensityToColor(m_particle[i].intensity));
}

void CParticle::DrawParticleText(int i)
{
    CharTexture tex = m_engine->GetText()->GetCharTexture(static_cast<UTF8Char>(m_particle[i].text), FONT_STUDIO, FONT_SIZE_BIG*2.0f);
    if (tex.id == 0) return;

    m_device->SetTexture(0, tex.id);
    m_engine->SetState(ENG_RSTATE_TTEXTURE_ALPHA, IntensityToColor(m_particle[i].intensity));

    Math::IntPoint fontTextureSize = m_engine->GetText()->GetFontTextureSize();
    m_particle[i].texSup.x = static_cast<float>(tex.charPos.x) / fontTextureSize.x;
    m_particle[i].texSup.y = static_cast<float>(tex.charPos.y) / fontTextureSize.y;
    m_particle[i].texInf.x = static_cast<float>(tex.charPos.x + tex.charSize.x) / fontTextureSize.x;
    m_particle[i].texInf.y = static_cast<float>(tex.charPos.y + tex.charSize.y) / fontTextureSize.y;
    m_particle[i].color = Color(0.0f, 0.0f, 0.0f);

    DrawParticleNorm(i);
}

void CParticle::DrawParticleWheel(int i)
{
    float dist = Math::DistanceProjected(m_engine->GetEyePt(), m_wheelTrace[i].pos[0]);
    if (dist > 300.0f)  return;

    if (m_wheelTrace[i].color == TraceColor::BlackArrow || m_wheelTrace[i].color == TraceColor::RedArrow)
    {
        m_engine->SetTexture("textures/effect03.png");
        m_engine->SetState(ENG_RSTATE_ALPHA);

        Math::Vector pos[4];
        pos[0] = m_wheelTrace[i].pos[0];
        pos[1] = m_wheelTrace[i].pos[1];
        pos[2] = m_wheelTrace[i].pos[2];
        pos[3] = m_wheelTrace[i].pos[3];

        Math::Vector n(0.0f, 1.0f, 0.0f);

        Math::Point ts(160.0f/256.0f, 224.0f/256.0f);
        Math::Point ti(ts.x+16.0f/256.0f, ts.y+16.0f/256.0f);

        float dp = (1.0f/256.0f)/2.0f;
        ts.x = ts.x+dp;
        ts.y = ts.y+dp;
        ti.x = ti.x-dp;
        ti.y = ti.y-dp;

        Vertex vertex[4];
        vertex[0] = Vertex(pos[0], n, Math::Point(ts.x, ts.y));
        vertex[1] = Vertex(pos[1], n, Math::Point(ti.x, ts.y));
        vertex[2] = Vertex(pos[2], n, Math::Point(ts.x, ti.y));
        vertex[3] = Vertex(pos[3], n, Math::Point(ti.x, ti.y));

        m_device->DrawPrimitive(PRIMITIVE_TRIANGLE_STRIP, vertex, 4, TraceColorColor(m_wheelTrace[i].color));
        m_engine->AddStatisticTriangle(2);

        m_engine->SetState(ENG_RSTATE_OPAQUE_COLOR);
    }
    else
    {
        Math::Vector pos[4];
        pos[0] = m_wheelTrace[i].pos[0];
        pos[1] = m_wheelTrace[i].pos[1];
        pos[2] = m_wheelTrace[i].pos[2];
        pos[3] = m_wheelTrace[i].pos[3];

        Math::Vector n(0.0f, 1.0f, 0.0f);

        Vertex vertex[4];
        vertex[0] = Vertex(pos[0], n);
        vertex[1] = Vertex(pos[1], n);
        vertex[2] = Vertex(pos[2], n);
        vertex[3] = Vertex(pos[3], n);

        m_device->DrawPrimitive(PRIMITIVE_TRIANGLE_STRIP, vertex, 4, TraceColorColor(m_wheelTrace[i].color));
        m_engine->AddStatisticTriangle(2);
    }
}

void CParticle::DrawParticle(int sheet)
{
    // Draw the basic particles of triangles.
    if (m_totalInterface[0][sheet] > 0)
    {
        for (int i = 0; i < MAXPARTICULE; i++)
        {
            if (!m_particle[i].used)  continue;
            if (m_particle[i].sheet != sheet)  continue;
            if (m_particle[i].type == PARTIPART)  continue;

            m_engine->SetTexture(!m_triangle[i].tex1Name.empty() ? "textures/"+m_triangle[i].tex1Name : "");
            m_engine->SetMaterial(m_triangle[i].material);
            m_engine->SetState(m_triangle[i].state);
            DrawParticleTriangle(i);
        }
    }

    Material mat;
    mat.diffuse.r = 1.0f;
    mat.diffuse.g = 1.0f;
    mat.diffuse.b = 1.0f;  // white
    mat.ambient.r = 0.5f;
    mat.ambient.g = 0.5f;
    mat.ambient.b = 0.5f;
    m_engine->SetMaterial(mat);

    // Draw tire marks.
    if (m_wheelTraceTotal > 0 && sheet == SH_WORLD)
    {
        m_engine->SetState(ENG_RSTATE_OPAQUE_COLOR);
        Math::Matrix matrix;
        matrix.LoadIdentity();
        m_device->SetTransform(TRANSFORM_WORLD, matrix);

        for (int i = 0; i < m_wheelTraceTotal; i++)
            DrawParticleWheel(i);
    }

    // Autocolobot web: a slow machine draws only a share of the cosmetic sprites (CEngine::SetParticleDraw). Every
    // particle still exists and is simulated, so the game (and its random stream) is the same at any setting; a slot
    // is drawn or not for a particle's whole life. Shots, tracers, rays and the large one-off shapes are always drawn.
    const int drawShare = static_cast<int>(m_engine->GetParticleDraw()*100.0f + 0.5f);

    for (int t = MAXPARTITYPE-1; t >= 1; t--)  // black behind!
    {
        if (m_totalInterface[t][sheet] == 0)  continue;

        bool loadTexture = false;

        int state;
        if (t == 4) state = ENG_RSTATE_TTEXTURE_WHITE;  // effect03.png
        else        state = ENG_RSTATE_TTEXTURE_BLACK;  // effect[00..02].png
        m_engine->SetState(state);

        for (int j = 0; j < MAXPARTICULE; j++)
        {
            int i = MAXPARTICULE*t+j;
            if (!m_particle[i].used)  continue;
            if (m_particle[i].sheet != sheet)  continue;

            if (!loadTexture && t != 5)
            {
                std::string name;
                NameParticle(name, t);
                m_engine->SetTexture("textures/"+name);
                loadTexture = true;
            }

            int r = m_particle[i].trackRank;
            if (r != -1)
            {
                m_engine->SetState(state);
                TrackDraw(r, m_particle[i].type);  // draws the drag
                if (!m_track[r].drawParticle)  continue;
            }
            else if (drawShare < 100 && sheet == SH_WORLD && (j*37)%100 >= drawShare && !m_particle[i].ray)
            {
                const ParticleType pt = m_particle[i].type;
                const bool keep = (pt >= PARTIGUN1 && pt <= PARTIGUN4) ||
                                  pt == PARTIFLIC || pt == PARTISHOW || pt == PARTICHOC || pt == PARTIGFLAT ||
                                  (pt >= PARTIFOG0 && pt <= PARTIFOG7) || (pt >= PARTISPHERE0 && pt <= PARTISPHERE6) ||
                                  pt == PARTIPLOUF0;
                if (!keep)  continue;
            }

            m_engine->SetState(state, IntensityToColor(m_particle[i].intensity));

            if (m_particle[i].ray)  // ray?
            {
                DrawParticleRay(i);
            }
            else if ( m_particle[i].type == PARTIFLIC  ||  // circle in the water?
                      m_particle[i].type == PARTISHOW  ||
                      m_particle[i].type == PARTICHOC  ||
                      m_particle[i].type == PARTIGFLAT )
            {
                DrawParticleFlat(i);
            }
            else if ( m_particle[i].type >= PARTIFOG0 &&
                      m_particle[i].type <= PARTIFOG7 )
            {
                DrawParticleFog(i);
            }
            else if ( m_particle[i].type >= PARTISPHERE0 &&
                      m_particle[i].type <= PARTISPHERE6 )  // sphere?
            {
                DrawParticleSphere(i);
            }
            else if ( m_particle[i].type == PARTIPLOUF0 )  // cylinder?
            {
                DrawParticleCylinder(i);
            }
            else if ( m_particle[i].type == PARTIVIRUS )
            {
                DrawParticleText(i);
            }
            else    // normal?
            {
                DrawParticleNorm(i);
                if (m_particle[i].type == PARTIGUN1 && LookGet("look", 0.0f) > 1.5f) AcDrawShotExtras(i);
            }
        }
    }
    AcDrawStreaks();
}

// Autocolobot look 2: the shots' team streaks noted by AcDrawShotExtras, in one draw call (fs_normal.glsl kind 7, z = 1)
void CParticle::AcDrawStreaks()
{
    if (m_acStreaks.empty()) return;
    m_engine->SetState(ENG_RSTATE_TTEXTURE_BLACK, Color(1.0f, 1.0f, 1.0f, 1.0f));
    Math::Matrix identity;
    identity.LoadIdentity();
    m_device->SetTransform(TRANSFORM_WORLD, identity);
    float look = LookGet("look", 0.0f);
    m_device->SetLookParam("uni_Look", look, 7.0f, 1.0f, 1.0f);
    m_device->DrawPrimitive(PRIMITIVE_TRIANGLES, m_acStreaks.data(), static_cast<int>(m_acStreaks.size()));
    m_engine->AddStatisticTriangle(static_cast<int>(m_acStreaks.size()) / 3);
    m_device->SetLookParam("uni_Look", look, 4.0f, 0.0f, 0.0f);
    m_acStreaks.clear();
}

CObject* CParticle::SearchObjectGun(Math::Vector old, Math::Vector pos,
                                    ParticleType type, CObject *father)
{
    if (m_main->GetMovieLock()) return nullptr;  // current movie?

    float min = 5.0f;
    if (type == PARTIGUN1) min = 5.0f;  // Normal detection
    if (type == PARTIGUN2) min = 2.0f;  // shooting insect?
    if (type == PARTIGUN3) min = 3.0f;  // suiciding spider?

    Math::Vector box1 = old;
    Math::Vector box2 = pos;
    if (box1.x > box2.x)  Math::Swap(box1.x, box2.x);  // box1 < box2
    if (box1.y > box2.y)  Math::Swap(box1.y, box2.y);
    if (box1.z > box2.z)  Math::Swap(box1.z, box2.z);
    box1.x -= min;
    box1.y -= min;
    box1.z -= min;
    box2.x += min;
    box2.y += min;
    box2.z += min;

    CObject* best = nullptr;
    float best_dist = std::numeric_limits<float>::infinity();
    bool shield = false;
    for (CObject* obj : CObjectManager::GetInstancePointer()->GetAllObjects())
    {
        if (!obj->GetDetectable()) continue;  // inactive?
        if (obj == father) continue;
        // Autocolobot (2026-12-09): skip carried objects (a PowerCell in its bot, a load in a grabber's claw). Their
        // GetPosition() is the offset in the carrier's frame, i.e. near the world origin, so a shot passing near (0,0,0)
        // "hit" the carried PowerCells one per particle: Fragile -> DestroyObject -> DestroyObjectVar marked each cell's
        // CBOT object deleted (energyCell == null in every script from then on) while the cell kept powering its bot.
        // That was the code battle's false double KO. The carrier itself is still hit as usual.
        // Original: carried objects were tested like free ones.
        if (IsObjectBeingTransported(obj)) continue;

        ObjectType oType = obj->GetType();

        if (oType == OBJECT_TOTO)  continue;

        if (type == PARTIGUN1)  // fireball shooting?
        {
            // Queen immunity removed — all objects are valid targets.
        }
        else if (type == PARTIGUN2)  // shooting insect?
        {
            if (IsAlien(obj->GetType()))  continue;
        }
        else if (type == PARTIGUN3)  // suiciding spider?
        {
            if (IsAlien(obj->GetType()))  continue;
        }
        else if (type == PARTIGUN4)  // orgaball shooting?
        {
            if (oType == OBJECT_MOTHER)  continue;
        }
        else if (type == PARTITRACK11)  // phazer shooting?
        {
        }
        else
        {
            continue;
        }
        if (!obj->Implements(ObjectInterfaceType::Damageable) && !obj->IsBulletWall())  continue;

        Math::Vector oPos = obj->GetPosition();

        if (obj->GetType() == OBJECT_MOBILErs)
        {
            CShielder* shielder = dynamic_cast<CShielder*>(obj);
            if ( type == PARTIGUN2 ||  // shooting insect?
                 type == PARTIGUN3 )   // suiciding spider?
            {
                // Test if the ball is entered into the sphere of a shield.
                float shieldRadius = shielder->GetActiveShieldRadius();
                if (shieldRadius > 0.0f)
                {
                    float dist = Math::Distance(oPos, pos);
                    if (dist <= shieldRadius)
                    {
                        best = obj;
                        shield = true;
                    }
                }
            }
        }
        if (shield)  continue;

        // Test the center of the object, which is necessary for objects
        // that have no sphere in the center (station).
        float dist = Math::Distance(oPos, pos)-4.0f;
        float obj_dist = Math::Distance(old, oPos);
        if (oType == OBJECT_MOTHER && type == PARTIGUN1 && dist < 50.0f)
        {
            GetLogger()->Info("QUEEN HIT CHECK: dist=%.1f min=%.1f obj_dist=%.1f pos=(%.0f,%.0f,%.0f) queen=(%.0f,%.0f,%.0f)\n",
                dist, min, obj_dist, pos.x, pos.y, pos.z, oPos.x, oPos.y, oPos.z);
        }
        if (dist < min && obj_dist < best_dist)
        {
            best = obj;
            best_dist = obj_dist;
        }

        for (const auto& crashSphere : obj->GetAllCrashSpheres())
        {
            oPos = crashSphere.sphere.pos;
            float oRadius = crashSphere.sphere.radius;

            if ( oPos.x+oRadius < box1.x || oPos.x-oRadius > box2.x ||  // outside the box?
                 oPos.y+oRadius < box1.y || oPos.y-oRadius > box2.y ||
                 oPos.z+oRadius < box1.z || oPos.z-oRadius > box2.z )  continue;

            Math::Vector p = Math::Projection(old, pos, oPos);
            float ddist = Math::Distance(p, oPos)-oRadius;
            float obj_dist = Math::Distance(old, oPos);
            if (ddist < min && obj_dist < best_dist)
            {
                best = obj;
                best_dist = obj_dist;
            }
        }
    }

    return best;
}

CObject* CParticle::SearchObjectRay(Math::Vector pos, Math::Vector goal,
                                    ParticleType type, CObject *father)
{
    if (m_main->GetMovieLock()) return nullptr;  // current movie?

    float min = 10.0f;

    Math::Vector box1 = pos;
    Math::Vector box2 = goal;
    if (box1.x > box2.x)  Math::Swap(box1.x, box2.x);  // box1 < box2
    if (box1.y > box2.y)  Math::Swap(box1.y, box2.y);
    if (box1.z > box2.z)  Math::Swap(box1.z, box2.z);
    box1.x -= min;
    box1.y -= min;
    box1.z -= min;
    box2.x += min;
    box2.y += min;
    box2.z += min;

    for (CObject* obj : CObjectManager::GetInstancePointer()->GetAllObjects())
    {
        if (!obj->GetDetectable()) continue;  // inactive?
        if (obj == father) continue;

        ObjectType oType = obj->GetType();

        if (oType == OBJECT_TOTO)  continue;

        // (round 18, COLOBOT_RULES=towers) a tower's ray also hurts the robots of an enemy team
        bool towerRule = type == PARTIRAY1 && AcRule("towers") && father != nullptr && father->GetTeam() != 0 &&
                         obj->GetTeam() != 0 && obj->GetTeam() != father->GetTeam() &&
                         obj->Implements(ObjectInterfaceType::Movable) && obj->Implements(ObjectInterfaceType::Damageable);
        if (AcRule("towers") && type == PARTIRAY1 && father != nullptr && father->GetTeam() != 0 &&
            obj->GetTeam() == father->GetTeam()) continue;   // ... and never its own team's

        if ( type  == PARTIRAY1       &&
             !towerRule               &&
             oType != OBJECT_MOBILEtg &&
             oType != OBJECT_TEEN28   &&
             oType != OBJECT_TEEN31   &&
             oType != OBJECT_ANT      &&
             oType != OBJECT_SPIDER   &&
             oType != OBJECT_BEE      &&
             oType != OBJECT_WORM     &&
             oType != OBJECT_MOTHER   &&
             oType != OBJECT_NEST     )  continue;

        Math::Vector oPos = obj->GetPosition();

        if ( oPos.x < box1.x || oPos.x > box2.x ||  // outside the box?
             oPos.y < box1.y || oPos.y > box2.y ||
             oPos.z < box1.z || oPos.z > box2.z )  continue;

        Math::Vector p = Math::Projection(pos, goal, oPos);
        float dist = Math::Distance(p, oPos);
        if (dist < min)  return obj;
    }

    return nullptr;
}

void CParticle::Play(SoundType sound, Math::Vector pos, float amplitude)
{
    if (m_sound == nullptr)
        m_sound = CApplication::GetInstancePointer()->GetSound();

    m_sound->Play(sound, pos, amplitude);
}

Color CParticle::GetFogColor(Math::Vector pos)
{
    Color result;
    result.r = 0.0f;
    result.g = 0.0f;
    result.b = 0.0f;
    result.a = 0.0f;

    for (int fog = 0; fog < m_fogTotal; fog++)
    {
        int i = m_fog[fog];  // i = rank of the particle

        if (pos.y >= m_particle[i].pos.y+FOG_HSUP)  continue;
        if (pos.y <= m_particle[i].pos.y-FOG_HINF)  continue;

        float dist = Math::DistanceProjected(pos, m_particle[i].pos);
        if (dist >= m_particle[i].dim.x*1.5f)  continue;

        // Calculates the horizontal distance.
        float factor = 1.0f-powf(dist/(m_particle[i].dim.x*1.5f), 4.0f);

        // Calculates the vertical distance.
        if (pos.y > m_particle[i].pos.y)
            factor *= 1.0f-(pos.y-m_particle[i].pos.y)/FOG_HSUP;
        else
            factor *= 1.0f-(m_particle[i].pos.y-pos.y)/FOG_HINF;

        factor *= 0.3f;

        Color color;

        if ( m_particle[i].type == PARTIFOG0 ||
             m_particle[i].type == PARTIFOG1 )  // blue?
        {
            color.r = 0.0f;
            color.g = 0.5f;
            color.b = 1.0f;
        }
        else if ( m_particle[i].type == PARTIFOG2 ||
                  m_particle[i].type == PARTIFOG3 )  // red?
        {
            color.r = 2.0f;
            color.g = 1.0f;
            color.b = 0.0f;
        }
        else if ( m_particle[i].type == PARTIFOG4 ||
                  m_particle[i].type == PARTIFOG5 )  // white?
        {
            color.r = 1.0f;
            color.g = 1.0f;
            color.b = 1.0f;
        }
        else if ( m_particle[i].type == PARTIFOG6 ||
                  m_particle[i].type == PARTIFOG7 )  // yellow?
        {
            color.r = 0.8f;
            color.g = 1.0f;
            color.b = 0.4f;
        }
        else
        {
            color.r = 0.0f;
            color.g = 0.0f;
            color.b = 0.0f;
        }

        result.r += color.r*factor;
        result.g += color.g*factor;
        result.b += color.b*factor;
    }

    if (result.r > 0.6f)  result.r = 0.6f;
    if (result.g > 0.6f)  result.g = 0.6f;
    if (result.b > 0.6f)  result.b = 0.6f;

    return result;
}

unsigned long long CParticle::AcStateHash(int& count) const
{
    unsigned long long h = 1469598103934665603ULL;   // FNV-1a
    auto mix = [&h](const void* p, size_t n)
    {
        for (size_t i = 0; i < n; i++) { h ^= static_cast<const unsigned char*>(p)[i]; h *= 1099511628211ULL; }
    };
    count = 0;
    for (int i = 0; i < MAXPARTICULE*MAXPARTITYPE; i++)
    {
        if (!m_particle[i].used) continue;
        count++;
        int type = m_particle[i].type;
        mix(&i, sizeof(i)); mix(&type, sizeof(type)); mix(&m_particle[i].pos, sizeof(Math::Vector));
        mix(&m_particle[i].speed, sizeof(Math::Vector)); mix(&m_particle[i].time, sizeof(float));
    }
    return h;
}

int CParticle::AcLights(const Math::Vector& eye, float pos[][4], float col[][3], int max) const
{
    int n = 0;
    float score[16];
    if (max > 16) max = 16;
    for (int i = 0; i < MAXPARTICULE*MAXPARTITYPE; i++)
    {
        const Particle& p = m_particle[i];
        if (!p.used || p.sheet == SH_INTERFACE || p.duration <= 0.0f) continue;
        float k = 1.0f - Math::Min(p.time / p.duration, 1.0f);
        float radius, power;
        float r = 1.0f, g = 0.58f, b = 0.22f;
        switch (p.type)
        {
            case PARTIGUN1: radius = 30.0f; power = 0.9f; break;
            case PARTIEXPLOT:
            case PARTIEXPLOO: radius = 75.0f; power = 0.8f * k * k; break;
            case PARTISPHERE0: radius = 110.0f; power = 2.6f * k * k; g = 0.75f; b = 0.45f; break;
            case PARTIEXPLOG1: if (p.dim.x < 5.0f) continue; radius = 34.0f; power = 1.3f * k; break;
            default: continue;
        }
        if (power < 0.02f) continue;
        Math::Vector at = p.pos;
        if (p.objLink != nullptr) at += p.objLink->GetPosition();
        // lights of the same burst merge into one
        int slot = -1;
        for (int j = 0; j < n && slot < 0; j++)
        {
            float dx = pos[j][0] - at.x, dy = pos[j][1] - at.y, dz = pos[j][2] - at.z;
            if (dx*dx + dy*dy + dz*dz < 14.0f*14.0f) slot = j;
        }
        if (slot >= 0)
        {
            float room = Math::Max(0.0f, 3.2f - Math::Max(col[slot][0], Math::Max(col[slot][1], col[slot][2])));
            float add = Math::Min(power, room);
            col[slot][0] += r * add; col[slot][1] += g * add; col[slot][2] += b * add;
            if (radius > pos[slot][3]) pos[slot][3] = radius;
            continue;
        }
        float s = power * radius / (Math::Distance(at, eye) + 60.0f);
        if (n < max) slot = n++;
        else
        {
            int worst = 0;
            for (int j = 1; j < n; j++) if (score[j] < score[worst]) worst = j;
            if (score[worst] >= s) continue;
            slot = worst;
        }
        score[slot] = s;
        pos[slot][0] = at.x; pos[slot][1] = at.y + 1.0f; pos[slot][2] = at.z; pos[slot][3] = radius;
        col[slot][0] = r * power; col[slot][1] = g * power; col[slot][2] = b * power;
    }
    // a shot striking home lights what is around it for an instant
    float now = CRobotMain::GetInstancePointer()->GetGameTime();
    // ... and a fresh fireball, for a second, a wide warm light
    for (int j = 0; j < AC_BLASTS && n < max; j++)
    {
        float age = now - m_acBlasts[j].time;
        if (age < 0.0f || age >= 1.1f || m_acBlasts[j].wet || m_acBlasts[j].size <= 0.0f) continue;
        float power = (m_acBlasts[j].kind == 1 ? 2.8f : 1.8f) * (1.0f - age / 1.1f) * (1.0f - age / 1.1f);
        pos[n][0] = m_acBlasts[j].pos.x; pos[n][1] = m_acBlasts[j].pos.y + 6.0f; pos[n][2] = m_acBlasts[j].pos.z;
        pos[n][3] = Math::Min(150.0f, m_acBlasts[j].size * 3.2f);
        col[n][0] = power; col[n][1] = 0.62f * power; col[n][2] = 0.28f * power;
        n++;
    }
    for (int j = 0; j < 8 && n < max; j++)
    {
        float age = now - m_acHits[j].time;
        if (age < 0.0f || age >= 0.20f) continue;
        float power = 1.5f * (1.0f - age / 0.20f);
        pos[n][0] = m_acHits[j].pos.x; pos[n][1] = m_acHits[j].pos.y + 2.0f; pos[n][2] = m_acHits[j].pos.z; pos[n][3] = 36.0f;
        col[n][0] = power; col[n][1] = 0.72f * power; col[n][2] = 0.40f * power;
        n++;
    }
    return n;
}

namespace
{
// A team's colour as light: pure blue is dim on grass, so it leans to azure; red stays red.
Math::Vector AcTeamLight(int team)
{
    Color c = CRobotMain::GetInstancePointer()->AcTeamColor(team);
    Math::Vector v(c.r * 0.80f + 0.20f, c.g * 0.80f + 0.20f + 0.32f * c.b * (1.0f - c.r), c.b * 0.80f + 0.20f);
    return v;
}
}

// Light added to the scene. The engine's "black is transparent" blending is a screen (dst x (1 - src) + src): right
// for values up to white, but with HDR both sides go above 1 and the product turns negative (a fireball under a
// flash came out cyan). Under HDR these effects are added plainly.
void CParticle::AcAddBlend()
{
    if (m_engine->AcHdr()) m_device->SetBlendFunc(BLEND_ONE, BLEND_ONE);
}

void CParticle::AcDrawShotExtras(int i)
{
    const Particle& p = m_particle[i];
    float v = p.speed.Length();
    if (v < 1.0f || p.zoom == 0.0f) return;
    Math::Vector eye = m_engine->GetEyePt();
    Math::Vector dir = p.speed * (1.0f / v);
    Math::Matrix identity;
    identity.LoadIdentity();
    m_device->SetTransform(TRANSFORM_WORLD, identity);
    Math::Vector n(0.0f, 0.0f, -1.0f);
    Vertex vertex[4];
    float um = (p.texSup.x + p.texInf.x) * 0.5f;

    // the tracer: the shot's sprite stretched back along its path (half of it, so the head stays round)
    float len = Math::Min(v * 0.055f, v * p.time);
    Math::Vector side = CrossProduct(dir, eye - p.pos);
    // ... and under it a longer streak of light in the shooter's team colour, never thinner than ~2 pixels, so
    // from the free camera's 50-150 m one sees who shoots at whom (2026-12-21; fs_normal.glsl kind 7, z = 1)
    if (p.objFather != nullptr && p.objFather->GetTeam() != 0 && side.Length() > 0.001f && LookGet("marks", 1.0f) > 0.5f)
    {
        float dist = Math::Distance(eye, p.pos);
        float len2 = Math::Min(v * (0.10f + 0.06f * Math::Min(1.0f, dist / 400.0f)), v * p.time);
        if (len2 > 1.0f)
        {
            Math::Vector w = Normalize(side) * Math::Max(p.dim.x * p.zoom * 0.9f, dist * 0.0030f);
            Math::Vector col = AcTeamLight(p.objFather->GetTeam());
            Math::Vector head = p.pos + dir * (w.Length() * 0.6f), tail = p.pos - dir * len2;
            // (held back and drawn together after the particles, AcDrawStreaks: a uniform set around each one
            // would cut the device's batch of quads twice per shot; they are added light, so the order is free)
            const Vertex q[4] = { Vertex(head + w, col, Math::Point(0.0f, 0.0f)), Vertex(head - w, col, Math::Point(0.0f, 1.0f)),
                                  Vertex(tail + w, col, Math::Point(1.0f, 0.0f)), Vertex(tail - w, col, Math::Point(1.0f, 1.0f)) };
            static const int ORDER[6] = { 0, 1, 2, 2, 1, 3 };
            for (int k : ORDER) m_acStreaks.push_back(q[k]);
        }
    }
    if (len > 0.5f && side.Length() > 0.001f)
    {
        side = Normalize(side) * (p.dim.x * p.zoom * 0.55f);
        Math::Vector tail = p.pos - dir * len;
        vertex[0] = Vertex(p.pos + side, n, Math::Point(um, p.texSup.y));
        vertex[1] = Vertex(p.pos - side, n, Math::Point(um, p.texInf.y));
        vertex[2] = Vertex(tail + side * 0.4f, n, Math::Point(p.texSup.x, p.texSup.y));
        vertex[3] = Vertex(tail - side * 0.4f, n, Math::Point(p.texSup.x, p.texInf.y));
        m_device->DrawPrimitive(PRIMITIVE_TRIANGLE_STRIP, vertex, 4, p.color);
        m_engine->AddStatisticTriangle(2);
    }

    // the muzzle flash: for the shot's first instants, a burst where it left the barrel
    const float FLASH = 0.06f;
    if (p.time < FLASH)
    {
        Math::Vector at = p.pos - p.speed * p.time + dir * 1.5f;
        Math::Vector fwd = Normalize(at - eye);
        Math::Vector right = CrossProduct(Math::Vector(0.0f, 1.0f, 0.0f), fwd);
        if (right.Length() < 0.001f) return;
        right = Normalize(right);
        Math::Vector up = CrossProduct(fwd, right);
        float size = 3.4f * (1.0f - 0.6f * p.time / FLASH);
        float a = static_cast<float>(i) * 2.4f;       // a different turn per shot (no random stream used)
        Math::Vector ax = (right * cosf(a) + up * sinf(a)) * size, ay = (up * cosf(a) - right * sinf(a)) * size;
        for (int k = 0; k < 2; k++)
        {
            // a round burst, then a long thin spike across it
            Math::Vector x = k == 0 ? ax : ax * 2.2f, y = k == 0 ? ay : ay * 0.28f;
            vertex[0] = Vertex(at - x + y, n, Math::Point(p.texSup.x, p.texSup.y));
            vertex[1] = Vertex(at + x + y, n, Math::Point(p.texInf.x, p.texSup.y));
            vertex[2] = Vertex(at - x - y, n, Math::Point(p.texSup.x, p.texInf.y));
            vertex[3] = Vertex(at + x - y, n, Math::Point(p.texInf.x, p.texInf.y));
            m_device->DrawPrimitive(PRIMITIVE_TRIANGLE_STRIP, vertex, 4, p.color);
            m_engine->AddStatisticTriangle(2);
        }
    }
}

void CParticle::AcDrawMarks()
{
    const int MAXMARK = 72;
    const bool rings = LookGet("marks", 1.0f) > 0.5f;
    const float contact = LookGet("contact", 1.0f);
    static VertexTex2 vertex[MAXMARK * 36];
    // a box as 12 triangles (corner bits: 1 = +x, 2 = +y, 4 = +z)
    // (look 6: wound to face inwards, so with the usual culling only the far faces are drawn: one shading per pixel
    // instead of two, and the same from inside the box. On the Moto the contact boxes drawn twice cost 4 fps of 43)
    static const unsigned char BOX[36] = { 0,3,1, 0,2,3,  4,7,6, 4,5,7,  0,5,4, 0,1,5,  2,7,3, 2,6,7,  0,6,2, 0,4,6,  1,7,5, 1,3,7 };
    Math::Vector eye = m_engine->GetEyePt();
    int count = 0;
    for (CObject* obj : CObjectManager::GetInstancePointer()->GetAllObjects())
    {
        if (count >= MAXMARK || !rings) break;
        if (obj == nullptr || obj->GetTeam() == 0 || !obj->Implements(ObjectInterfaceType::Movable) || !obj->GetDetectable()) continue;
        Math::Vector pos = obj->GetPosition();
        float dist = Math::Distance(eye, pos);
        // nothing within 25 m of the camera, full from 70 m; a little larger when seen from far above
        float k = Math::Min(1.0f, Math::Max(0.0f, (dist - 100.0f) / 180.0f));
        if (k < 0.02f) continue;
        float gy = m_terrain != nullptr ? m_terrain->GetFloorLevel(pos, true) : pos.y;
        if (m_water != nullptr && m_water->GetLevel() > gy && pos.y > m_water->GetLevel() - 2.0f) gy = m_water->GetLevel();   // (under water: on the bed)
        float radius = 13.0f * (1.0f + 0.5f * Math::Min(1.0f, Math::Max(0.0f, (dist - 320.0f) / 900.0f)));
        float h = radius * 0.9f, r = radius * 1.05f;
        Math::Vector col = AcTeamLight(obj->GetTeam());
        // what the shader needs rides on the vertex: the centre and radius in the texture coordinates (the strength
        // packed into the radius: 64 x its 1/255 steps), the colour as the normal's direction
        Math::Point t1(pos.x, pos.z), t2(gy, radius + 64.0f * floorf(k * 255.0f));
        for (int j = 0; j < 36; j++)
        {
            int b = BOX[j];
            Math::Vector p(pos.x + ((b & 1) ? r : -r), gy + ((b & 2) ? h : -h), pos.z + ((b & 4) ? r : -r));
            vertex[count * 36 + j] = VertexTex2(p, col, t1, t2);
        }
        count++;
    }
    // Look 6 (2026-12-21; knob contact, 0 = off): the ground darkens under every unit and building, so they stand on
    // it (the sun's shadow alone is pale and falls to one side; at phone size a unit seemed to float). In the
    // same draw call as the rings: a box round each of the engine's shadow spots (the stock blob shadows' places
    // and sizes, not drawn with shadow mapping), marked by 32768 in the packed radius; the ground's normal rides in
    // the colour's place, so only what lies in the ground's plane darkens, not the unit's own body.
    if (contact > 0.01f)
    {
        const float waterLevel = m_water != nullptr ? m_water->GetLevel() : -1000.0f;
        for (const EngineShadow& spot : m_engine->AcShadowSpots())
        {
            if (count >= MAXMARK) break;
            // (a spot wider than 16 m is a large building's: its box would fill a phone's screen, to darken ground
            // that is mostly under the building. On the Moto such boxes cost 4 fps of 43)
            if (!spot.used || spot.hide || spot.radius < 0.5f || spot.radius > 16.0f) continue;
            if (spot.pos.y < waterLevel - 0.3f) continue;
            float dist = Math::Distance(eye, spot.pos);
            float k = contact * 0.62f * Math::Min(1.0f, Math::Max(0.0f, (260.0f - dist) / 80.0f)) * Math::Max(0.0f, 1.0f - spot.height / 10.0f);
            if (k < 0.02f) continue;
            float radius = Math::Min(spot.radius * 2.0f, 14.0f);
            float r = radius * 1.05f, h = radius * 0.3f + 0.8f;
            Math::Vector n = spot.normal;
            if (n.y < 0.3f) n = Math::Vector(0.0f, 1.0f, 0.0f);
            Math::Point t1(spot.pos.x, spot.pos.z), t2(spot.pos.y, 32768.0f + radius + 64.0f * floorf(Math::Min(k, 1.0f) * 255.0f));
            for (int j = 0; j < 36; j++)
            {
                int b = BOX[j];
                Math::Vector p(spot.pos.x + ((b & 1) ? r : -r), spot.pos.y + ((b & 2) ? h : -h), spot.pos.z + ((b & 4) ? r : -r));
                vertex[count * 36 + j] = VertexTex2(p, n, t1, t2);
            }
            count++;
        }
    }
    if (count == 0) return;

    m_engine->SetState(ENG_RSTATE_TTEXTURE_BLACK, Color(1.0f, 1.0f, 1.0f, 1.0f));
    AcAddBlend();
    m_device->SetBlendFunc(BLEND_SRC_ALPHA, BLEND_INV_SRC_ALPHA);
    m_device->SetRenderState(RENDER_STATE_DEPTH_TEST, false);     // the box's far faces: the shader places the ring
    Math::Matrix identity;
    identity.LoadIdentity();
    m_device->SetTransform(TRANSFORM_WORLD, identity);
    float look = LookGet("look", 0.0f);
    m_device->SetLookParam("uni_Look", look, 7.0f, 0.0f, LookGet("marks", 1.0f));
    m_device->DrawPrimitive(PRIMITIVE_TRIANGLES, vertex, count * 36);
    m_engine->AddStatisticTriangle(count * 12);
    m_device->SetRenderState(RENDER_STATE_DEPTH_TEST, true);
    m_device->SetLookParam("uni_Look", look, 4.0f, 0.0f, 0.0f);
    // the next effect sets its own blending again. (2026-12-22: through another state, or the engine's state cache
    // makes this a no-op and the next sprite drawn in this state and colour keeps the rings' alpha blending: in the
    // game a vehicle's position lamps were black squares)
    m_engine->SetState(ENG_RSTATE_NORMAL);
    m_engine->SetState(ENG_RSTATE_TTEXTURE_BLACK);
}

void CParticle::AcNoteHit(const Math::Vector& pos)
{
    float now = CRobotMain::GetInstancePointer()->GetGameTime();
    int slot = 0;
    for (int j = 0; j < 8; j++)
    {
        // a target under steady fire flickers ~8 times a second instead of holding one flash
        if (now - m_acHits[j].time < 0.12f && now >= m_acHits[j].time && Math::Distance(m_acHits[j].pos, pos) < 6.0f) return;
        if (m_acHits[j].time < m_acHits[slot].time || m_acHits[j].time > now) slot = j;
    }
    m_acHits[slot].pos = pos;
    m_acHits[slot].size = 1.0f + 0.35f * sinf(now * 91.0f + pos.x);     // each a little different (no random stream)
    m_acHits[slot].time = now;
}

void CParticle::AcDrawHits()
{
    const float LIFE = 0.20f;
    float now = CRobotMain::GetInstancePointer()->GetGameTime();
    float look = LookGet("look", 0.0f);
    Math::Vector eye = m_engine->GetEyePt();
    bool drawn = false;
    for (int j = 0; j < 8; j++)
    {
        float age = now - m_acHits[j].time;
        if (age < 0.0f || age >= LIFE) continue;
        Math::Vector at = m_acHits[j].pos;
        Math::Vector fwd = at - eye;
        float dist = fwd.Length();
        if (dist < 1.0f) continue;
        fwd = fwd * (1.0f / dist);
        Math::Vector right = CrossProduct(Math::Vector(0.0f, 1.0f, 0.0f), fwd);
        if (right.Length() < 0.001f) continue;
        right = Normalize(right);
        Math::Vector up = CrossProduct(fwd, right);
        // never smaller than ~10 pixels, so it shows from the free camera's distances
        float size = Math::Max(6.5f * m_acHits[j].size, dist * 0.014f) * (1.0f + 1.5f * age / LIFE);
        float turn = 7.3f * j + m_acHits[j].time * 13.0f;
        Math::Vector x = (right * cosf(turn) + up * sinf(turn)) * size, y = (up * cosf(turn) - right * sinf(turn)) * size;
        at -= fwd * Math::Min(7.0f, dist * 0.5f);      // in front of the unit it struck
        if (!drawn)
        {
            m_engine->SetState(ENG_RSTATE_TTEXTURE_BLACK | ENG_RSTATE_2FACE, Color(1.0f, 1.0f, 1.0f, 1.0f));
        AcAddBlend();
            Math::Matrix identity;
            identity.LoadIdentity();
            m_device->SetTransform(TRANSFORM_WORLD, identity);
            drawn = true;
        }
        // (kind 5 with z = 2: the flash alone, no shock ring; w = progress on the blast's clock, flash over at 1/6)
        m_device->SetLookParam("uni_Look", look, 5.0f, 2.0f, age / LIFE / 6.0f);
        Math::Vector n(0.0f, 0.0f, -1.0f);
        Vertex vertex[4];
        vertex[0] = Vertex(at - x + y, n, Math::Point(0.0f, 0.0f));
        vertex[1] = Vertex(at + x + y, n, Math::Point(1.0f, 0.0f));
        vertex[2] = Vertex(at - x - y, n, Math::Point(0.0f, 1.0f));
        vertex[3] = Vertex(at + x - y, n, Math::Point(1.0f, 1.0f));
        m_device->DrawPrimitive(PRIMITIVE_TRIANGLE_STRIP, vertex, 4, Color(1.0f, 1.0f, 1.0f, 1.0f));
        m_engine->AddStatisticTriangle(2);
    }
    if (drawn) m_device->SetLookParam("uni_Look", look, 4.0f, 0.0f, 0.0f);
}

void CParticle::AcDrawSparks()
{
    const float LIFE = 1.3f, G = 48.0f;
    const int PER = 28;
    static VertexTex2 vertex[6 * PER * 6];
    float now = CRobotMain::GetInstancePointer()->GetGameTime();
    Math::Vector eye = m_engine->GetEyePt();
    Math::Vector col = Normalize(Math::Vector(1.0f, 0.50f, 0.14f));
    int count = 0;
    for (int j = 0; j < AC_BLASTS; j++)
    {
        float age = now - m_acBlasts[j].time;
        if (age < 0.02f || age >= LIFE || m_acBlasts[j].wet) continue;
        Math::Vector base = m_acBlasts[j].pos + Math::Vector(0.0f, 2.0f, 0.0f);
        if (m_water != nullptr && base.y < m_water->GetLevel()) continue;       // (no sparks out of the lake)
        float scale = Math::Min(1.6f, Math::Max(0.7f, m_acBlasts[j].size / 22.0f));
        for (int k = 0; k < PER; k++)
        {
            // a fixed fan per blast: directions and speeds from the slot and the spark's number
            float h1 = fmodf(fabsf(sinf(k * 12.9898f + j * 78.233f + m_acBlasts[j].time * 3.7f)) * 43758.5453f, 1.0f);
            float h2 = fmodf(fabsf(sinf(k * 39.3468f + j * 11.135f + m_acBlasts[j].time * 1.3f)) * 24634.6345f, 1.0f);
            float az = (k + h1) * (2.0f * Math::PI / PER), el = 0.45f + 1.0f * h2;
            float v = (15.0f + 30.0f * h1 * h1) * scale;
            float life = LIFE * (0.55f + 0.45f * h2);
            if (age >= life) continue;
            Math::Vector vel(cosf(az) * cosf(el) * v, sinf(el) * v, sinf(az) * cosf(el) * v);
            float t0 = Math::Max(0.0f, age - 0.10f);
            Math::Vector head = base + vel * age + Math::Vector(0.0f, -0.5f * G * age * age, 0.0f);
            Math::Vector tail = base + vel * t0 + Math::Vector(0.0f, -0.5f * G * t0 * t0, 0.0f);
            Math::Vector side = CrossProduct(head - tail, eye - head);
            if (side.Length() < 0.0001f) continue;
            float dist = Math::Distance(eye, head);
            side = Normalize(side) * Math::Max(0.85f, dist * 0.0036f);
            float f = 1.0f - age / life;
            Math::Point bright(3.2f * f * f + 0.3f, 0.0f);
            VertexTex2* q = vertex + count * 6;
            q[0] = VertexTex2(head + side, col, Math::Point(0.0f, 0.0f), bright);
            q[1] = VertexTex2(head - side, col, Math::Point(0.0f, 1.0f), bright);
            q[2] = VertexTex2(tail + side, col, Math::Point(1.0f, 0.0f), bright);
            q[3] = q[2];
            q[4] = q[1];
            q[5] = VertexTex2(tail - side, col, Math::Point(1.0f, 1.0f), bright);
            count++;
        }
    }
    if (count == 0) return;
    m_engine->SetState(ENG_RSTATE_TTEXTURE_BLACK | ENG_RSTATE_2FACE, Color(1.0f, 1.0f, 1.0f, 1.0f));
    AcAddBlend();
    Math::Matrix identity;
    identity.LoadIdentity();
    m_device->SetTransform(TRANSFORM_WORLD, identity);
    float look = LookGet("look", 0.0f);
    m_device->SetLookParam("uni_Look", look, 7.0f, 2.0f, 1.0f);      // kind 7, z = 2: streaks whose brightness rides on the vertex
    m_device->DrawPrimitive(PRIMITIVE_TRIANGLES, vertex, count * 6);
    m_engine->AddStatisticTriangle(count * 2);
    m_device->SetLookParam("uni_Look", look, 4.0f, 0.0f, 0.0f);
}

namespace
{
// a fixed number in 0..1 from three others (the effects' variety: no random stream is read)
float AcHash(float a, float b, float c)
{
    float v = sinf(a * 12.9898f + b * 78.233f + c * 37.719f) * 43758.5453f;
    return v - floorf(v);
}
// the breeze the smoke leans with: the level's wind when it has one, else a light one from the south-west
Math::Vector AcBreeze(CTerrain* terrain)
{
    Math::Vector w = terrain != nullptr ? terrain->GetWind() : Math::Vector();
    w.y = 0.0f;
    if (w.Length() < 0.5f) return Math::Vector(2.3f, 0.0f, 1.1f);
    return w * (Math::Min(w.Length(), 4.0f) / w.Length());
}
}

void CParticle::AcNoteBlast(const Math::Vector& pos, float size, int kind)
{
    float now = CRobotMain::GetInstancePointer()->GetGameTime();
    int slot = 0;
    for (int j = 0; j < AC_BLASTS; j++)
    {
        if (now - m_acBlasts[j].time < 3.0f && now >= m_acBlasts[j].time && Math::Distance(m_acBlasts[j].pos, pos) < 3.0f) return;   // the same wreck
        if (m_acBlasts[j].time < m_acBlasts[slot].time || m_acBlasts[j].time > now) slot = j;
    }
    AcBlastMark& b = m_acBlasts[slot];
    b.pos = pos;
    b.size = size;
    b.time = now;
    b.kind = kind;
    b.wet = m_water != nullptr && m_water->GetLevel() > 0.01f && pos.y < m_water->GetLevel() - 1.0f;

    // the pieces it throws: each one's arc is followed here, once, to where it meets the ground (heights are read,
    // nothing is created). A wreck that burns throws a few small ones; one that blows apart, many.
    const float G = 48.0f;
    float scale = Math::Min(2.2f, Math::Max(0.8f, size / 27.0f));
    int count = b.wet ? 0 : (kind == 1 ? AC_DEBRIS : (size > 50.0f ? 9 : 6));
    for (int k = 0; k < AC_DEBRIS; k++)
    {
        AcDebris& d = m_acDebris[slot][k];
        d.dim = 0.0f;
        if (k >= count) continue;
        float h1 = AcHash(k, slot, now), h2 = AcHash(k + 31.0f, now, slot), h3 = AcHash(now, k + 57.0f, slot);
        float az = (k + h1) * (2.0f * Math::PI / count), el = 0.55f + 0.75f * h2;
        float v = (13.0f + 22.0f * h3) * (kind == 1 ? 1.15f : 0.8f) * sqrtf(scale);
        d.vel = Math::Vector(cosf(az) * cosf(el) * v, sinf(el) * v, sinf(az) * cosf(el) * v);
        d.dim = (0.55f + 0.75f * h1 * h1) * scale * (kind == 1 ? 1.25f : 1.0f);
        Math::Vector base = pos + Math::Vector(0.0f, 2.0f, 0.0f), at = base;
        d.landT = 0.0f;
        for (float t = 0.05f; t < 6.0f; t += 0.05f)
        {
            at = base + d.vel * t + Math::Vector(0.0f, -0.5f * G * t * t, 0.0f);
            float gy = m_terrain != nullptr ? m_terrain->GetFloorLevel(at, true) : pos.y;
            if (at.y <= gy + d.dim * 0.3f) { at.y = gy + d.dim * 0.3f; d.landT = t; break; }
        }
        d.land = at;
        if (d.landT == 0.0f || (m_water != nullptr && m_water->GetLevel() > 0.01f && at.y < m_water->GetLevel())) d.landT = -1.0f;
    }
}

void CParticle::AcDrawBlast(const Math::Vector& pos, float blastSize, float progress)
{
    if (progress > 0.7f) return;
    // (under the water's surface: no flash, only the ring on the water over it)
    bool wet = m_water != nullptr && m_water->GetLevel() > 0.01f && pos.y < m_water->GetLevel() - 1.0f;
    Math::Vector eye = m_engine->GetEyePt();
    Math::Vector at = pos + Math::Vector(0.0f, 1.0f, 0.0f);
    Math::Vector fwd = at - eye;
    if (fwd.Length() < 1.0f) return;
    fwd = Normalize(fwd);
    Math::Vector right = CrossProduct(Math::Vector(0.0f, 1.0f, 0.0f), fwd);
    if (right.Length() < 0.001f) return;
    right = Normalize(right);
    Math::Vector up = CrossProduct(fwd, right);
    float size = blastSize * 0.62f;
    Math::Vector x = right * size, y = up * size;
    at -= fwd * 2.0f;      // a little towards the eye, in front of the wreck

    m_engine->SetState(ENG_RSTATE_TTEXTURE_BLACK | ENG_RSTATE_2FACE, Color(1.0f, 1.0f, 1.0f, 1.0f));
    AcAddBlend();
    Math::Matrix identity;
    identity.LoadIdentity();
    m_device->SetTransform(TRANSFORM_WORLD, identity);
    float look = LookGet("look", 0.0f);
    m_device->SetLookParam("uni_Look", look, 5.0f, 0.0f, progress);
    Math::Vector n(0.0f, 0.0f, -1.0f);
    Vertex vertex[4];
    if (!wet)
    {
        vertex[0] = Vertex(at - x + y, n, Math::Point(0.0f, 0.0f));
        vertex[1] = Vertex(at + x + y, n, Math::Point(1.0f, 0.0f));
        vertex[2] = Vertex(at - x - y, n, Math::Point(0.0f, 1.0f));
        vertex[3] = Vertex(at + x - y, n, Math::Point(1.0f, 1.0f));
        m_device->DrawPrimitive(PRIMITIVE_TRIANGLE_STRIP, vertex, 4, Color(1.0f, 1.0f, 1.0f, 1.0f));
        m_engine->AddStatisticTriangle(2);
    }

    // the shock ring again, lying on the ground (or on the water over it): it races outwards over the terrain
    // instead of being cut where the camera-facing disc meets it (uni_Look.z = 1: the ring alone)
    if (m_terrain != nullptr)
    {
        float gy = m_terrain->GetFloorLevel(pos, true);
        if (m_water != nullptr && m_water->GetLevel() > gy) gy = m_water->GetLevel();
        if (pos.y - gy < 12.0f)
        {
            Math::Vector c(pos.x, gy + 0.7f, pos.z);
            float r = blastSize * 1.05f;
            m_device->SetLookParam("uni_Look", look, 5.0f, 1.0f, progress);
            Math::Vector up2(0.0f, 1.0f, 0.0f);
            vertex[0] = Vertex(c + Math::Vector(-r, 0.0f,  r), up2, Math::Point(0.0f, 0.0f));
            vertex[1] = Vertex(c + Math::Vector( r, 0.0f,  r), up2, Math::Point(1.0f, 0.0f));
            vertex[2] = Vertex(c + Math::Vector(-r, 0.0f, -r), up2, Math::Point(0.0f, 1.0f));
            vertex[3] = Vertex(c + Math::Vector( r, 0.0f, -r), up2, Math::Point(1.0f, 1.0f));
            m_device->DrawPrimitive(PRIMITIVE_TRIANGLE_STRIP, vertex, 4, Color(1.0f, 1.0f, 1.0f, 1.0f));
            m_engine->AddStatisticTriangle(2);
        }
    }
    m_device->SetLookParam("uni_Look", look, 4.0f, 0.0f, 0.0f);
}

int CParticle::AcScorches(float out[][4], int max) const
{
    // the newest marks on dry ground; they stay (a mark goes when its slot is used again). w = its radius, whole
    // units, + its strength (under 1)
    float now = CRobotMain::GetInstancePointer()->GetGameTime();
    int n = 0;
    bool used[AC_BLASTS] = { false };
    while (n < max)
    {
        int best = -1;
        for (int j = 0; j < AC_BLASTS; j++)
        {
            float age = now - m_acBlasts[j].time;
            if (used[j] || age < 0.0f || m_acBlasts[j].wet || m_acBlasts[j].size <= 0.0f) continue;
            // (one mark per place: a wreck that burnt and then went up left two notes)
            bool same = false;
            for (int i = 0; i < AC_BLASTS; i++) if (used[i] && Math::Distance(m_acBlasts[i].pos, m_acBlasts[j].pos) < 5.0f) same = true;
            if (same) { used[j] = true; continue; }
            if (best < 0 || m_acBlasts[j].time > m_acBlasts[best].time) best = j;
        }
        if (best < 0) break;
        used[best] = true;
        const AcBlastMark& b = m_acBlasts[best];
        float age = now - b.time;
        out[n][0] = b.pos.x;
        out[n][1] = m_terrain != nullptr ? m_terrain->GetFloorLevel(b.pos, true) : b.pos.y;     // (a building's middle is well above its ground)
        out[n][2] = b.pos.z;
        float radius = floorf(Math::Min(30.0f, Math::Max(15.0f, b.size * 0.55f)));
        // (a burning wreck chars the ground as it burns; a blast at once)
        out[n][3] = radius + 0.98f * Math::Min(1.0f, b.kind == 1 ? age / 0.3f : 0.35f + age / 9.0f);
        n++;
    }
    return n;
}

void CParticle::AcDrawDebris()
{
    const float G = 48.0f;
    static VertexTex2 vertex[AC_BLASTS * AC_DEBRIS * 12];
    // a shard: four corners, four faces
    static const float CORNER[4][3] = { { -1.0f, -0.35f, -0.7f }, { 1.1f, -0.35f, -0.5f }, { 0.0f, -0.35f, 1.0f }, { 0.1f, 0.75f, 0.0f } };
    static const int FACE[4][3] = { { 0, 2, 1 }, { 0, 1, 3 }, { 1, 2, 3 }, { 2, 0, 3 } };
    float now = CRobotMain::GetInstancePointer()->GetGameTime();
    int count = 0;
    for (int j = 0; j < AC_BLASTS; j++)
    {
        float age = now - m_acBlasts[j].time;
        if (age < 0.03f || m_acBlasts[j].size <= 0.0f) continue;
        Math::Vector base = m_acBlasts[j].pos + Math::Vector(0.0f, 2.0f, 0.0f);
        for (int k = 0; k < AC_DEBRIS; k++)
        {
            const AcDebris& d = m_acDebris[j][k];
            if (d.dim <= 0.0f) continue;
            if (d.landT < 0.0f && age > 6.0f) continue;
            float t = d.landT > 0.0f ? Math::Min(age, d.landT) : age;
            Math::Vector at = (d.landT > 0.0f && age >= d.landT) ? d.land : base + d.vel * t + Math::Vector(0.0f, -0.5f * G * t * t, 0.0f);
            if (d.landT < 0.0f && m_water != nullptr && at.y < m_water->GetLevel()) continue;
            // it tumbles while it flies and lies as it lands
            float h = AcHash(k + 3.0f, j, m_acBlasts[j].time);
            float a1 = h * 6.28f + (3.0f + 9.0f * h) * t, a2 = h * 17.0f + (2.0f + 5.0f * (1.0f - h)) * t;
            float c1 = cosf(a1), s1 = sinf(a1), c2 = cosf(a2), s2 = sinf(a2);
            Math::Vector p[4];
            for (int c = 0; c < 4; c++)
            {
                float x = CORNER[c][0] * (0.7f + 0.6f * h), y = CORNER[c][1], z = CORNER[c][2] * (1.3f - 0.6f * h);
                float x1 = x * c1 - z * s1, z1 = x * s1 + z * c1;             // about the vertical
                float y2 = y * c2 - z1 * s2, z2 = y * s2 + z1 * c2;           // about a level axis
                p[c] = at + Math::Vector(x1, y2, z2) * d.dim;
            }
            // hot out of the blast, dark within a few seconds (x = glow, y = its shade of charred metal)
            Math::Point heat(Math::Max(0.0f, 1.0f - age / (m_acBlasts[j].kind == 1 ? 3.5f : 2.2f)), 0.6f + 0.8f * h);
            VertexTex2* q = vertex + count * 12;
            for (int f = 0; f < 4; f++)
            {
                Math::Vector n = CrossProduct(p[FACE[f][1]] - p[FACE[f][0]], p[FACE[f][2]] - p[FACE[f][0]]);
                if (n.Length() > 0.00001f) n = Normalize(n);
                for (int c = 0; c < 3; c++) q[f * 3 + c] = VertexTex2(p[FACE[f][c]], n, Math::Point(0.0f, 0.0f), heat);
            }
            count++;
        }
    }
    if (count == 0) return;
    m_engine->SetState(ENG_RSTATE_TTEXTURE_ALPHA | ENG_RSTATE_2FACE, Color(1.0f, 1.0f, 1.0f, 1.0f));
    m_device->SetBlendFunc(BLEND_SRC_ALPHA, BLEND_INV_SRC_ALPHA);
    Math::Matrix identity;
    identity.LoadIdentity();
    m_device->SetTransform(TRANSFORM_WORLD, identity);
    float look = LookGet("look", 0.0f);
    m_device->SetLookParam("uni_Look", look, 8.0f, 0.0f, 0.0f);
    m_device->DrawPrimitive(PRIMITIVE_TRIANGLES, vertex, count * 12);
    m_engine->AddStatisticTriangle(count * 4);
    m_device->SetLookParam("uni_Look", look, 4.0f, 0.0f, 0.0f);
    m_engine->SetState(ENG_RSTATE_TTEXTURE_BLACK);
}

void CParticle::AcDrawEmbers()
{
    const int N = 40;
    static VertexTex2 vertex[N * 6];
    const Math::Vector v = m_terrain->AcArenaVent();
    const Math::Vector eye = m_engine->GetEyePt();
    if (Math::Distance(eye, v) > 3200.0f) return;       // (a pixel wide from further: not drawn)
    const float now = CRobotMain::GetInstancePointer()->GetGameTime();
    const Math::Vector breeze = AcBreeze(m_terrain);
    const Math::Vector col = Normalize(Math::Vector(1.0f, 0.46f, 0.12f));
    int count = 0;
    for (int k = 0; k < N; k++)
    {
        // each ember rises for a few seconds, then another leaves the vent in its place
        const float per = 9.0f + 9.0f * AcHash(k, 1.0f, 2.0f);
        const float ph = now / per + AcHash(k, 3.0f, 4.0f);
        const float cyc = floorf(ph), a = (ph - cyc) * per;
        const float h1 = AcHash(k, cyc, 5.0f), h2 = AcHash(cyc, k + 2.0f, 6.0f), h3 = AcHash(k + 7.0f, cyc, 8.0f);
        const float az = h1 * 2.0f * Math::PI, out = 3.0f + 7.0f * h3, up = 9.0f + 15.0f * h2;
        auto at = [&](float t)
        {
            return v + Math::Vector(cosf(az) * (38.0f * h2 + out * t) + sinf(t * 0.9f + h1 * 6.0f) * 3.0f,
                                    3.0f + up * t - 0.25f * t * t,
                                    sinf(az) * (38.0f * h3 + out * t) + cosf(t * 0.7f + h2 * 6.0f) * 3.0f) + breeze * (t * 0.8f);
        };
        const Math::Vector head = at(a), tail = at(Math::Max(0.0f, a - 0.45f));
        Math::Vector side = CrossProduct(head - tail, eye - head);
        if (side.Length() < 0.0001f) continue;
        const float dist = Math::Distance(eye, head);
        side = Normalize(side) * Math::Max(0.55f, dist * 0.0030f);
        const float f = 1.0f - a / per;
        const Math::Point bright((2.6f * f * f + 0.15f) * Math::Min(a / 0.6f, 1.0f) * (0.75f + 0.25f * sinf(now * 5.0f + k)), 0.0f);
        VertexTex2* q = vertex + count * 6;
        q[0] = VertexTex2(head + side, col, Math::Point(0.0f, 0.0f), bright);
        q[1] = VertexTex2(head - side, col, Math::Point(0.0f, 1.0f), bright);
        q[2] = VertexTex2(tail + side, col, Math::Point(1.0f, 0.0f), bright);
        q[3] = q[2];
        q[4] = q[1];
        q[5] = VertexTex2(tail - side, col, Math::Point(1.0f, 1.0f), bright);
        count++;
    }
    if (count == 0) return;
    m_engine->SetState(ENG_RSTATE_TTEXTURE_BLACK | ENG_RSTATE_2FACE, Color(1.0f, 1.0f, 1.0f, 1.0f));
    AcAddBlend();
    Math::Matrix identity;
    identity.LoadIdentity();
    m_device->SetTransform(TRANSFORM_WORLD, identity);
    float look = LookGet("look", 0.0f);
    m_device->SetLookParam("uni_Look", look, 7.0f, 2.0f, 1.0f);
    m_device->DrawPrimitive(PRIMITIVE_TRIANGLES, vertex, count * 6);
    m_engine->AddStatisticTriangle(count * 2);
    m_device->SetLookParam("uni_Look", look, 4.0f, 0.0f, 0.0f);
}

void CParticle::AcDrawSmoke()
{
    // Look 3: every blast's fireball and its column of smoke, as camera-facing sprites in ONE draw call (kind 6;
    // what each sprite is rides on its vertices: texCoord2 = its life 0..1, a seed + 64 x its sort: 0 smoke,
    // 1 steam, 2 fireball). Far ones first; colour times alpha is worked out in the shader, so fire (added) and
    // smoke (covering) share the blending.
    const int PUFFS = 12, VENT_PUFFS = 40, MAXQ = AC_BLASTS * (PUFFS + 2) + VENT_PUFFS;
    const float PUFF_LIFE = 13.0f;
    struct Sprite { Math::Vector at; float size, life, code, dist; };
    static Sprite sprite[MAXQ];
    static VertexTex2 vertex[MAXQ * 6];
    float now = CRobotMain::GetInstancePointer()->GetGameTime();
    float look = LookGet("look", 0.0f);
    float debrisOn = LookGet("fxdebris", 1.0f);
    Math::Vector eye = m_engine->GetEyePt();
    Math::Vector breeze = AcBreeze(m_terrain);
    int count = 0;
    for (int j = 0; j < AC_BLASTS; j++)
    {
        const AcBlastMark& b = m_acBlasts[j];
        float age = now - b.time;
        if (age < 0.0f || b.size <= 0.0f) continue;
        float scale = Math::Min(2.2f, Math::Max(0.8f, b.size / 27.0f));
        // a wreck that burns smokes for as long as it burns (~14 s), one blown apart for a few seconds
        float emit = b.kind == 1 ? 5.0f : 13.0f;
        if (age > emit + PUFF_LIFE) continue;
        Math::Vector base = b.pos;
        if (b.wet) base.y = m_water->GetLevel();
        // the fireball: one at once; a wreck blown apart gets a second, rising one
        if (!b.wet)
        {
            float life = age / (b.kind == 1 ? 1.25f : 0.8f);
            if (life < 1.0f)
            {
                float grow = 1.0f - expf(-life * 5.0f);
                Sprite& s = sprite[count++];
                s.at = base + Math::Vector(0.0f, 2.0f + (b.kind == 1 ? 9.0f : 5.0f) * scale * life, 0.0f);
                s.size = b.size * (b.kind == 1 ? 0.62f : 0.40f) * (0.30f + 0.70f * grow);
                s.life = life;
                s.code = 128.0f + AcHash(j, b.time, 1.0f) * 60.0f;
            }
        }
        for (int k = 0; k < PUFFS; k++)
        {
            float a = age - 0.12f - emit * k / PUFFS;
            if (a <= 0.0f || a >= PUFF_LIFE) continue;
            float h1 = AcHash(k, j, b.time), h2 = AcHash(j, k + 9.0f, b.time);
            float rise = (b.wet ? 14.0f : 32.0f) * scale * (1.0f - expf(-a / 6.0f)) + (b.wet ? 0.6f : 1.3f) * a;
            Sprite& s = sprite[count++];
            s.at = base + Math::Vector((h1 - 0.5f) * 2.5f * scale, 2.5f + rise, (h2 - 0.5f) * 2.5f * scale)
                 + breeze * (a * (0.35f + 0.65f * Math::Min(1.0f, rise / 30.0f)));
            s.size = b.size * (0.15f + 0.036f * a + 0.03f * h1) * (b.wet ? 0.8f : 1.0f);
            s.life = a / PUFF_LIFE;
            // (the later puffs of a wreck burning out are thinner: the shader reads that off the seed's fraction)
            s.code = (b.wet ? 64.0f : 0.0f) + floorf(h2 * 60.0f) + 0.95f * (1.0f - 0.55f * k / PUFFS);
        }
    }
    // The Volcano Arena's vent (round 5, knob vent; 0 = none): a standing plume of ash over the cone's top. Each puff
    // lives VENT_LIFE game seconds and then starts again; where it is follows from the game time alone. A puff next
    // to the camera thins out to nothing (the fight is at the vent: the plume must not hide it).
    const float vent = (m_terrain != nullptr && m_terrain->AcArena()) ? Math::Min(Math::Max(LookGet("vent", 1.0f), 0.0f), 2.0f) : 0.0f;
    if (vent > 0.01f)
    {
        const float VENT_LIFE = 64.0f;
        const Math::Vector v = m_terrain->AcArenaVent();
        const float farLimit = 0.90f * m_engine->GetDeepView(0) * m_engine->GetClippingDistance();
        for (int k = 0; k < VENT_PUFFS; k++)
        {
            const float ph = now / VENT_LIFE + static_cast<float>(k) / VENT_PUFFS;
            const float cyc = floorf(ph), a = (ph - cyc) * VENT_LIFE;
            const float h1 = AcHash(k, cyc, 3.0f), h2 = AcHash(cyc, k + 5.0f, 7.0f);
            const float rise = 9.0f * a + 190.0f * (1.0f - expf(-a / 7.0f));
            const float spread = 26.0f + 2.6f * a;
            Sprite& s = sprite[count++];
            s.at = v + Math::Vector((h1 - 0.5f) * spread, 14.0f + rise, (h2 - 0.5f) * spread) + breeze * (a * 1.1f + a * a * 0.045f);
            s.size = 30.0f + 6.5f * a + 22.0f * h1;
            s.life = a / VENT_LIFE;
            float d = Math::Distance(s.at, eye);
            const float nearK = Math::Min(Math::Max((d - s.size - 60.0f) / (s.size + 260.0f), 0.0f), 1.0f);
            s.code = 192.0f + floorf(h2 * 60.0f) + 0.95f * nearK * Math::Min(vent, 1.0f);
            // (round 6: from far away the plume was not there: the camera's far plane, 600 m with the autocam, cut
            // its sprites off, though the sky behind them is drawn to the horizon. A puff past 90 % of the far
            // plane is drawn on the line to the eye at that distance, as much smaller: the same picture. Ground
            // nearer than that still hides it; ground past it is in the fog)
            if (d + s.size > farLimit && d > 1.0f)
            {
                const float k = farLimit / (d + s.size);
                s.at = eye + (s.at - eye) * k;
                s.size *= k;
            }
        }
    }
    if (debrisOn > 0.5f) AcDrawDebris();
    // each fresh blast's flash and shock ring, the sparks, the hits; the fire and the smoke go over them
    for (int j = 0; j < AC_BLASTS; j++)
    {
        float age = now - m_acBlasts[j].time;
        if (age >= 0.0f && age < 1.4f && m_acBlasts[j].size > 0.0f) AcDrawBlast(m_acBlasts[j].pos, m_acBlasts[j].size, age / 2.0f);
    }
    AcDrawSparks();
    if (vent > 0.01f) AcDrawEmbers();
    AcDrawHits();
    if (count > 0)
    {
        for (int i = 0; i < count; i++) sprite[i].dist = Math::Distance(sprite[i].at, eye);
        std::sort(sprite, sprite + count, [](const Sprite& a, const Sprite& b) { return a.dist > b.dist; });
        int quads = 0;
        for (int i = 0; i < count; i++)
        {
            const Sprite& s = sprite[i];
            if (s.dist < 1.0f) continue;
            Math::Vector fwd = (s.at - eye) * (1.0f / s.dist);
            Math::Vector right = CrossProduct(Math::Vector(0.0f, 1.0f, 0.0f), fwd);
            if (right.Length() < 0.001f) continue;
            right = Normalize(right);
            Math::Vector up = CrossProduct(fwd, right);
            Math::Vector x = right * s.size, y = up * s.size, n(0.0f, 0.0f, -1.0f);
            Math::Point par(s.life, s.code);
            VertexTex2* q = vertex + quads * 6;
            q[0] = VertexTex2(s.at - x + y, n, Math::Point(0.0f, 0.0f), par);
            q[1] = VertexTex2(s.at + x + y, n, Math::Point(1.0f, 0.0f), par);
            q[2] = VertexTex2(s.at - x - y, n, Math::Point(0.0f, 1.0f), par);
            q[3] = q[2];
            q[4] = q[1];
            q[5] = VertexTex2(s.at + x - y, n, Math::Point(1.0f, 1.0f), par);
            quads++;
        }
        if (quads > 0)
        {
            m_engine->SetState(ENG_RSTATE_TTEXTURE_ALPHA | ENG_RSTATE_2FACE, Color(1.0f, 1.0f, 1.0f, 1.0f));
            m_device->SetBlendFunc(BLEND_ONE, BLEND_INV_SRC_ALPHA);
            Math::Matrix identity;
            identity.LoadIdentity();
            m_device->SetTransform(TRANSFORM_WORLD, identity);
            m_device->SetLookParam("uni_Look", look, 6.0f, 0.0f, 0.0f);
            m_device->DrawPrimitive(PRIMITIVE_TRIANGLES, vertex, quads * 6);
            m_engine->AddStatisticTriangle(quads * 2);
            m_device->SetLookParam("uni_Look", look, 4.0f, 0.0f, 0.0f);
            m_engine->SetState(ENG_RSTATE_TTEXTURE_BLACK);     // the next effect sets its own blending again
        }
    }
}

void CParticle::AcDumpState(long long step) const
{
    for (int i = 0; i < MAXPARTICULE*MAXPARTITYPE; i++)
    {
        if (!m_particle[i].used) continue;
        const Particle& p = m_particle[i];
        GetLogger()->Info("ACDETP n=%lld slot=%d type=%d sheet=%d pos=%.6f,%.6f,%.6f speed=%.6f,%.6f,%.6f time=%.6f dur=%.6f "
                          "mass=%.3f link=%d father=%d\n", step, i, static_cast<int>(p.type), p.sheet,
                          p.pos.x, p.pos.y, p.pos.z, p.speed.x, p.speed.y, p.speed.z, p.time, p.duration, p.mass,
                          p.objLink != nullptr ? p.objLink->GetID() : -1, p.objFather != nullptr ? p.objFather->GetID() : -1);
    }
}

void CParticle::CutObjectLink(CObject* obj)
{
    for (int i = 0; i < MAXPARTICULE*MAXPARTITYPE; i++)
    {
        if (!m_particle[i].used) continue;

        if (m_particle[i].objLink == obj)
        {
            // If the object this particle's coordinates are linked to doesn't exist anymore, remove the particle
            DeleteRank(i);
        }

        if (m_particle[i].objFather == obj)
        {
            // If the object that spawned this partcle doesn't exist anymore, remove the link
            m_particle[i].objFather = nullptr;
        }
    }
}

} // namespace Gfx
