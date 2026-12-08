/*
 * Autocolobot: automatic aerial "follow the battle" camera. See autocam.h.
 *
 * Algorithm (all distances in engine units; 1 CBOT metre = g_unit = 4 units):
 *  1. Every 0.5 game-s, sample every bot (shooters), insect and queen: position, shield.
 *     Deaths (object gone or dying) and shield drops become decaying "events"
 *     (kill: ant 4 (v3: 3), bot 6, queen 10; hit: 0.5; half-life ~8 game-s).
 *  2. A unit is "in combat" when a bot and an enemy are within 50 m of each other.
 *     Point weights: bot 1 (+2 in combat), winged bot 0.5 (+2), queen 1 (+2),
 *     ant 0 (1.5 in combat; v4: 0.6 within 90 m of a bot; 0.3 if no bot is alive), plus the events. A bot that has not
 *     moved 3 m in 10 game-s and is not in combat is idle (e.g. out of energy): weight 0.1.
 *  3. Pick the densest cluster: the point maximising sum(w * exp(-(d/35 m)^2)), with a
 *     1.3x bonus for staying near the current target (hysteresis). The target is the
 *     kernel-weighted mean of the cluster; its radius is 1.3 x the weighted RMS spread
 *     + 8 m, clamped to 15..55 m. (v3, 2026-12-07: kernel 60 m, 1.6 x rms + 10 m, 20..120 m.)
 *  4. Switch dwell (v4): a cluster more than 35 m from the current look-at must win for
 *     3 game-s in a row before the camera leaves the current engagement; until then the
 *     densest cluster near the look-at is framed. A confirmed switch farther than
 *     1.7 x the camera distance is a hard cut (no whip-pan); shorter ones are panned.
 *     The look-at point follows the target through a critically damped spring
 *     (time constant 3.5 game-s): no jitter, no overshoot. The camera also cuts when the
 *     target stays more than 250 m away for 3 game-s.
 *  5. Zoom: the radius is smoothed (grow 4 s, shrink 8 s); camera distance =
 *     1.15 x radius, 28..60 m (v3: 1.35 x radius, 40..250 m; v4: 1.25 x, 35..80 m).
 *     Azimuth (v5): a limited arc BEHIND the tanks. The base direction points from the enemy
 *     (queens while alive, else the ants near the tanks) to the tanks near the look-at, so
 *     the view is always over the tanks towards the enemy; it follows slowly (tau 4 real s,
 *     <= 8 deg per real s). The eye sweeps base +-70 deg, sinusoidally, one back-and-forth
 *     per 100 REAL seconds (independent of game speed). Pitch is 45 deg down and rises (up to 80 deg,
 *     5 deg steps) when terrain would block the line of sight at the current azimuth or
 *     2.5 real s ahead on the arc; it eases up (tau 0.35 real s) and back down (2 real s).
 *     (v3: fixed azimuth, 50 deg; v4: full orbit per 75 real s.)
 *  5b. Intro (v5, env COLOBOT_AUTOCAM_INTRO real seconds, default 15, 0 = off): before the
 *     battle, CRobotMain freezes the whole simulation (PAUSE_ENGINE | PAUSE_OBJECT_UPDATES,
 *     as photo mode does: no program, physics, spawn or game time advances) while the camera
 *     flies a Catmull-Rom path: high establishing shot over the whole arena -> down over the
 *     queens -> over the densest ant group -> settles behind the tanks exactly where the follow
 *     camera starts. Then the freeze is released and the battle starts from the saved state.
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
#include <cstdlib>

namespace
{
const float M = 4.0f;                 // g_unit: engine units per CBOT metre
const float SAMPLE_DT = 0.5f;
const float COMBAT_R = 50.0f * M;
// Autocolobot (2026-12-08, v4 "closer + orbit"): kernel 60 -> 35 m so the camera frames the single
// most intense engagement instead of the whole spread of the brawl.
const float KERNEL_R = 35.0f * M;
// v4: tanks shoot ants up to ~100 m away, so with close framing the victims die off-frame.
// Ants within THREAT_R of a bot (but not "in combat", 50 m) get weight THREAT_W, which leans
// the frame from the squad towards the killing zone.
const float THREAT_R = 90.0f * M;
const float THREAT_W = 0.6f;
const float EVENT_TAU = 12.0f;        // e-folding time of events (game-s)
const float SPRING_TAU = 3.5f;
const float CUT_DIST = 250.0f * M;
const float CUT_TIME = 3.0f;
// v4: a different engagement (farther than SWITCH_FAR from the current look-at) must win the
// density contest for SWITCH_DWELL game-s in a row before the camera leaves the current one
// (no flip-flopping between two fights). A confirmed switch farther than SWITCH_CUT_FACTOR x the
// camera distance is a clean cut instead of a whip-pan, which at close range is disorienting.
const float SWITCH_FAR = 35.0f * M;
const float SWITCH_DWELL = 3.0f;
const float SWITCH_CUT_FACTOR = 1.7f;
// v5: radius 1.2*rms + 6 m in 12..45 m; distance 1.15*R in 28..60 m. Typical distance ~45 m.
// (v3 2026-12-07: 1.6*rms + 10 m in 20..120 m, 1.35*R in 40..250 m, typical ~100 m;
//  v4: 1.3*rms + 8 m in 15..55 m, 1.25*R in 35..80 m, typical ~57 m - units still small.)
const float R_RMS = 1.2f, R_PAD = 6.0f * M;
const float R_MIN = 12.0f * M, R_MAX = 45.0f * M;
const float D_FACTOR = 1.15f;
const float D_MIN = 28.0f * M, D_MAX = 60.0f * M;
// v5: limited arc BEHIND the tanks (v3: fixed azimuth; v4: full orbit). The base azimuth puts the
// eye on the tanks' side of the action, looking over them towards the enemy (queens while they
// live, else the nearby ants). The eye sweeps sinusoidally +-ARC_AMP around it, one back-and-forth
// per ARC_PERIOD_REAL real seconds (independent of game speed); total sweep 2*ARC_AMP = 140 deg.
// The base direction itself follows slowly (low-pass BASE_TAU, at most BASE_RATE per real second).
const float ARC_AMP = 70.0f * Math::PI / 180.0f;
const float ARC_PERIOD_REAL = 100.0f;
const float BASE_TAU = 4.0f;
const float BASE_RATE = 8.0f * Math::PI / 180.0f;
const float BASE_TANK_R = 120.0f * M;   // tanks near the look-at define "behind the tanks"
const float BASE_ANT_SIGMA = 150.0f * M;
// v5: lead room - the look-at can be shifted towards the enemy by LEAD x distance. Tried 0.25:
// kills in view fell to ~61% (most misses were on the camera side: ants hit the tanks from the
// flanks and rear), so it is off.
const float LEAD = 0.0f;
// v5: intro flyover (real seconds; env COLOBOT_AUTOCAM_INTRO, default 15, 0 = off). The whole
// simulation is frozen (PAUSE_ENGINE | PAUSE_OBJECT_UPDATES, like photo mode) while it flies,
// so no program, physics or spawn runs before it lands behind the tanks.
const float INTRO_DEFAULT = 15.0f;
// Pitch rises to clear terrain using the azimuth this many real seconds ahead (anticipation),
// eases up with PITCH_UP_TAU and back down with PITCH_DOWN_TAU (real seconds).
const float PITCH_LOOKAHEAD_REAL = 2.5f;
const float PITCH_UP_TAU = 0.35f, PITCH_DOWN_TAU = 2.0f;
const float PITCH = 45.0f * Math::PI / 180.0f;   // v5 (v3/v4: 50): flatter, looks towards the enemy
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

float WrapAngle(float a)   // to -pi..pi
{
    while (a > Math::PI) a -= 2.0f * Math::PI;
    while (a < -Math::PI) a += 2.0f * Math::PI;
    return a;
}

template<typename T>
T CatmullRom(const T& p0, const T& p1, const T& p2, const T& p3, float t)
{
    float t2 = t * t, t3 = t2 * t;
    return (p1 * 2.0f + (p2 - p0) * t + (p0 * 2.0f - p1 * 5.0f + p2 * 4.0f - p3) * t2 +
            (p1 * 3.0f - p0 - p2 * 3.0f + p3) * t3) * 0.5f;
}

float RealDt(float dt)   // game seconds -> real seconds
{
    CApplication* app = CApplication::GetInstancePointer();
    float speed = (app != nullptr) ? app->GetSimulationSpeed() : 1.0f;
    return (speed > 0.0f) ? dt / speed : 0.0f;
}
}

CAutoCam::CAutoCam()
{
    const char* intro = getenv("COLOBOT_AUTOCAM_INTRO");
    m_introLen = (intro != nullptr) ? std::max(0.0f, static_cast<float>(atof(intro))) : INTRO_DEFAULT;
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
    m_switchTime = 0.0f;
    m_switchCut = false;
    m_applied = false;
    m_cuts = 0;
    m_pitch = PITCH;
    m_baseAz = m_rawBaseAz = atan2f(-1.0f, 1.0f);
    m_arcT = 0.0f;
    m_introState = 0;
    m_introT = 0.0f;
    m_combatSeen = m_combatTotal = 0;
}

void CAutoCam::SetEnabled(bool enabled, bool withIntro)
{
    if (enabled == m_enabled) return;
    m_enabled = enabled;
    m_introState = (enabled && withIntro && m_introLen > 0.0f) ? 1 : 0;
    GetLogger()->Info("Autocolobot autocam %s\n", enabled ? "on" : "off");
    m_haveTarget = false;   // re-frame from scratch (cut) when switched on
    m_applied = false;
    if (enabled) ApplyDrawDistance();
}

void CAutoCam::ApplyDrawDistance(float minDeep)
{
    // Render only: the aerial view needs more than the scene's DeepView (125 m * clipping).
    Gfx::CEngine* engine = Gfx::CEngine::GetInstancePointer();
    if (engine == nullptr) return;
    float deep = engine->GetDeepView(0);
    if (deep < minDeep)
    {
        engine->SetDeepView(minDeep, 0);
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
            float w = old.kind == 3 ? 10.0f : old.kind == 2 ? 4.0f : 6.0f;   // v4: ant 3 -> 4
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
        bool combat = false, threat = false;
        const std::vector<const Track*>& others = (t.kind <= 1) ? enemies : bots;
        for (const Track* o : others)
        {
            float d = Math::DistanceProjected(t.pos, o->pos);
            if (d < THREAT_R) threat = true;
            if (d < COMBAT_R) { combat = true; break; }
        }
        float w = 0.0f;
        bool idle = !combat && gameTime - t.anchorTime > 10.0f;
        switch (t.kind)
        {
            case 0: w = idle ? 0.1f : 1.0f + (combat ? 2.0f : 0.0f); break;
            case 1: w = idle ? 0.1f : 0.5f + (combat ? 2.0f : 0.0f); break;
            case 2: w = combat ? 1.5f : threat ? THREAT_W : (bots.empty() ? 0.3f : 0.0f); break;
            case 3: w = 1.0f + (combat ? 2.0f : 0.0f); break;
        }
        m_points.push_back({t.pos, w, combat, t.kind});
    }
    for (const Event& e : m_events)
    {
        float w = e.w * expf(-(gameTime - e.time) / EVENT_TAU);
        m_points.push_back({e.pos, w, false, 4});
    }

    // "Behind the tanks" direction: from the enemy towards the tanks near the action.
    if (!bots.empty())
    {
        Math::Vector ref = m_haveTarget ? m_look : Math::Vector(0.0f, 0.0f, 0.0f);
        Math::Vector tank(0.0f, 0.0f, 0.0f);
        int n = 0;
        for (const Track* b : bots)
            if (!m_haveTarget || Math::DistanceProjected(b->pos, ref) < BASE_TANK_R) { tank += b->pos; n++; }
        if (n == 0) { for (const Track* b : bots) tank += b->pos; n = bots.size(); }
        tank = Flat(tank / static_cast<float>(n));
        Math::Vector enemy(0.0f, 0.0f, 0.0f);
        float ew = 0.0f;
        for (const Track* e : enemies) if (e->kind == 3) { enemy += e->pos; ew += 1.0f; }
        if (ew == 0.0f)
        {
            for (const Track* e : enemies)
            {
                float d = Math::DistanceProjected(e->pos, tank) / BASE_ANT_SIGMA;
                float k = expf(-d * d);
                enemy += e->pos * k; ew += k;
            }
        }
        if (ew > 1e-4f)
        {
            enemy = Flat(enemy / ew);
            Math::Vector v = tank - enemy;
            if (v.Length() > 15.0f * M) m_rawBaseAz = atan2f(v.z, v.x);
            if (!m_haveTarget) m_baseAz = m_rawBaseAz;
        }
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
    const Point* best = nullptr;       // densest point overall
    const Point* bestNear = nullptr;   // densest point near the current look-at
    float bestScore = 0.0f, bestNearScore = 0.0f;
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
        bool near = m_haveTarget && Math::DistanceProjected(c.pos, m_look) < SWITCH_FAR;
        if (near) s *= 1.3f;
        if (s > bestScore) { bestScore = s; best = &c; }
        if (near && s > bestNearScore) { bestNearScore = s; bestNear = &c; }
    }
    if (best == nullptr) return;    // nothing to look at: keep the camera where it is

    // Switch dwell: stay on the current engagement until another one has won for a while.
    m_switchCut = false;
    if (m_haveTarget && bestNear != nullptr && best != bestNear &&
        Math::DistanceProjected(best->pos, m_look) >= SWITCH_FAR)
    {
        m_switchTime += SAMPLE_DT;
        if (m_switchTime < SWITCH_DWELL) best = bestNear;
        else { m_switchTime = 0.0f; m_switchCut = true; }
    }
    else m_switchTime = 0.0f;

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
    m_rawRadius = Math::Clamp(R_RMS * rms + R_PAD, R_MIN, R_MAX);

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
    // Cut only if the action stays far away for a while.
    bool cut = false;
    if (Math::DistanceProjected(m_rawTarget, m_look) > CUT_DIST) m_farTime += dt;
    else m_farTime = 0.0f;
    float distNow = Math::Clamp(D_FACTOR * m_radius, D_MIN, D_MAX);
    bool switchCut = m_switchCut && Math::DistanceProjected(m_rawTarget, m_look) > SWITCH_CUT_FACTOR * distNow;
    m_switchCut = false;
    if (m_farTime > CUT_TIME || switchCut || !m_applied)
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

    float dist = Math::Clamp(D_FACTOR * m_radius, D_MIN, D_MAX);

    // Arc behind the tanks (real time: rTime is game time = speed x real time).
    float dtReal = RealDt(dt);
    m_arcT += dtReal;
    if (cut) m_baseAz = m_rawBaseAz;
    else
    {
        float d = WrapAngle(m_rawBaseAz - m_baseAz) * (1.0f - expf(-dtReal / BASE_TAU));
        float lim = BASE_RATE * dtReal;
        m_baseAz = WrapAngle(m_baseAz + Math::Clamp(d, -lim, lim));
    }
    float az = ArcAzimuth(m_arcT);

    Math::Vector look = m_look - Math::Vector(cosf(m_baseAz), 0.0f, sinf(m_baseAz)) * (LEAD * dist);
    PlaceCamera(look, dist, PITCH, az, ArcAzimuth(m_arcT + PITCH_LOOKAHEAD_REAL), dtReal, cut);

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
                          "raw=%.0f,%.0f rawr=%.0f pitch=%.0f az=%.0f base=%.0f combat_in=%d/%d bots_in=%d/%d cut=%d cuts=%d fps=%.0f step=%.3f\n",
                          gameTime, m_lookApplied.x / M, m_lookApplied.z / M, m_lookApplied.y / M,
                          m_eye.x / M, m_eye.z / M, m_eye.y / M,
                          dist / M, m_radius / M, m_rawTarget.x / M, m_rawTarget.z / M, m_rawRadius / M,
                          m_pitch * 180.0f / Math::PI, m_azApplied * 180.0f / Math::PI, m_baseAz * 180.0f / Math::PI, m_combatSeen, m_combatTotal, botsIn, bots,
                          cut ? 1 : 0, m_cuts,
                          m_framesReal > 0.0f ? m_frames / m_framesReal : 0.0f,
                          m_frames > 0 ? (gameTime - m_framesT0) / m_frames : 0.0f);
        m_frames = 0;
        m_framesReal = 0.0f;
        m_framesT0 = gameTime;
        m_combatSeen = m_combatTotal = 0;
    }
}

float CAutoCam::ArcAzimuth(float tReal) const
{
    return m_baseAz + ARC_AMP * sinf(2.0f * Math::PI * tReal / ARC_PERIOD_REAL);
}

void CAutoCam::PlaceCamera(Math::Vector look, float dist, float minPitch, float az, float azAhead,
                           float dtReal, bool snap)
{
    Gfx::CTerrain* terrain = Gfx::CEngine::GetInstancePointer()->GetTerrain();
    Gfx::CCamera* camera = CRobotMain::GetInstancePointer()->GetCamera();
    look.y = terrain->GetFloorLevel(look, true) + 2.0f * M;

    // Lowest pitch (>= minPitch, 5 deg steps) at which terrain does not block the line of sight.
    auto needPitch = [&](float a) {
        Math::Vector dir(cosf(a), 0.0f, sinf(a));
        float p = minPitch;
        for (; ; p += 5.0f * Math::PI / 180.0f)
        {
            Math::Vector e = look + dir * (dist * cosf(p));
            e.y = look.y + dist * sinf(p);
            bool clear = true;
            for (int i = 0; i <= 8 && clear; i++)
            {
                Math::Vector q = e + (look - e) * (i / 10.0f);
                // v5: clearance 4 m (v3/v4: 8 m, too strict for a 28-60 m camera: pitch hit 80 deg)
                if (q.y < terrain->GetFloorLevel(q, true) + 4.0f * M) clear = false;
            }
            if (clear || p >= PITCH_MAX) break;
        }
        return p;
    };
    // Check the current azimuth and where the arc will be shortly, so the camera rises
    // before a ridge comes between it and the action rather than after.
    float pitch = std::max(needPitch(az), needPitch(azAhead));
    if (snap || !m_applied) m_pitch = pitch;
    else
    {
        float tau = (pitch > m_pitch) ? PITCH_UP_TAU : PITCH_DOWN_TAU;
        m_pitch += (pitch - m_pitch) * (1.0f - expf(-dtReal / tau));
    }
    Math::Vector eye = look + Math::Vector(cosf(az), 0.0f, sinf(az)) * (dist * cosf(m_pitch));
    eye.y = look.y + dist * sinf(m_pitch);

    if (camera->GetType() != Gfx::CAM_TYPE_SCRIPT)
    {
        ApplyDrawDistance();
        camera->SetType(Gfx::CAM_TYPE_SCRIPT);
    }
    camera->SetScriptCamera(eye, look);
    m_eye = eye;
    m_lookApplied = look;
    m_azApplied = az;
    m_applied = true;
}

void CAutoCam::IntroFrame(float realDt, float gameTime)
{
    if (m_introState == 1)
    {
        // Plan the flight from the frozen start state.
        Sample(gameTime);
        Math::Vector tank(0.0f, 0.0f, 0.0f), queen(0.0f, 0.0f, 0.0f), ants(0.0f, 0.0f, 0.0f);
        int nt = 0, nq = 0, na = 0;
        for (const auto& it : m_tracks)
        {
            const Track& t = it.second;
            if (t.kind <= 1) { tank += t.pos; nt++; }
            else if (t.kind == 3) { queen += t.pos; nq++; }
            else { ants += t.pos; na++; }
        }
        if (nt == 0 || !m_haveTarget) { m_introState = 0; return; }   // nothing to show
        tank = Flat(tank / static_cast<float>(nt));
        Math::Vector enemy = nq > 0 ? Flat(queen / static_cast<float>(nq)) :
                             na > 0 ? Flat(ants / static_cast<float>(na)) : Math::Vector(0.0f, 0.0f, 0.0f);
        Math::Vector mid = (tank + enemy) * 0.5f;
        float span = std::max(Math::DistanceProjected(tank, enemy), 100.0f * M);
        for (const auto& it : m_tracks)
            span = std::max(span, 0.8f * Math::DistanceProjected(it.second.pos, mid));   // ant spread
        float base = m_baseAz;
        float deg = Math::PI / 180.0f;
        float followDist = Math::Clamp(D_FACTOR * m_radius, D_MIN, D_MAX);
        Math::Vector followLook = m_rawTarget - Math::Vector(cosf(base), 0.0f, sinf(base)) * (LEAD * followDist);
        m_keys.clear();
        // 0: high establishing shot over the whole arena (both sides), from the tanks' quarter
        m_keys.push_back({mid, Math::Clamp(1.1f * span, 300.0f * M, 1500.0f * M), 65.0f * deg, base + 60.0f * deg});
        // 1: swoop down over the queens and their nest
        m_keys.push_back({enemy, 160.0f * M, 38.0f * deg, base + 25.0f * deg});
        // 2: over the densest group of ants (most ants within 60 m), else the field towards the tanks
        Math::Vector antGroup = enemy + (tank - enemy) * 0.6f;
        float antDist = 260.0f * M;
        int bestN = 0;
        for (const auto& a : m_tracks)
        {
            if (a.second.kind != 2) continue;
            int cnt = 0;
            for (const auto& b : m_tracks)
                if (b.second.kind == 2 && Math::DistanceProjected(a.second.pos, b.second.pos) < 60.0f * M) cnt++;
            if (cnt > bestN) { bestN = cnt; antGroup = Flat(a.second.pos); antDist = 110.0f * M; }
        }
        m_keys.push_back({antGroup, antDist, 45.0f * deg, base + 5.0f * deg});
        // 3: settle behind the tanks, exactly where the follow camera starts
        m_keys.push_back({followLook, followDist, PITCH, ArcAzimuth(0.0f)});
        m_introT = 0.0f;
        m_introState = 2;
        ApplyDrawDistance(2000.0f * M);
        GetLogger()->Info("ACINTRO start len=%.1f tanks=%.0f,%.0f enemy=%.0f,%.0f span=%.0f ants=%.0f,%.0f(n=%d)\n",
                          m_introLen, tank.x / M, tank.z / M, enemy.x / M, enemy.z / M, span / M,
                          antGroup.x / M, antGroup.z / M, bestN);
    }
    if (m_introState != 2) return;

    m_introT += std::min(realDt, 0.1f);   // the first frame after loading can be long
    float u = Math::Clamp(m_introT / m_introLen, 0.0f, 1.0f);
    u = u * u * (3.0f - 2.0f * u);        // ease in and out
    float f = u * (m_keys.size() - 1);
    int i = std::min(static_cast<int>(f), static_cast<int>(m_keys.size()) - 2);
    float t = f - i;
    const Key& k0 = m_keys[std::max(i - 1, 0)];
    const Key& k1 = m_keys[i];
    const Key& k2 = m_keys[i + 1];
    const Key& k3 = m_keys[std::min(i + 2, static_cast<int>(m_keys.size()) - 1)];
    Math::Vector look = CatmullRom(k0.look, k1.look, k2.look, k3.look, t);
    float dist = std::max(CatmullRom(k0.dist, k1.dist, k2.dist, k3.dist, t), D_MIN);
    float pitch = CatmullRom(k0.pitch, k1.pitch, k2.pitch, k3.pitch, t);
    float az = CatmullRom(k0.az, k1.az, k2.az, k3.az, t);
    PlaceCamera(look, dist, pitch, az, az, std::min(realDt, 0.1f), m_introT <= realDt);

    if (m_introT >= m_introLen)
    {
        m_introState = 0;
        m_look = m_rawTarget;
        m_lookVel = Math::Vector(0.0f, 0.0f, 0.0f);
        m_arcT = 0.0f;
        m_nextLog = 0.0f;
        // Back to the follow camera's draw distance (rendering a 2 km view every frame is slower,
        // and frame time sets the simulation step: rTime = speed x real frame time).
        Gfx::CEngine* engine = Gfx::CEngine::GetInstancePointer();
        if (engine != nullptr && engine->GetDeepView(0) > 600.0f * M)
        {
            engine->SetDeepView(600.0f * M, 0);
            engine->SetFocus(engine->GetFocus());
        }
        GetLogger()->Info("ACINTRO end t=%.1f\n", gameTime);
    }
}

void CAutoCam::Frame(float rTime, float gameTime)
{
    if (!m_enabled) return;
    if (m_frames == 0 && m_framesReal == 0.0f) m_framesT0 = gameTime;
    m_frames++;
    m_framesReal += RealDt(rTime);
    if (gameTime >= m_nextSample)
    {
        m_nextSample = gameTime + SAMPLE_DT;
        Sample(gameTime);
    }
    if (!m_haveTarget) return;
    UpdateCamera(std::min(rTime, 0.5f), gameTime);
}
