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
 *     per 100 REAL seconds (independent of game speed). Pitch is 28 deg down (env COLOBOT_AUTOCAM_PITCH;
 *     v5: 45) and rises (up to 80 deg,
 *     5 deg steps) when terrain would block the line of sight at the current azimuth or
 *     2.5 real s ahead on the arc; it eases up (tau 0.35 real s) and back down (2 real s).
 *     (v3: fixed azimuth, 50 deg; v4: full orbit per 75 real s.)
 *  5b. Intro (v5, env COLOBOT_AUTOCAM_INTRO real seconds, default 15, 0 = off): before the
 *     battle, CRobotMain freezes the whole simulation (PAUSE_ENGINE | PAUSE_OBJECT_UPDATES,
 *     as photo mode does: no program, physics, spawn or game time advances) while the camera
 *     flies a Catmull-Rom path: high establishing shot over the whole arena -> down over the
 *     queens -> over the densest ant group -> settles exactly where the follow camera starts (behind
 *     the escort flyer, which sits beside the tanks, or behind the tanks without the flyer phase).
 *     Then the freeze is released and the battle starts from the saved state.
 *  5c. Flyer first (2026-12-08, env COLOBOT_AUTOCAM_FLYER, default on): after the intro the camera
 *     FOLLOWS THE ESCORT FLYER, which reaches the ants ahead of the tanks, then BACKTRACKS to the
 *     arc behind the tanks. Phases: intro -> flyer -> backtrack -> arc (ACPHASE lines).
 *     - Flyer: the WingedShooter nearest an enemy (switch only if another is 25 m nearer for 3 game-s).
 *       Focus = what it shoots at (ants/queens within 60 m of it, Gaussian 25 m, nearest dominate),
 *       else what it flies toward (a point up to 45 m ahead towards the nearest enemy). Look-at =
 *       a third of the way from the flyer to the focus, in 3-D (the flyer cruises 20-55 m above the
 *       ground); radius 0.5 x the 3-D separation + 6 m (18..45 m), distance 1.15 x radius (28..60 m,
 *       as the arc); pitch = the base pitch (28 deg, as the arc), or the flyer->focus descent - 28 deg
 *       when that is higher, so the flyer is in the upper part of the frame with its target below
 *       and ahead and the horizon in view (before 12-08 evening: descent + 15, 35..70 deg); azimuth from the focus to the flyer (over its shoulder),
 *       low-pass 3 real s, <= 12 deg per real s. The look-at follows the flyer every frame through
 *       a critically damped spring (1.5 game-s) with the flyer's velocity as feed-forward, so it
 *       does not lag a 12.5 m/s flyer.
 *     - Trigger (whichever first; each knob 0 = off): the tank centroid has closed
 *       COLOBOT_AUTOCAM_FLYER_PROGRESS % (default 70) of its start distance to the queens; or
 *       COLOBOT_AUTOCAM_FLYER_COMBAT tanks (default 2) have an enemy within 50 m; or
 *       COLOBOT_AUTOCAM_FLYER_TIME game-s (default 240) have passed; at once if the followed flyer
 *       dies or the queens die.
 *     - Backtrack: the arc rig (which runs hidden all along) is snapped onto the tank column's own
 *       fight (the densest cluster centred within 40 m of a tank), and the
 *       shown camera blends from the live flyer framing to the live arc framing over
 *       COLOBOT_AUTOCAM_BACKTRACK real s (default 6, smoothstep): mid-way it rises (distance +
 *       0.65 x the flyer-tanks separation, pitch +15 deg) so both are in view, then settles behind
 *       the tank column at the start of the arc sweep. No cut.
 *  6. Logs (log only): ACCAM every 2 game-s (camera + in-view counts, phase, flyer, largest
 *     per-frame camera move "jump"), ACEVT on every death (position, whether it happened inside the
 *     camera view, phase), ACPHASE on every phase change (time, reason, tank progress).
 */

#include "level/autocam.h"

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
#include <cstdio>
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
// Base elevation of the camera above its look-at, for the arc AND the flyer phase: env
// COLOBOT_AUTOCAM_PITCH in degrees, default 28 (2026-12-08, human: "a little too high", asked for
// 25-30 deg; was 45 for the arc, v3/v4 50, and 35..70 for the flyer phase). Terrain clearance can still
// raise it (PlaceCamera, 5-deg steps up to PITCH_MAX).
const float PITCH_DEFAULT_DEG = 28.0f;
const float PITCH_MAX = 80.0f * Math::PI / 180.0f;
const float ARC_LIFT = 2.0f * M;      // arc look-at height above the terrain (v5)
// The Volcano Arena's framing (round 6): the cone's flank ends in the lagoon 425 m from the vent
const float SUMMIT_R_IN = 300.0f * M, SUMMIT_R_OUT = 540.0f * M;

// Flyer first (2026-12-08), see 5c above.
const float FLY_CONTACT_R = 60.0f * M;   // air_support.txt engages at radar 45 and gives up beyond 60
const float FLY_FOCUS_SIGMA = 25.0f * M;
const float FLY_AHEAD = 45.0f * M;
// The escort flyer cruises at a fixed absolute height (~61 m in the volcano: 40-55 m above the
// lowland ants, ~20 m above the plateau), so the framing is 3-D: look-at = flyer + share x
// (focus - flyer) with the focus on the ground; the pitch is the flyer->focus descent + 15 deg
// (35..70 deg), so the eye sits above that line: the flyer shows in the lower part of the frame
// and its target ahead of it, instead of the flyer hiding the target.
// (first try 0.4 / pad 10 m: flyer in view 94%, distance median 50 m, wider than the arc's ~45 m;
//  a look-at nearer the flyer keeps it off the bottom edge at the closer distance)
const float FLY_FOCUS_SHARE = 0.33f;
const float FLY_R_PAD = 6.0f * M, FLY_R_MIN = 18.0f * M, FLY_R_MAX = 45.0f * M;
// 2026-12-08 (human: lower, 25-30 deg): the flyer-phase pitch is the base pitch (COLOBOT_AUTOCAM_PITCH,
// 28), so the eye sits BELOW the flyer->focus line: the flyer shows in the upper part of the frame, its
// target in the lower part, and the horizon at the top. When the flyer is steeply above its target
// (descent > base + 28 deg) the pitch rises to descent - 28 deg, which keeps the flyer inside the
// +-28.6-deg vertical field of view (about +22 deg; offline geometry check, logs/camfs/tools/pitchsim.py).
// (Before: descent + 15 deg, 35..70 deg: 63-66 deg in the cruise, which looked down on the flyer.)
const float FLY_PITCH_UNDER = 28.0f * Math::PI / 180.0f;  // max angle of the eye below the flyer->focus line
const float FLY_PITCH_TOP = 70.0f * Math::PI / 180.0f;
const float FLY_PITCH_TAU = 1.0f;        // real s
const float FLY_SPRING_TAU = 1.5f;       // game s
const float FLY_VEL_TAU = 0.5f;          // game s (low-pass of the flyer velocity feed-forward)
const float FLY_AZ_TAU = 3.0f;           // real s
const float FLY_AZ_RATE = 12.0f * Math::PI / 180.0f;   // rad per real s
const float FLY_AZ_MIN_SEP = 10.0f * M;  // focus closer than this: keep the azimuth
const float FLY_SWITCH_GAIN = 25.0f * M; // another flyer must be this much nearer an enemy ...
const float FLY_SWITCH_DWELL = 3.0f;     // ... for this many game s in a row
const float BT_RISE_FACTOR = 0.65f;      // backtrack: extra distance at mid-move = factor x separation - mean distance
const float BT_RISE_MIN = 10.0f * M, BT_RISE_MAX = 120.0f * M;
const float BT_PITCH_RISE = 15.0f * Math::PI / 180.0f;
// During the backtrack the arc rig frames the densest cluster centred within BT_NEAR_TANK of a tank
// (the tank column's own fight, usually at its front), not the column's centroid: landing on the
// centroid left the 1.3x hysteresis holding the camera behind the fight (N=4: kills in view after
// the backtrack 64% vs 78% for the v5 flow, combat in view 51% vs 66%).
const float BT_NEAR_TANK = 40.0f * M;
// Round 41 (2026-12-24). The flyer rig's look-at HEIGHT follows the flyer slowly (a low-pass, no velocity
// feed-forward): the picture does not bob with every metre the flyer climbs or sinks. Its place over the
// ground follows as before.
const float FLY_Y_TAU = 4.0f;            // game s
// "A unit is always in the picture" (the duel camera's rule: every shot there has a subject). A unit counts as
// in the picture when it is inside the frame and near enough to be made out: a bot or a queen within READ_BOT
// of the eye (a 6 m tank is then 5 % of the picture's height or more), an ant within READ_ANT.
const float READ_BOT = 120.0f * M, READ_ANT = 70.0f * M;
// The follow camera: after KEEP_AFTER real s without one it turns to the nearest bot (the flyer in the flyer
// phase) and holds it for KEEP_HOLD real s; the look-at slides there within KEEP_TAU real s, or cuts if it is far.
const float KEEP_AFTER = 1.0f, KEEP_HOLD = 4.0f, KEEP_TAU = 0.5f;
// The intro: three shots, each with its subject in the picture, instead of one flight through four points
// (which showed the ants from 110 m and, on the way from the cone to the start, 5 s of beach and sea).
// Up to INTRO_CUT of its length: the island from above, down to the queens, along to the nearest group of ants,
// near enough to see them. Then a CUT to the tanks and the flyer at the start, from farther off and to the side,
// closing in to where the follow camera starts.
const float INTRO_CUT = 0.68f;
const float INTRO_QUEEN_DIST = 85.0f * M, INTRO_ANT_DIST = 48.0f * M;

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

float EnvFloat(const char* name, float def)
{
    const char* v = getenv(name);
    return (v != nullptr && *v != 0) ? static_cast<float>(atof(v)) : def;
}

float Smoothstep(float u)
{
    u = Math::Clamp(u, 0.0f, 1.0f);
    return u * u * (3.0f - 2.0f * u);
}
}

const char* CAutoCam::PhaseName(int p)
{
    static const char* names[] = { "none", "intro", "flyer", "backtrack", "arc" };
    return (p >= 0 && p <= PH_ARC) ? names[p] : "?";
}

CAutoCam::CAutoCam()
{
    const char* intro = getenv("COLOBOT_AUTOCAM_INTRO");
    m_introLen = (intro != nullptr) ? std::max(0.0f, static_cast<float>(atof(intro))) : INTRO_DEFAULT;
    m_flyerOn = EnvFloat("COLOBOT_AUTOCAM_FLYER", 1.0f) != 0.0f;
    m_trigProgress = std::max(0.0f, EnvFloat("COLOBOT_AUTOCAM_FLYER_PROGRESS", 70.0f)) / 100.0f;
    m_trigCombat = std::max(0, static_cast<int>(EnvFloat("COLOBOT_AUTOCAM_FLYER_COMBAT", 2.0f)));
    m_trigTime = std::max(0.0f, EnvFloat("COLOBOT_AUTOCAM_FLYER_TIME", 240.0f));
    m_btLen = std::max(0.5f, EnvFloat("COLOBOT_AUTOCAM_BACKTRACK", 6.0f));
    m_basePitch = Math::Clamp(EnvFloat("COLOBOT_AUTOCAM_PITCH", PITCH_DEFAULT_DEG), 10.0f, 80.0f) * Math::PI / 180.0f;
    m_summitPitch = Math::Clamp(EnvFloat("COLOBOT_AUTOCAM_SUMMIT_PITCH", 10.0f), 4.0f, 45.0f) * Math::PI / 180.0f;
    m_keepOn = EnvFloat("COLOBOT_AUTOCAM_KEEP", 1.0f) != 0.0f;   // (round 41) 0 = the camera and the intro as before
    Reset();
}

void CAutoCam::Reset()
{
    m_manual = false;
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
    m_pitch = m_basePitch;
    m_baseAz = m_rawBaseAz = atan2f(-1.0f, 1.0f);
    m_arcT = 0.0f;
    m_introState = 0;
    m_introT = 0.0f;
    m_combatSeen = m_combatTotal = 0;
    m_phase = PH_NONE;
    m_startPending = false;
    m_phaseT0 = m_phaseReal0 = m_realClock = 0.0f;
    m_flyerId = m_flyerCand = -1;
    m_flyerCandTime = 0.0f;
    m_nFlyers = 0;
    m_flyerContact = false;
    m_flyerPosValid = false;
    m_flyerVel = Math::Vector(0.0f, 0.0f, 0.0f);
    m_fInit = m_fSnap = false;
    m_flySeen = m_flyTotal = m_focSeen = m_focTotal = 0;
    m_startDist = 0.0f;
    m_startQueens = 0;
    m_btT = 0.0f;
    m_btAzInit = m_snapBase = false;
    m_arcInit = false;
    m_prevValid = false;
    m_jumpMax = m_eyeVMax = 0.0f;
    m_keepId = -1;
    m_keepUntil = m_keepK = 0.0f;
    m_keeps = 0;
    m_unitSeen = m_unitTotal = 0;
    m_emptyRun = m_emptyMax = m_emptyReal = 0.0f;
    m_introCutDone = false;
}

void CAutoCam::SetEnabled(bool enabled, bool atStart)
{
    if (enabled == m_enabled) return;
    m_enabled = enabled;
    m_manual = false;
    m_introState = (enabled && atStart && m_introLen > 0.0f) ? 1 : 0;
    GetLogger()->Info("Autocolobot autocam %s\n", enabled ? "on" : "off");
    m_haveTarget = false;   // re-frame from scratch (cut) when switched on
    m_applied = false;
    m_arcInit = false;
    m_prevValid = false;
    m_fInit = false;
    m_flyerPosValid = false;
    m_phase = PH_NONE;
    m_startPending = enabled;
    m_startFlyer = enabled && atStart && m_flyerOn;
    m_startAtLevel = atStart;
    if (enabled)
    {
        ApplyDrawDistance();
        GetLogger()->Info("ACCAM config intro=%.1f flyer=%d progress=%.0f combat=%d time=%.0f backtrack=%.1f pitch=%.0f\n",
                          m_introState != 0 ? m_introLen : 0.0f, m_flyerOn ? 1 : 0, m_trigProgress * 100.0f,
                          m_trigCombat, m_trigTime, m_btLen, m_basePitch * 180.0f / Math::PI);
    }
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
            GetLogger()->Info("ACEVT t=%.1f kill=%s id=%d x=%.0f y=%.0f inview=%d phase=%s%s\n",
                              gameTime, KindName(old.kind), it.first,
                              old.pos.x / M, old.pos.z / M, InView(old.pos) ? 1 : 0, PhaseName(m_phase),
                              m_manual ? " manual=1" : "");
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

    // Flyer first: start the phases once the intro is over; check the flyer -> backtrack trigger
    // (EnterBacktrack snaps the hidden arc rig onto the tank column, used just below).
    if (m_startPending && m_introState == 0) StartPhases(gameTime);
    if (m_phase == PH_FLYER) CheckBacktrack(gameTime);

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
    if (m_snapBase)   // backtrack start: the arc begins exactly behind the tank column
    {
        m_baseAz = m_rawBaseAz;
        m_snapBase = false;
    }

    // In-view statistics for combat units (every sample = 0.5 game-s, reported in ACCAM)
    for (const Point& p : m_points)
    {
        if (!p.combat) continue;
        m_combatTotal++;
        if (InView(p.pos)) m_combatSeen++;
    }

    ChooseTarget();

    if (m_phase == PH_BACKTRACK)
    {
        // The arc rig lands on the tank column's own fight (ChooseTarget only looks at clusters near
        // a tank during the backtrack), whatever else out-scores it (e.g. the flyer's fight); from
        // the arc phase on the normal choice (with hysteresis) resumes from there.
        m_switchCut = false;
        m_switchTime = 0.0f;
        if (m_btSnapArc)   // first sample of the backtrack: the hidden rig jumps there (not shown yet)
        {
            m_look = m_rawTarget;
            m_lookVel = Math::Vector(0.0f, 0.0f, 0.0f);
            m_radius = m_rawRadius;
            m_btSnapArc = false;
        }
    }
    if (m_phase == PH_FLYER || m_phase == PH_BACKTRACK) FlyerSample(gameTime);
}

void CAutoCam::ChooseTarget()
{
    const Point* best = nullptr;       // densest point overall
    const Point* bestNear = nullptr;   // densest point near the current look-at
    float bestScore = 0.0f, bestNearScore = 0.0f;
    // backtrack: only clusters centred near a tank (the column's own fight), no switch dwell
    bool tankOnly = (m_phase == PH_BACKTRACK);
    std::vector<Math::Vector> tanks;
    if (tankOnly)
        for (const auto& it : m_tracks) if (it.second.kind == 0) tanks.push_back(it.second.pos);
    if (tanks.empty()) tankOnly = false;
    for (const Point& c : m_points)
    {
        if (c.w <= 0.0f) continue;
        if (tankOnly)
        {
            bool nearTank = false;
            for (const Math::Vector& t : tanks)
                if (Math::DistanceProjected(c.pos, t) < BT_NEAR_TANK) { nearTank = true; break; }
            if (!nearTank) continue;
        }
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
    if (!tankOnly && m_haveTarget && bestNear != nullptr && best != bestNear &&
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
    float dtReal = RealDt(dt);
    // The arc rig (v5) runs all the time; it is shown in the arc phase only (hidden while the flyer
    // phase or the backtrack is on screen, so its snaps are not cuts then).
    bool arcShown = (m_phase == PH_ARC || m_phase == PH_NONE);

    // (round 41) A unit is always in the picture. After KEEP_AFTER real s without one the camera turns to the
    // bot nearest its look-at and holds it for KEEP_HOLD real s (arc: the target is that bot, a cut if it is
    // far; flyer phase: the look-at is the flyer itself). COLOBOT_AUTOCAM_KEEP=0 switches the rule off.
    if (m_keepOn && m_phase != PH_BACKTRACK)
    {
        if (m_keepId < 0 && m_emptyRun > KEEP_AFTER)
        {
            float bestD = 1e30f;
            for (const auto& it : m_tracks)
            {
                if (it.second.kind > 1) continue;
                if (m_phase == PH_FLYER && it.first != m_flyerId) continue;
                float d = Math::DistanceProjected(it.second.pos, m_lookApplied);
                if (d < bestD) { bestD = d; m_keepId = it.first; }
            }
            if (m_keepId >= 0)
            {
                m_keepUntil = m_realClock + KEEP_HOLD;
                m_keeps++;
                GetLogger()->Info("ACCAM keep t=%.1f unit=%d d=%.0f phase=%s empty=%.1f\n", gameTime, m_keepId, bestD / M,
                                  PhaseName(m_phase), m_emptyRun);
                if (arcShown && bestD > SWITCH_CUT_FACTOR * Math::Clamp(D_FACTOR * m_radius, D_MIN, D_MAX)) m_switchCut = true;
            }
        }
        auto kept = m_tracks.find(m_keepId);
        if (m_keepId >= 0 && (kept == m_tracks.end() || m_realClock > m_keepUntil)) m_keepId = -1;
        else if (m_keepId >= 0 && arcShown)
        {
            m_rawTarget = kept->second.pos;
            m_rawRadius = R_MIN;
        }
    }
    else m_keepId = -1;
    float keepWant = (m_keepId >= 0) ? 1.0f : 0.0f;
    m_keepK += (keepWant - m_keepK) * (1.0f - expf(-dtReal / (keepWant > m_keepK ? KEEP_TAU : 4.0f * KEEP_TAU)));

    // Cut only if the action stays far away for a while.
    bool cut = false, snapped = false;
    if (Math::DistanceProjected(m_rawTarget, m_look) > CUT_DIST) m_farTime += dt;
    else m_farTime = 0.0f;
    float distNow = Math::Clamp(D_FACTOR * m_radius, D_MIN, D_MAX);
    bool switchCut = m_switchCut && Math::DistanceProjected(m_rawTarget, m_look) > SWITCH_CUT_FACTOR * distNow;
    m_switchCut = false;
    // (round 41) while a bot is being kept in the picture the look-at goes to it faster than the spring would
    if (m_keepId >= 0 && arcShown && !switchCut)
        m_look += (m_rawTarget - m_look) * (1.0f - expf(-dtReal / KEEP_TAU));
    if (m_farTime > CUT_TIME || switchCut || !m_arcInit)
    {
        cut = arcShown && m_applied && m_arcInit;   // the very first placement is not counted as a cut
        snapped = true;
        m_look = m_rawTarget;
        m_lookVel = Math::Vector(0.0f, 0.0f, 0.0f);
        m_radius = m_rawRadius;
        m_farTime = 0.0f;
        m_arcInit = true;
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
    m_arcT += dtReal;
    if (cut || (snapped && !arcShown)) m_baseAz = m_rawBaseAz;
    else
    {
        float d = WrapAngle(m_rawBaseAz - m_baseAz) * (1.0f - expf(-dtReal / BASE_TAU));
        float lim = BASE_RATE * dtReal;
        m_baseAz = WrapAngle(m_baseAz + Math::Clamp(d, -lim, lim));
    }
    float az = ArcAzimuth(m_arcT);

    Math::Vector look = m_look - Math::Vector(cosf(m_baseAz), 0.0f, sinf(m_baseAz)) * (LEAD * dist);
    if (m_phase == PH_FLYER)
    {
        bool fcut = UpdateFlyerRig(dt, dtReal);
        float fDist = Math::Clamp(D_FACTOR * m_fRadius, D_MIN, D_MAX);
        if (fcut) { cut = true; m_cuts++; }
        m_radiusShown = m_fRadius;
        PlaceCamera(m_fLook, fDist, m_fPitch, m_fAz, m_fAz, dtReal, fcut, m_fLift);
    }
    else if (m_phase == PH_BACKTRACK)
    {
        // Crane move from the (live) flyer framing to the (live) arc framing: smoothstep blend,
        // rising mid-way so the flyer and the tank column are both in view at the top.
        UpdateFlyerRig(dt, dtReal);
        m_btT += dtReal;
        float ul = Math::Clamp(m_btT / m_btLen, 0.0f, 1.0f);
        float u = Smoothstep(ul);
        float bump = sinf(Math::PI * ul);
        float fDist = Math::Clamp(D_FACTOR * m_fRadius, D_MIN, D_MAX);
        // azimuth difference unwrapped continuously (no flip when it passes +-180 deg)
        float rawDelta = WrapAngle(az - m_fAz);
        if (!m_btAzInit) { m_btAzDelta = rawDelta; m_btAzInit = true; }
        else m_btAzDelta += WrapAngle(rawDelta - m_btAzDelta);
        Math::Vector bLook = m_fLook + (look - m_fLook) * u;
        float bDist = fDist + (dist - fDist) * u + m_btRise * bump;
        float bPitch = m_fPitch + (m_basePitch - m_fPitch) * u + BT_PITCH_RISE * bump;
        float bAz = m_fAz + m_btAzDelta * u;
        float bLift = m_fLift + (ARC_LIFT - m_fLift) * u;
        m_radiusShown = m_fRadius + (m_radius - m_fRadius) * u;
        PlaceCamera(bLook, bDist, bPitch, bAz, bAz, dtReal, false, bLift);
        if (ul >= 1.0f)
        {
            SetPhase(PH_ARC, gameTime, "done");
            m_nextLog = gameTime;   // log the first arc frame
        }
    }
    else
    {
        m_radiusShown = m_radius;
        PlaceCamera(look, dist, m_basePitch, az, ArcAzimuth(m_arcT + PITCH_LOOKAHEAD_REAL), dtReal, cut, ARC_LIFT);
    }
    CountUnitShown(dtReal);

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
        char fly[256] = "";
        if (m_phase == PH_FLYER || m_phase == PH_BACKTRACK)
        {
            snprintf(fly, sizeof(fly), " fly=%d fpos=%.0f,%.0f,%.0f foc=%.0f,%.0f fmode=%s fly_in=%d/%d foc_in=%d/%d",
                     m_flyerId, m_flyerPos.x / M, m_flyerPos.z / M, m_flyerPos.y / M, m_focus.x / M, m_focus.z / M,
                     m_flyerContact ? "contact" : "approach", m_flySeen, m_flyTotal, m_focSeen, m_focTotal);
        }
        GetLogger()->Info("ACCAM t=%.1f look=%.0f,%.0f,%.0f eye=%.0f,%.0f,%.0f dist=%.0f r=%.0f "
                          "raw=%.0f,%.0f rawr=%.0f pitch=%.0f az=%.0f base=%.0f combat_in=%d/%d bots_in=%d/%d cut=%d cuts=%d fps=%.0f step=%.3f"
                          " phase=%s jump=%.1f vmax=%.0f summit=%.2f unit_in=%d/%d empty=%.1f keeps=%d%s%s\n",
                          gameTime, m_lookApplied.x / M, m_lookApplied.z / M, m_lookApplied.y / M,
                          m_eye.x / M, m_eye.z / M, m_eye.y / M,
                          m_distApplied / M, m_radiusShown / M, m_rawTarget.x / M, m_rawTarget.z / M, m_rawRadius / M,
                          m_pitch * 180.0f / Math::PI, m_azApplied * 180.0f / Math::PI, m_baseAz * 180.0f / Math::PI, m_combatSeen, m_combatTotal, botsIn, bots,
                          cut ? 1 : 0, m_cuts,
                          m_framesReal > 0.0f ? m_frames / m_framesReal : 0.0f,
                          m_frames > 0 ? (gameTime - m_framesT0) / m_frames : 0.0f,
                          PhaseName(m_phase), m_jumpMax / M, m_eyeVMax / M, m_summitK, m_unitSeen, m_unitTotal, m_emptyMax, m_keeps,
                          fly, m_manual ? " manual=1" : "");
        m_unitSeen = m_unitTotal = 0;
        m_emptyMax = 0.0f;
        m_frames = 0;
        m_framesReal = 0.0f;
        m_framesT0 = gameTime;
        m_combatSeen = m_combatTotal = 0;
        m_flySeen = m_flyTotal = m_focSeen = m_focTotal = 0;
        m_jumpMax = m_eyeVMax = 0.0f;
    }
}

// (round 41) Is a unit in the picture, near enough to be made out? Counted every frame (ACCAM unit_in=, empty=).
bool CAutoCam::UnitShown() const
{
    if (!m_applied) return false;
    for (const auto& it : m_tracks)
    {
        const Track& t = it.second;
        float lim = (t.kind == 2) ? READ_ANT : READ_BOT;
        if (Math::Distance(t.pos, m_eye) <= lim && InView(t.pos)) return true;
    }
    return false;
}

void CAutoCam::CountUnitShown(float dtReal)
{
    m_unitTotal++;
    if (UnitShown()) { m_unitSeen++; m_emptyRun = 0.0f; }
    else
    {
        m_emptyRun += dtReal;
        m_emptyMax = std::max(m_emptyMax, m_emptyRun);
        m_emptyReal += dtReal;
    }
}

float CAutoCam::ArcAzimuth(float tReal) const
{
    return m_baseAz + ARC_AMP * sinf(2.0f * Math::PI * tReal / ARC_PERIOD_REAL);
}

void CAutoCam::PlaceCamera(Math::Vector look, float dist, float minPitch, float az, float azAhead,
                           float dtReal, bool snap, float lift)
{
    Gfx::CTerrain* terrain = Gfx::CEngine::GetInstancePointer()->GetTerrain();
    Gfx::CCamera* camera = CRobotMain::GetInstancePointer()->GetCamera();
    look.y = terrain->GetFloorLevel(look, true) + lift;

    // The Volcano Arena's framing (round 6, SetSummit). The follow camera looks 28 deg down: ground fills the frame,
    // and on the cone neither its summit, the plume over the vent nor the sky is ever seen. Where the look-at is on
    // the cone (all of it within SUMMIT_R_IN of the vent, none past SUMMIT_R_OUT, in the lagoon), the eye comes down
    // to m_summitPitch (10 deg; the terrain check below still raises it), moves back by a third and looks above
    // the fight by a tenth of its distance: the fight in the lower half, the cone rising to the plume behind it, the
    // ring and the sky on top. Not during the intro, which has its own path.
    m_summitK = 0.0f;
    if (m_summit && m_introState == 0)
    {
        const float r = Math::DistanceProjected(look, terrain->AcArenaVent());
        const float t = Math::Clamp((SUMMIT_R_OUT - r) / (SUMMIT_R_OUT - SUMMIT_R_IN), 0.0f, 1.0f);
        m_summitK = t * t * (3.0f - 2.0f * t);
        minPitch += (std::min(minPitch, m_summitPitch) - minPitch) * m_summitK;
        dist *= 1.0f + 0.35f * m_summitK;
        look.y += 0.10f * dist * m_summitK;
    }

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

    // Manual control (Tab): the stock camera of the selected unit is shown; the rigs keep running
    // (so the phase triggers and the in-view bookkeeping stay current) but nothing is written.
    if (!m_manual)
    {
        if (camera->GetType() != Gfx::CAM_TYPE_SCRIPT)
        {
            ApplyDrawDistance();
            camera->SetType(Gfx::CAM_TYPE_SCRIPT);
        }
        camera->SetScriptCamera(eye, look);
    }
    // Cut detector (log only): the largest per-frame move of the eye or the look-at, and the eye
    // speed. A smooth move at speed 4 stays under ~1 m per frame; a cut moves tens of metres.
    if (m_prevValid)
    {
        float de = Math::Distance(eye, m_prevEye), dl = Math::Distance(look, m_prevLook);
        m_jumpMax = std::max(m_jumpMax, std::max(de, dl));
        if (dtReal > 0.0f) m_eyeVMax = std::max(m_eyeVMax, de / dtReal);
    }
    m_prevEye = eye;
    m_prevLook = look;
    m_prevValid = true;
    m_eye = eye;
    m_lookApplied = look;
    m_azApplied = az;
    m_distApplied = dist;
    m_applied = true;
}

void CAutoCam::IntroFrame(float realDt, float gameTime)
{
    if (m_introState == 1)
    {
        // Plan the flight from the frozen start state.
        Sample(gameTime);
        SetPhase(PH_INTRO, gameTime, "start");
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
        m_keys.push_back({mid, Math::Clamp(1.1f * span, 300.0f * M, 1500.0f * M), 65.0f * deg, base + 60.0f * deg, ARC_LIFT});
        // 1: swoop down over the queens and their nest (round 41: from 85 m, was 160)
        m_keys.push_back({enemy, m_keepOn ? INTRO_QUEEN_DIST : 160.0f * M, (m_keepOn ? 30.0f : 38.0f) * deg, base + 25.0f * deg, ARC_LIFT});
        // 2: over the densest group of ants (most ants within 60 m), else the field towards the tanks
        Math::Vector antGroup = enemy + (tank - enemy) * 0.6f;
        float antDist = 260.0f * M;
        int bestN = 0;
        if (!m_keepOn)
        {
            for (const auto& a : m_tracks)
            {
                if (a.second.kind != 2) continue;
                int cnt = 0;
                for (const auto& b : m_tracks)
                    if (b.second.kind == 2 && Math::DistanceProjected(a.second.pos, b.second.pos) < 60.0f * M) cnt++;
                if (cnt > bestN) { bestN = cnt; antGroup = Flat(a.second.pos); antDist = 110.0f * M; }
            }
            m_keys.push_back({antGroup, antDist, 45.0f * deg, base + 5.0f * deg, ARC_LIFT});
        }
        else
        {
            // (round 41) the group of ants to end the first shot on: the centre of the most ants within 25 m of one
            // of them, among those within 150 m of the queens (the camera pans there from the queens: nothing empty
            // in between), from INTRO_ANT_DIST, lower. No ants there: stay on the queens, closer.
            antGroup = enemy;
            antDist = 0.7f * INTRO_QUEEN_DIST;
            m_introAntId = -1;
            for (const auto& a : m_tracks)
            {
                if (a.second.kind != 2 || Math::DistanceProjected(a.second.pos, enemy) > 150.0f * M) continue;
                int cnt = 0;
                Math::Vector c(0.0f, 0.0f, 0.0f);
                for (const auto& b : m_tracks)
                    if (b.second.kind == 2 && Math::DistanceProjected(a.second.pos, b.second.pos) < 25.0f * M) { cnt++; c += b.second.pos; }
                if (cnt > bestN) { bestN = cnt; antGroup = Flat(c / static_cast<float>(cnt)); antDist = INTRO_ANT_DIST; m_introAntId = a.first; }
            }
            m_keys.push_back({antGroup, antDist, 30.0f * deg, base - 10.0f * deg, ARC_LIFT});
        }
        // 3: settle exactly where the follow camera starts: behind the escort flyer (flyer phase,
        //    the flyer sits beside the tanks at the start) or behind the tanks (arc)
        if (m_startFlyer && PickFlyer(gameTime))
        {
            m_fInit = false;
            m_fRawAz = base;
            FlyerSample(gameTime);   // initialises the flyer rig at its raw framing
            m_keys.push_back({m_fLook, Math::Clamp(D_FACTOR * m_fRadius, D_MIN, D_MAX), m_fPitch,
                              m_fAz, m_fLift});
        }
        else
            m_keys.push_back({followLook, followDist, m_basePitch, ArcAzimuth(0.0f), ARC_LIFT});
        if (m_keepOn)
        {
            // (round 41) the second shot opens on the bots at the start, from a quarter farther off and 30 deg to the side
            // (never beyond where a tank can be made out), and closes in to the last key
            Key last = m_keys.back();
            Key open = last;
            open.dist = std::min(1.25f * last.dist, 0.8f * READ_BOT);
            open.pitch = last.pitch + 8.0f * deg;
            open.az = last.az + 30.0f * deg;
            m_keys.back() = open;
            m_keys.push_back(last);
        }
        m_introCutDone = false;
        m_emptyRun = m_emptyMax = m_emptyReal = 0.0f;
        m_unitSeen = m_unitTotal = 0;
        m_introT = 0.0f;
        m_introState = 2;
        ApplyDrawDistance(2000.0f * M);
        GetLogger()->Info("ACINTRO start len=%.1f tanks=%.0f,%.0f enemy=%.0f,%.0f span=%.0f ants=%.0f,%.0f(n=%d)\n",
                          m_introLen, tank.x / M, tank.z / M, enemy.x / M, enemy.z / M, span / M,
                          antGroup.x / M, antGroup.z / M, bestN);
    }
    if (m_introState != 2) return;

    m_introT += std::min(realDt, 0.1f);   // the first frame after loading can be long
    m_realClock += std::min(realDt, 0.1f);
    float u = Math::Clamp(m_introT / m_introLen, 0.0f, 1.0f);
    // (round 41) with the keep rule: keys 0-2 are the first shot (to INTRO_CUT of the time), then a cut, keys 3-4
    // the second. Without it: one flight through the four keys, as before.
    int first = 0, last = static_cast<int>(m_keys.size()) - 1;
    bool snap = m_introT <= realDt;
    if (m_keepOn && m_keys.size() == 5)
    {
        // The world runs during a live intro (the ants walk 3 m/s, the flight takes 60 game-s): the first shot's
        // keys follow their subjects, the queens and the group round the chosen ant (another one if it is gone).
        Math::Vector q(0.0f, 0.0f, 0.0f);
        int nq = 0;
        for (const auto& it : m_tracks) if (it.second.kind == 3) { q += it.second.pos; nq++; }
        float k = 1.0f - expf(-std::min(realDt, 0.1f) / 1.0f);
        if (nq > 0) m_keys[1].look += (Flat(q / static_cast<float>(nq)) - m_keys[1].look) * k;
        if (m_introAntId >= 0)
        {
            auto a = m_tracks.find(m_introAntId);
            if (a == m_tracks.end() || a->second.kind != 2)
            {
                float bestD = 1e30f;
                m_introAntId = -1;
                for (const auto& it : m_tracks)
                {
                    if (it.second.kind != 2) continue;
                    float d = Math::DistanceProjected(it.second.pos, m_keys[2].look);
                    if (d < bestD) { bestD = d; m_introAntId = it.first; }
                }
                a = m_tracks.find(m_introAntId);
            }
            if (a != m_tracks.end())
            {
                Math::Vector c(0.0f, 0.0f, 0.0f);
                int cnt = 0;
                for (const auto& b : m_tracks)
                    if (b.second.kind == 2 && Math::DistanceProjected(a->second.pos, b.second.pos) < 25.0f * M) { cnt++; c += b.second.pos; }
                if (cnt > 0) m_keys[2].look += (Flat(c / static_cast<float>(cnt)) - m_keys[2].look) * k;
            }
        }
        if (u < INTRO_CUT) { last = 2; u = u / INTRO_CUT; }
        else
        {
            first = 3;
            u = (u - INTRO_CUT) / (1.0f - INTRO_CUT);
            if (!m_introCutDone) { snap = true; m_introCutDone = true; m_cuts++; }
        }
    }
    u = u * u * (3.0f - 2.0f * u);        // ease in and out
    float f = u * (last - first);
    int i = first + std::min(static_cast<int>(f), last - first - 1);
    float t = f - (i - first);
    const Key& k0 = m_keys[std::max(i - 1, first)];
    const Key& k1 = m_keys[i];
    const Key& k2 = m_keys[i + 1];
    const Key& k3 = m_keys[std::min(i + 2, last)];
    Math::Vector look = CatmullRom(k0.look, k1.look, k2.look, k3.look, t);
    float dist = std::max(CatmullRom(k0.dist, k1.dist, k2.dist, k3.dist, t), D_MIN);
    float pitch = CatmullRom(k0.pitch, k1.pitch, k2.pitch, k3.pitch, t);
    float az = CatmullRom(k0.az, k1.az, k2.az, k3.az, t);
    float lift = CatmullRom(k0.lift, k1.lift, k2.lift, k3.lift, t);
    PlaceCamera(look, dist, pitch, az, az, std::min(realDt, 0.1f), snap, lift);
    CountUnitShown(std::min(realDt, 0.1f));

    if (m_introT >= m_introLen)
    {
        m_introState = 0;
        m_look = m_rawTarget;
        m_lookVel = Math::Vector(0.0f, 0.0f, 0.0f);
        m_arcT = 0.0f;
        m_nextLog = 0.0f;
        m_arcInit = true;
        // Back to the follow camera's draw distance (rendering a 2 km view every frame is slower,
        // and frame time sets the simulation step: rTime = speed x real frame time).
        Gfx::CEngine* engine = Gfx::CEngine::GetInstancePointer();
        if (engine != nullptr && engine->GetDeepView(0) > 600.0f * M)
        {
            engine->SetDeepView(600.0f * M, 0);
            engine->SetFocus(engine->GetFocus());
        }
        GetLogger()->Info("ACINTRO end t=%.1f jump=%.1f vmax=%.0f unit_in=%d/%d empty=%.1f empty_max=%.1f keep=%d\n", gameTime,
                          m_jumpMax / M, m_eyeVMax / M, m_unitSeen, m_unitTotal, m_emptyReal, m_emptyMax, m_keepOn ? 1 : 0);
        m_jumpMax = m_eyeVMax = 0.0f;
        m_unitSeen = m_unitTotal = 0;
        m_emptyRun = m_emptyMax = m_emptyReal = 0.0f;
        StartPhases(gameTime);
    }
}

void CAutoCam::Frame(float rTime, float gameTime)
{
    if (!m_enabled) return;
    m_realClock += RealDt(rTime);
    if (m_frames == 0 && m_framesReal == 0.0f) m_framesT0 = gameTime;
    m_frames++;
    m_framesReal += RealDt(rTime);
    if (gameTime >= m_nextSample)
    {
        m_nextSample = gameTime + SAMPLE_DT;
        Sample(gameTime);
    }
    if (!m_haveTarget) return;
    if (m_introState != 0) return;   // 2026-12-09: a live intro (scene AutocamIntro live=1) owns the camera
    UpdateCamera(std::min(rTime, 0.5f), gameTime);
}

void CAutoCam::SetManual(bool manual, float gameTime, const char* reason, int unitId)
{
    if (!m_enabled || manual == m_manual) return;
    m_manual = manual;
    GetLogger()->Info("ACMANUAL t=%.1f cam=%s reason=%s id=%d phase=%s dur=%.1f\n", gameTime,
                      manual ? "manual" : "auto", reason, unitId, PhaseName(m_phase),
                      manual ? 0.0f : gameTime - m_manualT0);
    if (manual) m_manualT0 = gameTime;
    else
    {
        // back to the director: re-frame at once (the jump from the unit's view is not a cut)
        m_applied = false;
        m_prevValid = false;
        m_nextLog = gameTime;
    }
}

// ---------------------------------------------------------------------------------------------
// Flyer first (2026-12-08)

void CAutoCam::SetPhase(int phase, float gameTime, const char* reason)
{
    int nComb = 0;
    float prog = TankProgress(&nComb);
    GetLogger()->Info("ACPHASE t=%.1f real=%.1f phase=%s from=%s reason=%s dur=%.1f dur_real=%.1f "
                      "closed=%.0f comb=%d flyer=%d flyers=%d\n",
                      gameTime, m_realClock, PhaseName(phase), PhaseName(m_phase), reason,
                      gameTime - m_phaseT0, m_realClock - m_phaseReal0, prog * 100.0f, nComb,
                      m_flyerId, m_nFlyers);
    m_phase = phase;
    m_phaseT0 = gameTime;
    m_phaseReal0 = m_realClock;
}

void CAutoCam::StartPhases(float gameTime)
{
    m_startPending = false;
    const char* reason = "toggle";
    if (m_startAtLevel) reason = m_flyerOn ? "no_flyer" : "flyer_off";
    if (m_startFlyer && PickFlyer(gameTime))
    {
        // start distance of the tank column to the enemy (the progress trigger)
        m_startQueens = 0;
        for (const auto& it : m_tracks) if (it.second.kind == 3) m_startQueens++;
        m_startDist = std::max(0.0f, TankEnemyDist(nullptr));
        if (!m_fInit) m_fRawAz = m_baseAz;
        FlyerSample(gameTime);
        SetPhase(PH_FLYER, gameTime, "start");
        GetLogger()->Info("ACPHASE start_dist=%.0f queens=%d\n", m_startDist / M, m_startQueens);
        return;
    }
    SetPhase(PH_ARC, gameTime, reason);
}

bool CAutoCam::PickFlyer(float gameTime)
{
    // the flyer nearest an enemy (ant or queen); the current one is kept unless another is
    // FLY_SWITCH_GAIN nearer for FLY_SWITCH_DWELL game-s in a row
    int best = -1;
    float bestD = 1e30f, curD = 1e30f;
    m_nFlyers = 0;
    for (const auto& f : m_tracks)
    {
        if (f.second.kind != 1) continue;
        m_nFlyers++;
        float d = 1e30f;
        for (const auto& e : m_tracks)
            if (e.second.kind >= 2) d = std::min(d, Math::DistanceProjected(f.second.pos, e.second.pos));
        if (best < 0 || d < bestD) { best = f.first; bestD = d; }
        if (f.first == m_flyerId) curD = d;
    }
    if (best < 0) return false;
    if (m_flyerId < 0 || m_tracks.find(m_flyerId) == m_tracks.end())
    {
        m_flyerId = best;
        m_flyerCand = -1;
        m_flyerCandTime = 0.0f;
        m_flyerPosValid = false;
        return true;
    }
    if (best != m_flyerId && bestD < curD - FLY_SWITCH_GAIN)
    {
        if (best == m_flyerCand) m_flyerCandTime += SAMPLE_DT;
        else { m_flyerCand = best; m_flyerCandTime = SAMPLE_DT; }
        if (m_flyerCandTime >= FLY_SWITCH_DWELL)
        {
            GetLogger()->Info("ACPHASE t=%.1f flyer_switch from=%d to=%d\n", gameTime, m_flyerId, best);
            m_flyerId = best;
            m_flyerCand = -1;
            m_flyerCandTime = 0.0f;
            m_flyerPosValid = false;
            m_flyerVel = Math::Vector(0.0f, 0.0f, 0.0f);
            m_fSnap = true;   // UpdateFlyerRig decides between a pan and a cut
        }
    }
    else
    {
        m_flyerCand = -1;
        m_flyerCandTime = 0.0f;
    }
    return true;
}

void CAutoCam::FlyerSample(float gameTime)
{
    if (m_phase == PH_FLYER) PickFlyer(gameTime);
    auto it = m_tracks.find(m_flyerId);
    if (it == m_tracks.end()) return;   // dead (backtrack under way): keep the last framing
    Math::Vector fp = it->second.pos;
    if (!m_flyerPosValid)
    {
        m_flyerPos = fp;
        m_flyerPosValid = true;
    }

    // focus: what the flyer shoots at (enemies within FLY_CONTACT_R, nearest dominate),
    // else what it flies toward (a point ahead towards the nearest enemy)
    Math::Vector sum(0.0f, 0.0f, 0.0f), nearP = fp;
    float ws = 0.0f, dNear = 1e30f;
    for (const auto& e : m_tracks)
    {
        if (e.second.kind < 2) continue;
        float d = Math::DistanceProjected(fp, e.second.pos);
        if (d < dNear) { dNear = d; nearP = e.second.pos; }
        if (d < FLY_CONTACT_R)
        {
            float k = d / FLY_FOCUS_SIGMA;
            float w = expf(-k * k) * (e.second.kind == 3 ? 2.0f : 1.0f);
            sum += Flat(e.second.pos) * w;
            ws += w;
        }
    }
    Math::Vector focus = Flat(fp);
    m_flyerContact = ws > 1e-4f;
    if (m_flyerContact) focus = sum / ws;
    else if (dNear < 1e29f)
    {
        Math::Vector dir = Flat(nearP - fp);
        float l = dir.Length();
        if (l > 1e-3f) focus = Flat(fp) + dir * (std::min(FLY_AHEAD, 0.7f * l) / l);
    }
    Gfx::CTerrain* terrain = Gfx::CEngine::GetInstancePointer()->GetTerrain();
    m_focus = focus;
    // (round 41) over water the focus lies on the water, not on the sea floor under it
    Gfx::CWater* water = Gfx::CEngine::GetInstancePointer()->GetWater();
    m_focus.y = std::max(terrain->GetFloorLevel(focus, true), water != nullptr ? water->GetLevel() : -1e9f) + 1.0f * M;

    Math::Vector sep = Flat(focus - fp);
    float s = sep.Length();
    float drop = fp.y - m_focus.y;                       // how far the flyer is above its focus
    m_fOffset = (m_focus - fp) * FLY_FOCUS_SHARE;         // 3-D
    m_fRawRadius = Math::Clamp(0.5f * sqrtf(s * s + drop * drop) + FLY_R_PAD, FLY_R_MIN, FLY_R_MAX);
    if (s > FLY_AZ_MIN_SEP) m_fRawAz = atan2f(-sep.z, -sep.x);   // eye on the flyer's side of the focus
    float descent = atan2f(std::max(drop, 0.0f), std::max(s, 1.0f));
    m_fRawPitch = Math::Clamp(std::max(m_basePitch, descent - FLY_PITCH_UNDER), m_basePitch,
                              std::max(m_basePitch, FLY_PITCH_TOP));
    Math::Vector rawLook = fp + m_fOffset;

    if (!m_fInit)
    {
        m_fLook = rawLook;
        m_fLookY = rawLook.y;
        m_fLookVel = Math::Vector(0.0f, 0.0f, 0.0f);
        m_fRadius = m_fRawRadius;
        m_fAz = m_fRawAz;
        m_fPitch = m_fRawPitch;
        m_fLift = std::max(ARC_LIFT, m_fLook.y - terrain->GetFloorLevel(m_fLook, true));
        m_fInit = true;
    }

    if (m_phase == PH_FLYER)   // in-view statistics of the flyer phase (every sample)
    {
        m_flyTotal++;
        if (InView(fp)) m_flySeen++;
        if (m_flyerContact)
        {
            m_focTotal++;
            if (InView(m_focus)) m_focSeen++;
        }
    }
}

bool CAutoCam::UpdateFlyerRig(float dt, float dtReal)
{
    // live flyer position every frame (the samples are 0.5 game-s apart: a 12.5 m/s flyer moves 6 m)
    CObjectManager* objMan = CObjectManager::GetInstancePointer();
    CObject* obj = (objMan != nullptr && m_flyerId >= 0) ? objMan->GetObjectById(m_flyerId) : nullptr;
    bool alive = obj != nullptr &&
                 !(obj->Implements(ObjectInterfaceType::Destroyable) &&
                   dynamic_cast<CDestroyableObject*>(obj)->IsDying());
    if (alive)
    {
        Math::Vector p = obj->GetPosition();
        if (!m_flyerPosValid) { m_flyerPos = p; m_flyerPosValid = true; }
        if (dt > 0.0f)
        {
            Math::Vector v = (p - m_flyerPos) / dt;
            m_flyerVel += (v - m_flyerVel) * (1.0f - expf(-dt / FLY_VEL_TAU));
        }
        m_flyerPos = p;
    }
    else m_flyerVel = m_flyerVel * expf(-dt / FLY_VEL_TAU);

    // (round 41) the keep-in-picture rule: look at the flyer itself, not ahead of it
    Math::Vector raw = m_flyerPos + m_fOffset * (1.0f - m_keepK);
    Math::Vector vff = m_flyerVel;
    bool cut = false;
    if (m_fSnap)
    {
        // switched to another flyer: pan if it is close, cut if it is far
        float fDist = Math::Clamp(D_FACTOR * m_fRadius, D_MIN, D_MAX);
        if (Math::DistanceProjected(raw, m_fLook) > SWITCH_CUT_FACTOR * fDist)
        {
            m_fLook = raw;
            m_fLookY = raw.y;
            m_fLookVel = vff;
            m_fRadius = m_fRawRadius;
            m_fAz = m_fRawAz;
            m_fPitch = m_fRawPitch;
            cut = (m_phase == PH_FLYER);
        }
        m_fSnap = false;
    }

    // critically damped spring with the flyer velocity as feed-forward (tracks a constant-velocity
    // flyer without lag; the offset towards the focus changes only at the samples)
    float w = 2.0f / FLY_SPRING_TAU;
    float left = dt;
    while (left > 0.0f)
    {
        float h = std::min(left, 0.05f);
        Math::Vector acc = (raw - m_fLook) * (w * w) + (vff - m_fLookVel) * (2.0f * w);
        m_fLookVel += acc * h;
        m_fLook += m_fLookVel * h;
        left -= h;
    }
    // (round 41) the height on its own, slowly (FLY_Y_TAU); the spring above keeps the place over the ground
    m_fLookY += (raw.y - m_fLookY) * (1.0f - expf(-dt / FLY_Y_TAU));
    m_fLook.y = m_fLookY;
    m_fLookVel.y = 0.0f;
    float tauR = (m_fRawRadius > m_fRadius) ? 2.0f : 4.0f;
    m_fRadius += (m_fRawRadius - m_fRadius) * (1.0f - expf(-dt / tauR));
    m_fPitch += (m_fRawPitch - m_fPitch) * (1.0f - expf(-dtReal / FLY_PITCH_TAU));
    // PlaceCamera puts the look-at at floor + lift: hand it the rig's 3-D height that way
    Gfx::CTerrain* terrain = Gfx::CEngine::GetInstancePointer()->GetTerrain();
    m_fLift = std::max(ARC_LIFT, m_fLook.y - terrain->GetFloorLevel(m_fLook, true));
    float d = WrapAngle(m_fRawAz - m_fAz) * (1.0f - expf(-dtReal / FLY_AZ_TAU));
    float lim = FLY_AZ_RATE * dtReal;
    m_fAz = WrapAngle(m_fAz + Math::Clamp(d, -lim, lim));
    return cut;
}

bool CAutoCam::TankFrame(Math::Vector& center, float& radius) const
{
    // the tank column: ground bots (all bots if there are none, e.g. an all-flyer squad)
    bool anyTank = false;
    for (const auto& it : m_tracks) if (it.second.kind == 0) anyTank = true;
    Math::Vector sum(0.0f, 0.0f, 0.0f);
    int n = 0;
    for (const auto& it : m_tracks)
        if (it.second.kind == 0 || (!anyTank && it.second.kind == 1)) { sum += Flat(it.second.pos); n++; }
    if (n == 0) return false;
    center = sum / static_cast<float>(n);
    float var = 0.0f;
    for (const auto& it : m_tracks)
        if (it.second.kind == 0 || (!anyTank && it.second.kind == 1))
        {
            float d = Math::DistanceProjected(center, it.second.pos);
            var += d * d;
        }
    radius = Math::Clamp(R_RMS * sqrtf(var / n) + R_PAD, R_MIN, R_MAX);
    return true;
}

float CAutoCam::TankProgress(int* nCombat) const
{
    float d = TankEnemyDist(nCombat);
    if (d < 0.0f || m_startDist <= 0.0f) return 0.0f;
    return 1.0f - d / m_startDist;
}

float CAutoCam::TankEnemyDist(int* nCombat) const
{
    // tank column centroid -> queens' centroid (all enemies once the queens are dead); -1 if none.
    // nCombat = tanks with an enemy within COMBAT_R (50 m).
    bool anyTank = false, anyQueen = false;
    for (const auto& it : m_tracks)
    {
        if (it.second.kind == 0) anyTank = true;
        if (it.second.kind == 3) anyQueen = true;
    }
    Math::Vector ts(0.0f, 0.0f, 0.0f), es(0.0f, 0.0f, 0.0f);
    int nt = 0, ne = 0, nc = 0;
    for (const auto& it : m_tracks)
    {
        const Track& t = it.second;
        if (t.kind == 3 || (!anyQueen && t.kind == 2)) { es += t.pos; ne++; }
        if (!(t.kind == 0 || (!anyTank && t.kind == 1))) continue;
        ts += t.pos;
        nt++;
        for (const auto& e : m_tracks)
            if (e.second.kind >= 2 && Math::DistanceProjected(t.pos, e.second.pos) < COMBAT_R) { nc++; break; }
    }
    if (nCombat != nullptr) *nCombat = nc;
    if (nt == 0 || ne == 0) return -1.0f;
    return Math::DistanceProjected(ts / static_cast<float>(nt), es / static_cast<float>(ne));
}

void CAutoCam::CheckBacktrack(float gameTime)
{
    const char* reason = nullptr;
    if (m_tracks.find(m_flyerId) == m_tracks.end()) reason = "flyer_dead";
    else
    {
        int nComb = 0, nq = 0;
        float prog = TankProgress(&nComb);
        for (const auto& it : m_tracks) if (it.second.kind == 3) nq++;
        if (m_startQueens > 0 && nq == 0) reason = "queens_dead";
        else if (m_trigProgress > 0.0f && m_startDist > 0.0f && prog >= m_trigProgress) reason = "progress";
        else if (m_trigCombat > 0 && nComb >= m_trigCombat) reason = "combat";
        else if (m_trigTime > 0.0f && gameTime - m_phaseT0 >= m_trigTime) reason = "time";
    }
    if (reason != nullptr) EnterBacktrack(gameTime, reason);
}

void CAutoCam::EnterBacktrack(float gameTime, const char* reason)
{
    SetPhase(PH_BACKTRACK, gameTime, reason);
    // Put the hidden arc rig behind the tank column (its look-at, radius and base azimuth snap now,
    // while it is not on screen); the shown camera then blends over to it.
    Math::Vector c;
    float r;
    if (TankFrame(c, r))
    {
        m_look = m_rawTarget = c;
        m_lookVel = Math::Vector(0.0f, 0.0f, 0.0f);
        m_radius = m_rawRadius = r;
    }
    m_farTime = 0.0f;
    m_switchTime = 0.0f;
    m_switchCut = false;
    m_arcInit = true;
    m_arcT = 0.0f;
    m_snapBase = true;
    m_btT = 0.0f;
    m_btAzInit = false;
    m_btSnapArc = true;
    float fDist = Math::Clamp(D_FACTOR * m_fRadius, D_MIN, D_MAX);
    float aDist = Math::Clamp(D_FACTOR * m_radius, D_MIN, D_MAX);
    float sep = Math::DistanceProjected(m_fLook, m_look);
    m_btRise = Math::Clamp(BT_RISE_FACTOR * sep - 0.5f * (fDist + aDist), BT_RISE_MIN, BT_RISE_MAX);
    GetLogger()->Info("ACPHASE t=%.1f backtrack sep=%.0f rise=%.0f len=%.1f\n",
                      gameTime, sep / M, m_btRise / M, m_btLen);
}
