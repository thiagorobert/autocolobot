/*
 * Autocolobot: the duel's camera director. See duelcam.h.
 *
 * Distances in engine units (1 CBOT metre = 4 units); shot lengths in REAL seconds (the game runs at speed 2-4).
 *
 *  Every 0.25 game-s every team object is sampled (position, velocity, shield). A shield drop is "heat" on
 *  the victim (decays, 6 game-s); each armed unit knows its nearest enemy. An armed unit's score = 1 + its heat
 *  + its nearest enemy's heat + closeness to that enemy (from 110 m in; +2 within 60 m) + a little for moving.
 *  A base is shown only while no armed unit is on its way or fighting.
 *
 *  Shots (one subject each):
 *   establish  the whole battlefield from the side, pushing in (the first seconds)
 *   base       a slow orbit of a team's base (nothing is fighting yet): alternates teams
 *   chase      behind a unit on its way to the enemy, low and close
 *   duel       over the shoulder of the subject towards its opponent, both in frame; the camera distance
 *              follows their separation
 *   aftermath  the subject (or its opponent) just died: hold the framing on the explosion
 *
 *  Cuts: a shot lasts at least MIN_SHOT real s (a base or establishing shot only QUIET_MIN once a fight starts:
 *  fights are short, 5-10 game-s). It is cut when its subject dies (after the aftermath hold),
 *  when another unit's score beats the subject's by 1.4x + 0.5, when a chased unit reaches a fight (chase ->
 *  duel), or when it gets old (MAX_SHOT; the same subject may be picked again, from the other shoulder).
 *  Inside a shot the framing follows through critically damped springs (no jitter); a cut snaps.
 *  The pitch rises as far as needed for a clear line of sight over the terrain.
 *  Log: DUELCAM t=<game-s> shot=<name> subj=<id> opp=<id> why=<reason> (on every cut).
 */

#include "level/duelcam.h"

#include "app/app.h"

#include "common/logger.h"

#include "graphics/engine/camera.h"
#include "graphics/engine/engine.h"
#include "graphics/engine/terrain.h"
#include "graphics/engine/water.h"

#include "level/robotmain.h"

#include "math/const.h"
#include "math/geometry.h"

#include "object/object.h"
#include "object/object_manager.h"
#include "object/interface/destroyable_object.h"
#include "object/interface/shielded_object.h"

#include <algorithm>
#include <cmath>

namespace
{
const float M = 4.0f;
const float DEG = Math::PI / 180.0f;
const float SAMPLE_DT = 0.25f;
const float HEAT_TAU = 6.0f;           // game-s
const float ENGAGE_R = 60.0f * M;
const float MIN_SHOT = 3.5f;           // real s
const float QUIET_MIN = 1.2f;          // a base / establishing shot may be cut this early for a fight
const float NEAR_R = 110.0f * M;
const float MAX_SHOT = 11.0f;
const float ESTABLISH_LEN = 5.0f;
const float BASE_LEN = 7.0f;
const float AFTERMATH_LEN = 2.6f;
const float CALM_LEN = 2.5f;           // duel -> chase after this long without an enemy near
const float LOOK_TAU = 0.35f;          // real s
const float DIST_TAU = 0.9f;
const float AZ_TAU = 2.2f;
const float PITCH_UP_TAU = 0.35f, PITCH_DOWN_TAU = 1.5f;
const float PITCH_MAX = 75.0f * DEG;

float WrapAngle(float a)
{
    while (a > Math::PI) a -= 2.0f * Math::PI;
    while (a < -Math::PI) a += 2.0f * Math::PI;
    return a;
}

int KindOf(ObjectType t)
{
    switch (t)
    {
        case OBJECT_MOBILEtc: case OBJECT_MOBILEwc: case OBJECT_MOBILEic:
        case OBJECT_MOBILEti: case OBJECT_MOBILEwi: case OBJECT_MOBILEii:
        case OBJECT_MOBILErc:
            return 0;
        case OBJECT_MOBILEfc: case OBJECT_MOBILEfi:
            return 1;
        case OBJECT_MOBILEwa: case OBJECT_MOBILEta: case OBJECT_MOBILEfa: case OBJECT_MOBILEia:
            return 2;
        case OBJECT_FACTORY: case OBJECT_STATION: case OBJECT_CONVERT: case OBJECT_RESEARCH:
        case OBJECT_ENERGY: case OBJECT_REPAIR: case OBJECT_TOWER: case OBJECT_RADAR:
        case OBJECT_LABO: case OBJECT_NUCLEAR: case OBJECT_PARA: case OBJECT_INFO:
            return 3;
        default:
            return -1;
    }
}

Math::Vector Flat(Math::Vector v) { v.y = 0.0f; return v; }
}

const char* CDuelCam::ShotName(int s)
{
    static const char* names[] = { "none", "establish", "base", "chase", "duel", "aftermath" };
    return (s >= 0 && s <= SH_AFTERMATH) ? names[s] : "?";
}

CDuelCam::CDuelCam()
{
    Reset();
}

void CDuelCam::Reset()
{
    m_units.clear();
    m_nextSample = m_lastSample = 0.0f;
    m_realClock = 0.0f;
    m_shot = SH_NONE;
    m_subj = m_opp = -1;
    m_side = 1.0f;
    m_shotReal0 = m_calmReal = 0.0f;
    m_baseTeam = 2;
    m_cuts = 0;
    m_snap = false;
    m_lookVel = Math::Vector(0.0f, 0.0f, 0.0f);
    m_applied = false;
}

void CDuelCam::SetEnabled(bool enabled)
{
    if (enabled == m_enabled) return;
    m_enabled = enabled;
    m_shot = SH_NONE;
    m_applied = false;
    GetLogger()->Info("Autocolobot duel camera %s\n", enabled ? "on" : "off");
}

void CDuelCam::Sample(float gameTime, float dt)
{
    CObjectManager* objMan = CObjectManager::GetInstancePointer();
    if (objMan == nullptr) return;

    std::map<int, Unit> now;
    for (CObject* obj : objMan->GetAllObjects())
    {
        int kind = KindOf(obj->GetType());
        int team = obj->GetTeam();
        if (kind < 0 || (team != 1 && team != 2)) continue;
        if (obj->Implements(ObjectInterfaceType::Destroyable) &&
            dynamic_cast<CDestroyableObject*>(obj)->IsDying()) continue;
        Unit u;
        u.team = team;
        u.kind = kind;
        u.pos = obj->GetPosition();
        u.shield = obj->Implements(ObjectInterfaceType::Shielded) ?
                   dynamic_cast<CShieldedObject*>(obj)->GetShield() : 1.0f;
        auto prev = m_units.find(obj->GetID());
        if (prev != m_units.end() && dt > 0.0f)
        {
            const Unit& o = prev->second;
            Math::Vector v = (u.pos - o.pos) * (1.0f / dt);
            float k = 1.0f - expf(-dt / 0.6f);
            u.vel = o.vel + (v - o.vel) * k;
            u.heat = o.heat * expf(-dt / HEAT_TAU);
            if (u.shield < o.shield - 0.0001f) u.heat += (kind == 3) ? 1.0f : 2.0f;
            u.heat = std::min(u.heat, 12.0f);
        }
        now[obj->GetID()] = u;
    }
    // nearest enemy of every unit
    for (auto& a : now)
    {
        for (const auto& b : now)
        {
            if (b.second.team == a.second.team) continue;
            float d = Math::Distance(a.second.pos, b.second.pos);
            if (d < a.second.enemyDist) { a.second.enemyDist = d; a.second.enemy = b.first; }
        }
    }
    for (auto& a : now)
    {
        Unit& u = a.second;
        float s = u.heat;
        if (u.kind <= 1)
        {
            auto e = now.find(u.enemy);
            if (e != now.end())
            {
                s += 0.7f * e->second.heat;
                if (u.enemyDist < NEAR_R) s += 2.0f * (1.0f - u.enemyDist / NEAR_R);
                if (u.enemyDist < ENGAGE_R) s += 2.0f;
            }
            if (Flat(u.vel).Length() > 1.0f * M) s += 0.6f;
            s += 1.0f;
        }
        else if (u.kind == 3) s *= 0.5f;     // a building under fire: its attacker is the better subject
        else s += 0.3f;
        u.score = s;
    }
    m_units.swap(now);
}

int CDuelCam::BestSubject(float* score) const
{
    int best = -1;
    float bs = -1.0f;
    for (const auto& it : m_units)
    {
        float s = it.second.score;
        if (it.first == m_subj) s += 0.01f;
        if (s > bs) { bs = s; best = it.first; }
    }
    if (score != nullptr) *score = bs;
    return best;
}

void CDuelCam::StartShot(int shot, int subj, const char* why, float gameTime)
{
    bool same = (subj == m_subj && shot == m_shot);
    if (same || (m_cuts % 2) == 1) m_side = -m_side;
    m_shot = shot;
    m_subj = subj;
    m_opp = -1;
    auto u = m_units.find(subj);
    if (u != m_units.end())
    {
        m_opp = u->second.enemy;
        m_subjPos = u->second.pos;
        auto o = m_units.find(m_opp);
        if (o != m_units.end()) m_oppPos = o->second.pos;
    }
    m_shotReal0 = m_realClock;
    m_calmReal = 0.0f;
    m_snap = true;
    m_cuts++;
    GetLogger()->Info("DUELCAM t=%.1f shot=%s subj=%d opp=%d why=%s\n", gameTime, ShotName(shot), subj, m_opp, why);
}

void CDuelCam::Choose(float gameTime)
{
    float age = m_realClock - m_shotReal0;
    if (m_shot == SH_NONE)
    {
        StartShot(SH_ESTABLISH, -1, "start", gameTime);
        return;
    }
    float bestScore = 0.0f;
    int best = BestSubject(&bestScore);
    bool fightOn = bestScore >= 4.0f;   // somebody is within range of an enemy, or being hit
    if (m_shot == SH_ESTABLISH && age < (fightOn ? QUIET_MIN : ESTABLISH_LEN)) return;
    if (m_shot == SH_AFTERMATH && age < AFTERMATH_LEN) return;

    auto pick = [&](const char* why)
    {
        if (best < 0) { if (m_shot != SH_ESTABLISH) StartShot(SH_ESTABLISH, -1, why, gameTime); return; }
        // a grabber or a building under fire: its attacker is the subject, over its shoulder
        if (m_units[best].kind >= 2)
        {
            auto e = m_units.find(m_units[best].enemy);
            if (m_units[best].heat > 0.5f && e != m_units.end() && e->second.kind <= 1 && m_units[best].enemyDist < 1.5f * ENGAGE_R)
                best = m_units[best].enemy;
        }
        const Unit& b = m_units[best];
        if (bestScore < 1.5f)
        {
            // nothing is fighting or marching: show a base (its grabber, else any of its objects)
            int subj = -1;
            for (int pass = 0; pass < 2 && subj < 0; pass++)
                for (const auto& it : m_units)
                    if (it.second.team == m_baseTeam && (pass == 1 || it.second.kind == 2)) { subj = it.first; break; }
            m_baseTeam = 3 - m_baseTeam;
            if (subj >= 0) { StartShot(SH_BASE, subj, why, gameTime); return; }
        }
        bool fight = b.kind <= 1 ? (b.enemyDist < ENGAGE_R) : (b.heat > 0.5f);
        StartShot(fight ? SH_DUEL : (b.kind == 3 ? SH_BASE : SH_CHASE), best, why, gameTime);
    };

    auto cur = m_units.find(m_subj);
    bool hasSubj = (m_shot == SH_BASE || m_shot == SH_CHASE || m_shot == SH_DUEL);
    if (hasSubj && cur == m_units.end())
    {
        // the subject died in shot: hold on the explosion
        m_shot = SH_AFTERMATH;
        m_shotReal0 = m_realClock;
        GetLogger()->Info("DUELCAM t=%.1f shot=aftermath subj=%d opp=%d why=subject-died\n", gameTime, m_subj, m_opp);
        return;
    }
    if (m_shot == SH_DUEL && m_opp >= 0 && m_units.find(m_opp) == m_units.end())
    {
        // the opponent died: hold, then re-pick
        m_shot = SH_AFTERMATH;
        m_shotReal0 = m_realClock;
        GetLogger()->Info("DUELCAM t=%.1f shot=aftermath subj=%d opp=%d why=opponent-died\n", gameTime, m_subj, m_opp);
        return;
    }
    if (m_shot == SH_ESTABLISH || m_shot == SH_AFTERMATH) { pick(m_shot == SH_ESTABLISH ? "opening" : "after"); return; }
    if (age < ((m_shot == SH_BASE && fightOn) ? QUIET_MIN : MIN_SHOT)) return;

    const Unit& c = cur->second;
    if (best != m_subj && bestScore > 1.4f * c.score + 0.5f) { pick("hotter"); return; }
    if (m_shot == SH_CHASE && c.kind <= 1 && c.enemyDist < ENGAGE_R * 0.8f) { best = m_subj; bestScore = c.score; pick("contact"); return; }
    if (m_shot == SH_DUEL && m_calmReal > CALM_LEN) { pick("calm"); return; }
    if (m_shot == SH_BASE && (age > BASE_LEN || bestScore >= 1.5f)) { pick(bestScore >= 1.5f ? "action" : "next-base"); return; }
    if (age > MAX_SHOT) { pick("long"); return; }
}

bool CDuelCam::Wanted(Math::Vector& look, float& dist, float& az, float& pitch, float realAge)
{
    if (m_shot == SH_ESTABLISH)
    {
        look = Math::Vector(0.0f, 0.0f, 0.0f);
        float u = Math::Clamp(realAge / ESTABLISH_LEN, 0.0f, 1.0f);
        dist = (150.0f - 45.0f * u * (2.0f - u)) * M;
        az = (-25.0f + 9.0f * realAge) * DEG;
        pitch = (32.0f - 6.0f * u) * DEG;
        return true;
    }
    if (m_shot == SH_AFTERMATH)
    {
        look = m_look; az = m_az + 0.0f; pitch = m_pitch;
        dist = std::max(12.0f * M, m_dist * (1.0f - 0.0006f));   // a slow push-in (per step)
        return true;
    }
    auto it = m_units.find(m_subj);
    if (it == m_units.end()) return false;
    const Unit& u = it->second;
    m_subjPos = u.pos;
    Math::Vector toCentre = Flat(Math::Vector(0.0f, 0.0f, 0.0f) - u.pos);
    if (m_shot == SH_BASE)
    {
        look = u.pos + Math::Vector(0.0f, 2.0f * M, 0.0f);
        dist = 36.0f * M;
        // from the river side, orbiting slowly
        az = atan2f(toCentre.z, toCentre.x) + m_side * (20.0f + 7.0f * realAge) * DEG;
        pitch = 19.0f * DEG;
        return true;
    }
    auto o = m_units.find(m_opp);
    if (o == m_units.end() && m_shot == SH_CHASE) { m_opp = u.enemy; o = m_units.find(m_opp); }
    if (o != m_units.end()) m_oppPos = o->second.pos;
    Math::Vector toOpp = Flat(m_oppPos - u.pos);
    float sep = toOpp.Length();
    if (m_shot == SH_CHASE)
    {
        Math::Vector h = Flat(u.vel);
        if (h.Length() < 1.5f * M) h = (sep > 1.0f) ? toOpp : toCentre;
        if (h.Length() < 0.01f) h = Math::Vector(1.0f, 0.0f, 0.0f);
        h = Math::Normalize(h);
        bool fly = (u.kind == 1);
        look = u.pos + h * (5.0f * M) + Math::Vector(0.0f, (fly ? 0.5f : 2.0f) * M, 0.0f);
        dist = (fly ? 20.0f : 15.0f) * M;
        az = atan2f(-h.z, -h.x) + m_side * (28.0f + 2.5f * realAge) * DEG;
        pitch = (fly ? 9.0f : 13.0f) * DEG;
        return true;
    }
    // duel: over the subject's shoulder towards the opponent
    if (sep < 1.0f) { toOpp = toCentre; sep = std::max(1.0f, toOpp.Length()); }
    Math::Vector d = toOpp * (1.0f / sep);
    float frameSep = std::min(sep, 90.0f * M);
    Math::Vector mid = u.pos + d * (0.40f * frameSep);
    float oy = (o != m_units.end()) ? m_oppPos.y : u.pos.y;
    mid.y = u.pos.y + (oy - u.pos.y) * 0.40f * (frameSep / sep) + 1.5f * M;
    look = mid;
    dist = Math::Clamp(0.70f * frameSep + 12.0f * M, 15.0f * M, 62.0f * M);
    az = atan2f(-d.z, -d.x) + m_side * (48.0f + 2.0f * realAge) * DEG;
    pitch = 14.0f * DEG + 6.0f * DEG * Math::Clamp(frameSep / (60.0f * M), 0.0f, 1.0f);
    return true;
}

void CDuelCam::Apply(float dtReal, bool snap)
{
    Gfx::CEngine* engine = Gfx::CEngine::GetInstancePointer();
    Gfx::CTerrain* terrain = engine->GetTerrain();
    Gfx::CCamera* camera = CRobotMain::GetInstancePointer()->GetCamera();
    float water = engine->GetWater() != nullptr ? engine->GetWater()->GetLevel() : 0.0f;

    Math::Vector look = m_look;
    float floor = std::max(terrain->GetFloorLevel(look, true), water);
    if (look.y < floor + 1.0f * M) look.y = floor + 1.0f * M;

    // Lowest pitch (5 deg steps) with a clear line of sight over the terrain and the water.
    float need = m_pitch;
    for (; ; need += 5.0f * DEG)
    {
        Math::Vector dir(cosf(m_az), 0.0f, sinf(m_az));
        Math::Vector e = look + dir * (m_dist * cosf(need));
        e.y = look.y + m_dist * sinf(need);
        bool clear = true;
        for (int i = 0; i <= 8 && clear; i++)
        {
            Math::Vector q = e + (look - e) * (i / 10.0f);
            if (q.y < std::max(terrain->GetFloorLevel(q, true), water) + 2.5f * M) clear = false;
        }
        if (clear || need >= PITCH_MAX) break;
    }
    static float shown = 0.0f;
    if (snap || !m_applied) shown = need;
    else shown += (need - shown) * (1.0f - expf(-dtReal / (need > shown ? PITCH_UP_TAU : PITCH_DOWN_TAU)));

    Math::Vector eye = look + Math::Vector(cosf(m_az), 0.0f, sinf(m_az)) * (m_dist * cosf(shown));
    eye.y = look.y + m_dist * sinf(shown);

    if (camera->GetType() != Gfx::CAM_TYPE_SCRIPT)
    {
        // Render only: these shots see farther than the scene's DeepView.
        if (engine->GetDeepView(0) < 600.0f * M)
        {
            engine->SetDeepView(600.0f * M, 0);
            engine->SetFocus(engine->GetFocus());
        }
        camera->SetType(Gfx::CAM_TYPE_SCRIPT);
    }
    camera->SetScriptCamera(eye, look);
    m_applied = true;
}

void CDuelCam::Frame(float rTime, float gameTime)
{
    if (!m_enabled) return;
    CApplication* app = CApplication::GetInstancePointer();
    float speed = (app != nullptr) ? app->GetSimulationSpeed() : 1.0f;
    float dtReal = (speed > 0.0f) ? rTime / speed : 0.0f;
    m_realClock += dtReal;

    if (gameTime >= m_nextSample)
    {
        Sample(gameTime, gameTime - m_lastSample);
        m_lastSample = gameTime;
        m_nextSample = gameTime + SAMPLE_DT;
        if (m_shot == SH_DUEL)
        {
            auto it = m_units.find(m_subj);
            bool calm = it != m_units.end() && it->second.enemyDist > ENGAGE_R * 1.15f && it->second.heat < 0.3f;
            m_calmReal = calm ? m_calmReal + SAMPLE_DT / std::max(0.01f, speed) : 0.0f;
        }
        Choose(gameTime);
    }
    if (m_shot == SH_NONE) return;

    Math::Vector look;
    float dist, az, pitch;
    if (!Wanted(look, dist, az, pitch, m_realClock - m_shotReal0)) return;   // the next sample re-picks
    bool snap = m_snap || !m_applied;
    m_snap = false;
    if (snap)
    {
        m_look = look; m_dist = dist; m_az = az; m_pitch = pitch;
        m_lookVel = Math::Vector(0.0f, 0.0f, 0.0f);
    }
    else
    {
        // critically damped spring on the look-at; first-order on the rest
        float w = 1.0f / LOOK_TAU;
        Math::Vector acc = (look - m_look) * (w * w) - m_lookVel * (2.0f * w);
        m_lookVel = m_lookVel + acc * dtReal;
        m_look = m_look + m_lookVel * dtReal;
        m_dist += (dist - m_dist) * (1.0f - expf(-dtReal / DIST_TAU));
        m_az += WrapAngle(az - m_az) * (1.0f - expf(-dtReal / AZ_TAU));
        m_pitch += (pitch - m_pitch) * (1.0f - expf(-dtReal / DIST_TAU));
    }
    Apply(dtReal, snap);
}
