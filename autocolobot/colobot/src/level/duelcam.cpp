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
 *   duel       close over the shoulder of the subject (it fills the near third of the frame) towards its
 *              opponent, which is seen beyond it, the shots flying between them
 *   aftermath  the subject (or its opponent) just died: hold the framing on the explosion
 *
 *  Cuts: a shot lasts at least MIN_SHOT real s (a base or establishing shot only QUIET_MIN once a fight starts:
 *  fights are short, 5-10 game-s). It is cut when its subject dies (after the aftermath hold),
 *  when another unit's score beats the subject's by 1.4x + 0.5, when a chased unit reaches a fight (chase ->
 *  duel), or when it gets old (MAX_SHOT; the same subject may be picked again, from the other shoulder).
 *  Inside a shot the framing follows through critically damped springs (no jitter); a cut snaps.
 *  When a building stands between the eye and the subject the camera swings around the subject (55-degree steps).
 *  The eye rises as far as needed for a clear line of sight over the terrain and the water.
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
const float FINALE_LEN = 13.0f;        // one unit's orbit after the result
const float CALM_LEN = 2.5f;           // duel -> chase after this long without an enemy near
const float LOOK_TAU = 0.35f;          // real s
const float EYE_TAU = 0.55f;
const float PITCH_UP_TAU = 0.35f, PITCH_DOWN_TAU = 1.5f;
const float PITCH_MAX = 75.0f * DEG;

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
    static const char* names[] = { "none", "establish", "base", "chase", "duel", "aftermath", "finale" };
    return (s >= 0 && s <= SH_FINALE) ? names[s] : "?";
}

CDuelCam::CDuelCam()
{
    Reset();
}

void CDuelCam::Reset()
{
    m_finale = false;
    m_finaleTeam = 0;
    m_glideUntil = 0.0f;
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
    m_eyeVel = m_lookVel = Math::Vector(0.0f, 0.0f, 0.0f);
    m_lift = 0.0f;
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
    m_swing = 0.0f;
    m_snap = true;
    m_cuts++;
    GetLogger()->Info("DUELCAM t=%.1f shot=%s subj=%d opp=%d why=%s\n", gameTime, ShotName(shot), subj, m_opp, why);
}

void CDuelCam::Finale(int team)
{
    if (!m_enabled || m_finale) return;
    m_finale = true;
    m_finaleTeam = team;
    m_nextSample = 0.0f;   // choose at the next step
}

void CDuelCam::Choose(float gameTime)
{
    float age = m_realClock - m_shotReal0;
    if (m_finale)
    {
        // The winners, one after the other: the bots (shooters first), then their buildings; the losers' if none.
        bool onOne = m_shot == SH_FINALE && m_units.find(m_subj) != m_units.end();
        if (onOne && age < FINALE_LEN) return;
        std::vector<int> ids;
        for (int pass = 0; pass < 3 && ids.empty(); pass++)
            for (int kind = 0; kind <= 3; kind++)
                for (const auto& it : m_units)
                    if (it.second.kind == kind && (pass == 2 || it.second.team == m_finaleTeam) && (pass >= 1 || kind <= 2))
                        ids.push_back(it.first);
        if (ids.empty()) return;
        if (m_shot != SH_FINALE)
        {
            // first the unit in shot, if it is a winner (no cut: the springs carry the view onto the orbit)
            auto cur = m_units.find(m_subj);
            int first = (cur != m_units.end() && cur->second.team == m_finaleTeam) ? m_subj : ids[0];
            bool glide = m_applied;
            StartShot(SH_FINALE, first, "result", gameTime);
            if (glide) m_snap = false;
            return;
        }
        if (onOne && ids.size() == 1 && ids[0] == m_subj) return;   // the only one left: keep circling
        size_t i = 0;
        while (i < ids.size() && ids[i] != m_subj) i++;
        StartShot(SH_FINALE, ids[(i + 1) % ids.size()], "next", gameTime);
        return;
    }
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

bool CDuelCam::Blocked(const Math::Vector& eye, const Math::Vector& subj) const
{
    const float R = 7.5f * M;   // a building's footprint, with margin
    Math::Vector a = Flat(eye), b = Flat(subj);
    Math::Vector ab = b - a;
    float len2 = std::max(1.0f, ab.x * ab.x + ab.z * ab.z);
    for (const auto& it : m_units)
    {
        if (it.second.kind != 3 || it.first == m_subj) continue;
        Math::Vector c = Flat(it.second.pos);
        float s = Math::Clamp(((c.x - a.x) * ab.x + (c.z - a.z) * ab.z) / len2, 0.0f, 0.85f);
        Math::Vector q = a + ab * s;
        if (Math::Distance(q, c) < R && eye.y < it.second.pos.y + 12.0f * M) return true;
    }
    return false;
}

Math::Vector CDuelCam::ClearBack(const Math::Vector& subj, const Math::Vector& back, float dist, float lateral, float height)
{
    static const float swings[] = { 0.0f, 55.0f, -55.0f, 110.0f, -110.0f, 180.0f };
    auto eyeAt = [&](float swing)
    {
        float c = cosf(swing), s = sinf(swing);
        Math::Vector d(back.x * c - back.z * s, 0.0f, back.x * s + back.z * c);
        Math::Vector right(d.z, 0.0f, -d.x);
        return subj + d * dist + right * lateral + Math::Vector(0.0f, height, 0.0f);
    };
    Math::Vector eye = eyeAt(m_swing);
    if (!Blocked(eye, subj)) return eye;
    for (float deg : swings)
    {
        Math::Vector e = eyeAt(deg * DEG);
        if (!Blocked(e, subj)) { m_swing = deg * DEG; return e; }
    }
    return eye + Math::Vector(0.0f, 10.0f * M, 0.0f);   // boxed in: look over the roofs
}

bool CDuelCam::Wanted(Math::Vector& eye, Math::Vector& look, float realAge)
{
    const Math::Vector up(0.0f, 1.0f, 0.0f);
    auto orbit = [&](Math::Vector at, float dist, float az, float pitch)
    {
        look = at;
        eye = at + Math::Vector(cosf(az), 0.0f, sinf(az)) * (dist * cosf(pitch));
        eye.y = at.y + dist * sinf(pitch);
    };
    if (m_shot == SH_ESTABLISH)
    {
        float u = Math::Clamp(realAge / ESTABLISH_LEN, 0.0f, 1.0f);
        Gfx::CTerrain* terrain = Gfx::CEngine::GetInstancePointer()->GetTerrain();
        Math::Vector c(0.0f, 0.0f, 0.0f);
        c.y = terrain->GetFloorLevel(c, true) + 6.0f * M;
        orbit(c, (150.0f - 45.0f * u * (2.0f - u)) * M, (-25.0f + 9.0f * realAge) * DEG, (32.0f - 6.0f * u) * DEG);
        return true;
    }
    if (m_shot == SH_AFTERMATH)
    {
        look = m_wLook;
        eye = m_wEye + (m_wLook - m_wEye) * 0.0005f;   // a slow push-in (per step)
        return true;
    }
    auto it = m_units.find(m_subj);
    if (it == m_units.end()) return false;
    const Unit& u = it->second;
    m_subjPos = u.pos;
    Math::Vector toCentre = Flat(Math::Vector(0.0f, 0.0f, 0.0f) - u.pos);
    if (m_shot == SH_FINALE)
    {
        // a slow circle around a winner, starting on the river side
        float dist = (u.kind == 3 ? 30.0f : (u.kind == 1 ? 14.0f : 11.0f)) * M;
        orbit(u.pos + up * ((u.kind == 3 ? 2.0f : 1.2f) * M), dist, atan2f(toCentre.z, toCentre.x) + m_side * (25.0f + 9.0f * realAge) * DEG, 16.0f * DEG);
        return true;
    }
    if (m_shot == SH_BASE)
    {
        // from the river side, orbiting slowly
        orbit(u.pos + up * (2.0f * M), 34.0f * M, atan2f(toCentre.z, toCentre.x) + m_side * (20.0f + 7.0f * realAge) * DEG, 17.0f * DEG);
        return true;
    }
    auto o = m_units.find(m_opp);
    if (o == m_units.end() && m_shot == SH_CHASE) { m_opp = u.enemy; o = m_units.find(m_opp); }
    if (o != m_units.end()) m_oppPos = o->second.pos;
    Math::Vector toOpp = Flat(m_oppPos - u.pos);
    float sep = toOpp.Length();
    bool fly = (u.kind == 1);
    if (m_shot == SH_CHASE)
    {
        // behind the unit, low and close, looking where it goes
        Math::Vector h = Flat(u.vel);
        if (h.Length() < 1.5f * M) h = (sep > 1.0f) ? toOpp : toCentre;
        if (h.Length() < 0.01f) h = Math::Vector(1.0f, 0.0f, 0.0f);
        h = Math::Normalize(h);
        Math::Vector right(h.z, 0.0f, -h.x);
        eye = ClearBack(u.pos, h * -1.0f, (fly ? 13.0f : 9.5f) * M, -m_side * (3.0f + 0.25f * realAge) * M, (fly ? 2.0f : 3.4f) * M);
        look = u.pos + h * (9.0f * M) + up * (1.2f * M);
        if (m_swing != 0.0f) look = u.pos + up * (1.2f * M);   // swung aside: look at the unit itself
        return true;
    }
    // duel: over the subject's shoulder (it fills the near third of the frame), its opponent beyond
    if (sep < 1.0f) { toOpp = toCentre; sep = std::max(1.0f, toOpp.Length()); }
    Math::Vector d = toOpp * (1.0f / sep);
    Math::Vector right(d.z, 0.0f, -d.x);
    float f = std::min(0.5f, 24.0f * M / sep);
    float oy = (o != m_units.end()) ? m_oppPos.y : u.pos.y;
    eye = ClearBack(u.pos, d * -1.0f, (fly ? 12.0f : 8.5f) * M + 0.06f * sep, -m_side * (3.4f + 0.2f * realAge) * M, (fly ? 2.5f : 3.6f) * M);
    look = u.pos + d * (f * sep) + up * (1.2f * M + (oy - u.pos.y) * f);
    return true;
}

void CDuelCam::Apply(float dtReal, bool snap)
{
    Gfx::CEngine* engine = Gfx::CEngine::GetInstancePointer();
    Gfx::CTerrain* terrain = engine->GetTerrain();
    Gfx::CCamera* camera = CRobotMain::GetInstancePointer()->GetCamera();
    float water = engine->GetWater() != nullptr ? engine->GetWater()->GetLevel() : 0.0f;
    auto ground = [&](const Math::Vector& q) { return std::max(terrain->GetFloorLevel(q, true), water); };

    Math::Vector look = m_look, eye = m_eye;
    // Lift the eye as far as a clear line of sight over the terrain and the water needs (eased).
    float need = std::max(0.0f, ground(eye) + 2.0f * M - eye.y);
    for (int i = 1; i <= 6; i++)
    {
        float s = i / 10.0f;
        Math::Vector q = eye + (look - eye) * s;
        float under = ground(q) + 0.4f * M - q.y;
        if (under > 0.0f) need = std::max(need, under / (1.0f - s));
    }
    need = std::min(need, 25.0f * M);
    if (snap || !m_applied) m_lift = need;
    else m_lift += (need - m_lift) * (1.0f - expf(-dtReal / (need > m_lift ? PITCH_UP_TAU : PITCH_DOWN_TAU)));
    eye.y += m_lift;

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

    Math::Vector eye, look;
    if (!Wanted(eye, look, m_realClock - m_shotReal0)) return;   // the next sample re-picks
    m_wEye = eye;
    m_wLook = look;
    // A shot that starts while the hand-back glide is under way does not cut: the springs carry the view to it.
    bool snap = (m_snap && m_realClock >= m_glideUntil) || !m_applied;
    m_snap = false;
    if (snap)
    {
        m_eye = eye;
        m_look = look;
        m_eyeVel = m_lookVel = Math::Vector(0.0f, 0.0f, 0.0f);
    }
    else
    {
        // critically damped springs: no jitter, no overshoot
        auto spring = [dtReal](Math::Vector& x, Math::Vector& v, const Math::Vector& target, float tau)
        {
            float w = 1.0f / tau;
            Math::Vector acc = (target - x) * (w * w) - v * (2.0f * w);
            v = v + acc * dtReal;
            x = x + v * dtReal;
        };
        spring(m_look, m_lookVel, look, LOOK_TAU);
        spring(m_eye, m_eyeVel, eye, EYE_TAU);
    }
    Apply(dtReal, snap);
}

void CDuelCam::GlideFrom(const Math::Vector& eye, const Math::Vector& look)
{
    if (!m_enabled || m_shot == SH_NONE) return;
    // The shown framing starts at the free camera's view (Apply adds the lift) and the springs carry it to the shot's.
    m_eye = eye;
    m_eye.y -= m_lift;
    m_look = look;
    m_eyeVel = m_lookVel = Math::Vector(0.0f, 0.0f, 0.0f);
    m_snap = false;
    m_applied = true;
    m_glideUntil = m_realClock + 1.5f;
}

std::vector<CDuelCam::Fight> CDuelCam::Fights(const Math::Vector& from) const
{
    std::vector<Fight> out;
    for (const auto& it : m_units)
    {
        const Unit& u = it.second;
        if (u.kind > 1 || u.enemyDist > ENGAGE_R) continue;
        auto e = m_units.find(u.enemy);
        if (e == m_units.end()) continue;
        // a pair of armed units shows up from both sides: keep one
        if (e->second.kind <= 1 && e->second.enemy == it.first && e->first < it.first) continue;
        Fight f;
        f.pos = (u.pos + e->second.pos) * 0.5f;
        f.size = u.enemyDist;
        f.heat = u.heat + e->second.heat;
        out.push_back(f);
    }
    if (out.empty())
    {
        int best = BestSubject(nullptr);
        auto b = m_units.find(best);
        if (b != m_units.end()) out.push_back(Fight{ b->second.pos, 0.0f, 0.0f });
    }
    std::sort(out.begin(), out.end(), [&from](const Fight& a, const Fight& b)
    {
        return Math::Distance(a.pos, from) < Math::Distance(b.pos, from);
    });
    return out;
}
