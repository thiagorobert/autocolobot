/*
 * Autocolobot: automatic aerial "follow the battle" camera. See autocam.h.
 *
 * Algorithm (all distances in engine units; 1 CBOT metre = g_unit = 4 units):
 *  1. Every 0.5 game-s, sample every bot (shooters), insect and queen: position, shield.
 *     Deaths (object gone or dying) and shield drops become decaying "events"
 *     (kill: ant 3, bot 6, queen 10; hit: 0.5; half-life ~8 game-s).
 *  2. A unit is "in combat" when a bot and an enemy are within 50 m of each other.
 *     Point weights: bot 1 (+2 in combat), winged bot 0.5 (+2), queen 1 (+2),
 *     ant 0 (+1.5 in combat; 0.3 if no bot is alive), plus the events. A bot that has not
 *     moved 3 m in 10 game-s and is not in combat is idle (e.g. out of energy): weight 0.1.
 *  3. Pick the densest cluster: the point maximising sum(w * exp(-(d/60 m)^2)), with a
 *     1.3x bonus for staying near the current target (hysteresis). The target is the
 *     kernel-weighted mean of the cluster; its radius is 1.6 x the weighted RMS spread
 *     + 10 m, clamped to 20..120 m.
 *  4. The look-at point follows the target through a critically damped spring
 *     (time constant 3.5 game-s): no jitter, no overshoot. Only when the target stays
 *     more than 250 m away for 3 game-s does the camera cut.
 *  5. Zoom: the radius is smoothed (grow 4 s, shrink 8 s); camera distance =
 *     1.35 x radius (the cluster core fills the frame at 50 deg pitch, 1.0 rad FOV),
 *     40..250 m.
 *     The eye sits on a fixed azimuth (from the map centre towards the bots' start, so the
 *     camera looks "over the shoulder" of the attack), pitched 50 deg down; the pitch rises
 *     (up to 80 deg) if terrain would block the line of sight.
 *  6. Logs (log only): ACCAM every 2 game-s (camera + in-view counts), ACEVT on every death
 *     (position + whether it happened inside the camera view).
 */

#include "level/autocam.h"

#include "app/app.h"

#include "common/logger.h"

#include "graphics/engine/camera.h"
#include "graphics/engine/engine.h"
#include "graphics/engine/terrain.h"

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
const float M = 4.0f;                 // g_unit: engine units per CBOT metre
const float SAMPLE_DT = 0.5f;
const float COMBAT_R = 50.0f * M;
const float KERNEL_R = 60.0f * M;
const float EVENT_TAU = 12.0f;        // e-folding time of events (game-s)
const float SPRING_TAU = 3.5f;
const float CUT_DIST = 250.0f * M;
const float CUT_TIME = 3.0f;
const float R_MIN = 20.0f * M, R_MAX = 120.0f * M;
const float D_MIN = 40.0f * M, D_MAX = 250.0f * M;
const float PITCH = 50.0f * Math::PI / 180.0f;
const float PITCH_MAX = 80.0f * Math::PI / 180.0f;

// -1 = not tracked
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
        case OBJECT_ANT: case OBJECT_SPIDER: case OBJECT_BEE: case OBJECT_WORM:
            return 2;
        case OBJECT_MOTHER:
            return 3;
        default:
            return -1;
    }
}

const char* KindName(int k)
{
    static const char* names[] = { "bot", "winged", "ant", "queen", "event" };
    return (k >= 0 && k <= 4) ? names[k] : "?";
}

Math::Vector Flat(Math::Vector v) { v.y = 0.0f; return v; }
}

CAutoCam::CAutoCam()
{
    Reset();
}

void CAutoCam::Reset()
{
    m_haveTarget = false;
    m_nextSample = 0.0f;
    m_nextLog = 0.0f;
    m_tracks.clear();
    m_events.clear();
    m_points.clear();
    m_lookVel = Math::Vector(0.0f, 0.0f, 0.0f);
    m_farTime = 0.0f;
    m_applied = false;
    m_cuts = 0;
    m_pitch = PITCH;
    m_azimuth = Math::Normalize(Math::Vector(1.0f, 0.0f, -1.0f));
    m_combatSeen = m_combatTotal = 0;
}

void CAutoCam::SetEnabled(bool enabled)
{
    if (enabled == m_enabled) return;
    m_enabled = enabled;
    GetLogger()->Info("Autocolobot autocam %s\n", enabled ? "on" : "off");
    m_haveTarget = false;   // re-frame from scratch (cut) when switched on
    m_applied = false;
    if (enabled) ApplyDrawDistance();
}

void CAutoCam::ApplyDrawDistance()
{
    // Render only: the aerial view needs more than the scene's DeepView (125 m * clipping).
    Gfx::CEngine* engine = Gfx::CEngine::GetInstancePointer();
    if (engine == nullptr) return;
    float deep = engine->GetDeepView(0);
    if (deep < 600.0f * M)
    {
        engine->SetDeepView(600.0f * M, 0);
        engine->SetFocus(engine->GetFocus());   // recomputes the far plane
    }
}

bool CAutoCam::InView(const Math::Vector& p) const
{
    if (!m_applied) return false;
    Gfx::CEngine* engine = Gfx::CEngine::GetInstancePointer();
    float vfov = 1.0f;     // CCamera::SetType sets focus 1.0 for the script camera
    float aspect = 1368.0f / 768.0f;
    if (engine != nullptr)
    {
        Math::IntPoint size = engine->GetWindowSize();
        if (size.x > 0 && size.y > 0) aspect = static_cast<float>(size.x) / size.y;
    }
    Math::Vector f = Math::Normalize(m_lookApplied - m_eye);
    Math::Vector r = Math::Normalize(Math::CrossProduct(f, Math::Vector(0.0f, 1.0f, 0.0f)));
    Math::Vector u = Math::CrossProduct(r, f);
    Math::Vector v = p - m_eye;
    float z = Math::DotProduct(v, f);
    if (z <= 1.0f) return false;
    float x = Math::DotProduct(v, r) / z;
    float y = Math::DotProduct(v, u) / z;
    float ty = tanf(vfov / 2.0f);
    return fabsf(x) <= ty * aspect && fabsf(y) <= ty;
}

void CAutoCam::Sample(float gameTime)
{
    CObjectManager* objMan = CObjectManager::GetInstancePointer();
    if (objMan == nullptr) return;

    std::map<int, Track> now;
    for (CObject* obj : objMan->GetAllObjects())
    {
        int kind = KindOf(obj->GetType());
        if (kind < 0) continue;
        if (obj->Implements(ObjectInterfaceType::Destroyable) &&
            dynamic_cast<CDestroyableObject*>(obj)->IsDying()) continue;
        Track t;
        t.kind = kind;
        t.pos = obj->GetPosition();
        t.shield = obj->Implements(ObjectInterfaceType::Shielded) ?
                   dynamic_cast<CShieldedObject*>(obj)->GetShield() : 1.0f;
        t.anchor = t.pos;
        t.anchorTime = gameTime;
        auto prev = m_tracks.find(obj->GetID());
        if (prev != m_tracks.end() && Math::DistanceProjected(prev->second.anchor, t.pos) < 3.0f * M)
        {
            t.anchor = prev->second.anchor;
            t.anchorTime = prev->second.anchorTime;
        }
        now[obj->GetID()] = t;
    }

    // Deaths and hits -> events
    for (const auto& it : m_tracks)
    {
        const Track& old = it.second;
        auto cur = now.find(it.first);
        if (cur == now.end())
        {
            float w = old.kind == 3 ? 10.0f : old.kind == 2 ? 3.0f : 6.0f;
            m_events.push_back({old.pos, gameTime, w});
            GetLogger()->Info("ACEVT t=%.1f kill=%s id=%d x=%.0f y=%.0f inview=%d\n",
                              gameTime, KindName(old.kind), it.first,
                              old.pos.x / M, old.pos.z / M, InView(old.pos) ? 1 : 0);
        }
        else if (cur->second.shield < old.shield - 0.0001f)
        {
            m_events.push_back({cur->second.pos, gameTime, 0.5f});
        }
    }
    m_tracks.swap(now);

    // Decay and prune events
    m_events.erase(std::remove_if(m_events.begin(), m_events.end(),
        [gameTime](const Event& e) { return e.w * expf(-(gameTime - e.time) / EVENT_TAU) < 0.05f; }),
        m_events.end());
    if (m_events.size() > 600)
        m_events.erase(m_events.begin(), m_events.begin() + (m_events.size() - 600));

    // Weighted points
    m_points.clear();
    std::vector<const Track*> bots, enemies;
    for (const auto& it : m_tracks)
    {
        if (it.second.kind <= 1) bots.push_back(&it.second);
        else enemies.push_back(&it.second);
    }
    for (const auto& it : m_tracks)
    {
        const Track& t = it.second;
        bool combat = false;
        const std::vector<const Track*>& others = (t.kind <= 1) ? enemies : bots;
        for (const Track* o : others)
        {
            if (Math::DistanceProjected(t.pos, o->pos) < COMBAT_R) { combat = true; break; }
        }
        float w = 0.0f;
        bool idle = !combat && gameTime - t.anchorTime > 10.0f;
        switch (t.kind)
        {
            case 0: w = idle ? 0.1f : 1.0f + (combat ? 2.0f : 0.0f); break;
            case 1: w = idle ? 0.1f : 0.5f + (combat ? 2.0f : 0.0f); break;
            case 2: w = combat ? 1.5f : (bots.empty() ? 0.3f : 0.0f); break;
            case 3: w = 1.0f + (combat ? 2.0f : 0.0f); break;
        }
        m_points.push_back({t.pos, w, combat, t.kind});
    }
    for (const Event& e : m_events)
    {
        float w = e.w * expf(-(gameTime - e.time) / EVENT_TAU);
        m_points.push_back({e.pos, w, false, 4});
    }

    // Initial azimuth: from the map centre towards the bots' centroid (over the attackers' shoulder).
    if (!m_haveTarget && !bots.empty())
    {
        Math::Vector c(0.0f, 0.0f, 0.0f);
        for (const Track* b : bots) c += b->pos;
        c = Flat(c / static_cast<float>(bots.size()));
        if (c.Length() > 10.0f * M) m_azimuth = Math::Normalize(c);
    }

    // In-view statistics for combat units (every sample = 0.5 game-s, reported in ACCAM)
    for (const Point& p : m_points)
    {
        if (!p.combat) continue;
        m_combatTotal++;
        if (InView(p.pos)) m_combatSeen++;
    }

    ChooseTarget();
}

void CAutoCam::ChooseTarget()
{
    const Point* best = nullptr;
    float bestScore = 0.0f;
    for (const Point& c : m_points)
    {
        if (c.w <= 0.0f) continue;
        float s = 0.0f;
        for (const Point& p : m_points)
        {
            if (p.w <= 0.0f) continue;
            float d = Math::DistanceProjected(c.pos, p.pos) / KERNEL_R;
            if (d < 3.0f) s += p.w * expf(-d * d);
        }
        if (m_haveTarget && Math::DistanceProjected(c.pos, m_look) < KERNEL_R) s *= 1.3f;
        if (s > bestScore) { bestScore = s; best = &c; }
    }
    if (best == nullptr) return;    // nothing to look at: keep the camera where it is

    Math::Vector sum(0.0f, 0.0f, 0.0f);
    float wsum = 0.0f;
    const float R2 = 1.5f * KERNEL_R;
    for (const Point& p : m_points)
    {
        if (p.w <= 0.0f) continue;
        float d = Math::DistanceProjected(best->pos, p.pos) / R2;
        if (d > 2.5f) continue;
        float k = p.w * expf(-d * d);
        sum += p.pos * k;
        wsum += k;
    }
    Math::Vector mean = sum / wsum;
    float var = 0.0f;
    for (const Point& p : m_points)
    {
        if (p.w <= 0.0f) continue;
        float d = Math::DistanceProjected(best->pos, p.pos) / R2;
        if (d > 2.5f) continue;
        float k = p.w * expf(-d * d);
        float dm = Math::DistanceProjected(mean, p.pos);
        var += k * dm * dm;
    }
    float rms = sqrtf(var / wsum);
    m_rawTarget = mean;
    m_rawRadius = Math::Clamp(1.6f * rms + 10.0f * M, R_MIN, R_MAX);

    if (!m_haveTarget)
    {
        m_look = m_rawTarget;
        m_lookVel = Math::Vector(0.0f, 0.0f, 0.0f);
        m_radius = m_rawRadius;
        m_haveTarget = true;
    }
}

void CAutoCam::UpdateCamera(float dt, float gameTime)
{
    Gfx::CTerrain* terrain = Gfx::CEngine::GetInstancePointer()->GetTerrain();
    Gfx::CCamera* camera = CRobotMain::GetInstancePointer()->GetCamera();

    // Cut only if the action stays far away for a while.
    bool cut = false;
    if (Math::DistanceProjected(m_rawTarget, m_look) > CUT_DIST) m_farTime += dt;
    else m_farTime = 0.0f;
    if (m_farTime > CUT_TIME || !m_applied)
    {
        cut = m_applied;   // the very first placement is not counted as a cut
        m_look = m_rawTarget;
        m_lookVel = Math::Vector(0.0f, 0.0f, 0.0f);
        m_radius = m_rawRadius;
        m_farTime = 0.0f;
        if (cut) m_cuts++;
    }

    // Critically damped spring towards the raw target (sub-stepped for stability).
    float w = 2.0f / SPRING_TAU;
    float left = dt;
    while (left > 0.0f)
    {
        float h = std::min(left, 0.05f);
        Math::Vector acc = (m_rawTarget - m_look) * (w * w) - m_lookVel * (2.0f * w);
        m_lookVel += acc * h;
        m_look += m_lookVel * h;
        left -= h;
    }

    float tauR = (m_rawRadius > m_radius) ? 4.0f : 8.0f;
    m_radius += (m_rawRadius - m_radius) * (1.0f - expf(-dt / tauR));

    float dist = Math::Clamp(1.35f * m_radius, D_MIN, D_MAX);

    Math::Vector look = m_look;
    look.y = terrain->GetFloorLevel(look, true) + 2.0f * M;

    // Raise the pitch until terrain does not block the view (ease back down slowly).
    float pitch = PITCH;
    Math::Vector eye;
    for (; ; pitch += 5.0f * Math::PI / 180.0f)
    {
        eye = look + m_azimuth * (dist * cosf(pitch));
        eye.y = look.y + dist * sinf(pitch);
        bool clear = true;
        for (int i = 0; i <= 8 && clear; i++)
        {
            Math::Vector q = eye + (look - eye) * (i / 10.0f);
            if (q.y < terrain->GetFloorLevel(q, true) + 8.0f * M) clear = false;
        }
        if (clear || pitch >= PITCH_MAX) break;
    }
    if (pitch > m_pitch || cut) m_pitch = pitch;
    else m_pitch += (pitch - m_pitch) * (1.0f - expf(-dt / 3.0f));
    eye = look + m_azimuth * (dist * cosf(m_pitch));
    eye.y = look.y + dist * sinf(m_pitch);

    if (camera->GetType() != Gfx::CAM_TYPE_SCRIPT)
    {
        ApplyDrawDistance();
        camera->SetType(Gfx::CAM_TYPE_SCRIPT);
    }
    camera->SetScriptCamera(eye, look);
    m_eye = eye;
    m_lookApplied = look;
    m_applied = true;

    if (gameTime >= m_nextLog || cut)
    {
        m_nextLog = gameTime + 2.0f;
        int bots = 0, botsIn = 0;
        for (const Point& p : m_points)
        {
            if (p.kind > 1) continue;
            bots++;
            if (InView(p.pos)) botsIn++;
        }
        GetLogger()->Info("ACCAM t=%.1f look=%.0f,%.0f,%.0f eye=%.0f,%.0f,%.0f dist=%.0f r=%.0f "
                          "raw=%.0f,%.0f rawr=%.0f pitch=%.0f combat_in=%d/%d bots_in=%d/%d cut=%d cuts=%d\n",
                          gameTime, look.x / M, look.z / M, look.y / M, eye.x / M, eye.z / M, eye.y / M,
                          dist / M, m_radius / M, m_rawTarget.x / M, m_rawTarget.z / M, m_rawRadius / M,
                          m_pitch * 180.0f / Math::PI, m_combatSeen, m_combatTotal, botsIn, bots,
                          cut ? 1 : 0, m_cuts);
        m_combatSeen = m_combatTotal = 0;
    }
}

void CAutoCam::Frame(float rTime, float gameTime)
{
    if (!m_enabled) return;
    if (gameTime >= m_nextSample)
    {
        m_nextSample = gameTime + SAMPLE_DT;
        Sample(gameTime);
    }
    if (!m_haveTarget) return;
    UpdateCamera(std::min(rTime, 0.5f), gameTime);
}
