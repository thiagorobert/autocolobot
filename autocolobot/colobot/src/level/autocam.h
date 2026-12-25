/*
 * Autocolobot: automatic aerial "follow the battle" camera (no original equivalent).
 *
 * Render/log only: it reads object positions and shields and drives the existing
 * CAM_TYPE_SCRIPT camera. It creates no object and changes no game state, so it cannot
 * influence the fight. Enabled with COLOBOT_AUTOCAM=1 when autocolobot mode starts, or
 * toggled with the cheat "autocam".
 *
 * Phases (2026-12-08, "flyer first"; logged as ACPHASE and in every ACCAM line):
 *   intro     -> the frozen-world flyover (COLOBOT_AUTOCAM_INTRO real s)
 *   flyer     -> follows the escort WingedShooter nearest the action, framing it and the ants it
 *                shoots at or flies toward (COLOBOT_AUTOCAM_FLYER=0 skips it)
 *   backtrack -> a crane move (rise, pull back, swing) from the flyer to behind the tank column
 *   arc       -> the v5 limited arc behind the tanks (unchanged)
 *
 * Manual control (2026-12-08): while the human drives a unit (Tab, see CRobotMain), the autocam
 * yields: it keeps its state up to date but writes no camera (ACCAM/ACEVT lines end " manual=1").
 */

#pragma once

#include "math/vector.h"

#include <map>
#include <vector>

class CRobotMain;
class CObject;

class CAutoCam
{
public:
    CAutoCam();

    //! Forget all tracking state (new level).
    void Reset();
    //! atStart: switched on at level start (env COLOBOT_AUTOCAM=1): fly the intro, then the flyer
    //! phase. Otherwise (cheat "autocam" mid-game) go straight to the arc.
    void SetEnabled(bool enabled, bool atStart = false);
    //! True while the intro flyover still has to run or is running; CRobotMain freezes the
    //! simulation (PAUSE_ENGINE | PAUSE_OBJECT_UPDATES) meanwhile.
    bool IntroActive() const { return m_enabled && m_introState != 0; }
    //! Intro step, called every frame while IntroActive() (realDt in real seconds).
    void IntroFrame(float realDt, float gameTime);
    bool GetEnabled() const { return m_enabled; }

    //! The Volcano Arena's framing (round 6, COLOBOT_AUTOCAM=volcano; the page's ?autocam=volcano): the same camera
    //! and story, but where the look-at is on the cone the eye comes down and back and looks a little above the
    //! fight, so the summit, the plume over the vent and the horizon are in the frame (see PlaceCamera).
    void SetSummit(bool on) { m_summit = on; }

    //! Called every simulation frame (rTime = game seconds since the last frame).
    void Frame(float rTime, float gameTime);

    //! Manual control (2026-12-08, human: "press TAB to switch perspective to a unit and take control
    //! of it"). While manual, the autocam keeps sampling, logging and running its rigs and phase
    //! triggers, but never touches the camera, so the stock camera of the selected unit is shown.
    //! Leaving manual re-frames at once (the phase the autocam has reached meanwhile).
    void SetManual(bool manual, float gameTime, const char* reason, int unitId = -1);
    bool GetManual() const { return m_manual; }

private:
    enum Phase { PH_NONE = 0, PH_INTRO, PH_FLYER, PH_BACKTRACK, PH_ARC };
    static const char* PhaseName(int p);

    struct Track
    {
        int kind;            // 0 bot, 1 winged bot, 2 ant/insect, 3 queen
        Math::Vector pos;
        float shield;
        Math::Vector anchor;   // position when it last moved > 3 m
        float anchorTime;      // game time of that
    };
    struct Point
    {
        Math::Vector pos;
        float w;
        bool combat;
        int kind;            // as Track, 4 = event
    };
    struct Event
    {
        Math::Vector pos;
        float time;
        float w;
    };

    void Sample(float gameTime);
    void ChooseTarget();
    void UpdateCamera(float dt, float gameTime);
    bool InView(const Math::Vector& p) const;
    void ApplyDrawDistance(float minDeep = 600.0f * 4.0f);
    float ArcAzimuth(float tReal) const;
    //! lift = look-at height above the terrain under it (world units)
    void PlaceCamera(Math::Vector look, float dist, float minPitch, float az, float azAhead,
                     float dtReal, bool snap, float lift);

    // Flyer-first phases
    void SetPhase(int phase, float gameTime, const char* reason);
    void StartPhases(float gameTime);          // after the intro (or at once without one)
    bool PickFlyer(float gameTime);            // choose the flyer nearest the action; false if none
    void FlyerSample(float gameTime);          // focus (what the flyer shoots at / flies to) + raw framing
    void CheckBacktrack(float gameTime);       // the flyer -> backtrack trigger
    void EnterBacktrack(float gameTime, const char* reason);
    bool TankFrame(Math::Vector& center, float& radius) const;   // tank column centre + framing radius
    float TankProgress(int* nCombat) const;    // share of the start distance to the enemy closed (0..1)
    float TankEnemyDist(int* nCombat) const;   // tank centroid -> enemy (queens) distance; -1 if none
    bool UpdateFlyerRig(float dt, float dtReal);   // true = cut (switched to a far flyer)
    bool UnitShown() const;                    // (round 41) a unit is in the picture, near enough to be made out
    void CountUnitShown(float dtReal);         // ... counted every frame

    struct Key
    {
        Math::Vector look;
        float dist, pitch, az, lift;
    };
    bool m_summit = false;        // COLOBOT_AUTOCAM=volcano
    float m_summitPitch = 0.1745f; // COLOBOT_AUTOCAM_SUMMIT_PITCH (env in degrees, default 10): the pitch on the cone
    float m_summitK = 0.0f;       // how much of the summit framing is on (0..1; log)
    float m_introLen = 15.0f;     // real seconds (env COLOBOT_AUTOCAM_INTRO)
    // flyer-first knobs (env, see autocam.cpp)
    bool m_flyerOn = true;        // COLOBOT_AUTOCAM_FLYER
    float m_trigProgress = 0.70f; // COLOBOT_AUTOCAM_FLYER_PROGRESS (env in percent; 0 = off)
    int m_trigCombat = 2;         // COLOBOT_AUTOCAM_FLYER_COMBAT (tanks in combat; 0 = off)
    float m_trigTime = 240.0f;    // COLOBOT_AUTOCAM_FLYER_TIME (game s; 0 = off)
    float m_btLen = 6.0f;         // COLOBOT_AUTOCAM_BACKTRACK (real s)
    float m_basePitch = 0.4887f;  // COLOBOT_AUTOCAM_PITCH (env in degrees, default 28): arc + flyer-phase elevation

    int m_phase = PH_NONE;
    bool m_startPending = false;  // StartPhases() still to run
    bool m_startFlyer = false;    // ... with the flyer phase (switched on at level start, knob on)
    bool m_startAtLevel = false;  // switched on at level start (not by the cheat)
    float m_phaseT0 = 0.0f;       // game time the phase started
    float m_phaseReal0 = 0.0f;    // real clock when the phase started
    float m_realClock = 0.0f;     // real seconds since the camera was switched on (sim speed based)

    // flyer rig
    int m_flyerId = -1;
    int m_flyerCand = -1;         // another flyer that is nearer the action (switch dwell)
    float m_flyerCandTime = 0.0f;
    int m_nFlyers = 0;
    bool m_flyerContact = false;  // an enemy within FLY_CONTACT_R of the flyer
    Math::Vector m_flyerPos;      // live flyer position (every frame)
    Math::Vector m_flyerVel;      // low-passed flyer velocity (world units per game s)
    bool m_flyerPosValid = false;
    Math::Vector m_focus;         // what the flyer shoots at / flies toward
    Math::Vector m_fOffset;       // raw look-at = flyer + offset
    float m_fRawRadius = 0.0f;
    float m_fRawAz = 0.0f;
    float m_fRawPitch = 0.0f;
    Math::Vector m_fLook, m_fLookVel;
    float m_fRadius = 0.0f, m_fAz = 0.0f, m_fPitch = 0.0f, m_fLift = 0.0f;
    bool m_fInit = false;
    float m_fLookY = 0.0f;        // (round 41) the flyer rig's look-at height, followed slowly
    // (round 41) a unit is always in the picture
    bool m_keepOn = true;         // COLOBOT_AUTOCAM_KEEP (0 = off)
    int m_keepId = -1;            // the bot the camera is holding on to (-1 = none)
    float m_keepUntil = 0.0f;     // ... until this real-clock time
    float m_keepK = 0.0f;         // flyer phase: 1 = look at the flyer itself, 0 = the usual look-at ahead of it
    int m_keeps = 0;              // how often the rule stepped in (log)
    int m_unitSeen = 0, m_unitTotal = 0;   // frames with a unit in the picture / frames, since the last ACCAM line
    float m_emptyRun = 0.0f;      // real s without one, running
    float m_emptyMax = 0.0f;      // ... the longest since the last ACCAM line
    float m_emptyReal = 0.0f;     // ... in all (the intro reports and clears it)
    bool m_introCutDone = false;  // the intro's cut to the start has been made
    int m_introAntId = -1;        // the ant whose group the intro's first shot ends on
    bool m_fSnap = false;         // flyer switched far away: cut
    int m_flySeen = 0, m_flyTotal = 0, m_focSeen = 0, m_focTotal = 0;

    // progress trigger
    float m_startDist = 0.0f;     // tank centroid -> enemy at the start of the flyer phase
    int m_startQueens = 0;

    // backtrack
    float m_btT = 0.0f;           // real seconds into the backtrack
    float m_btRise = 0.0f;        // extra distance at the top of the crane move
    float m_btAzDelta = 0.0f;     // arc azimuth - flyer azimuth, unwrapped continuously
    bool m_btAzInit = false;
    bool m_snapBase = false;      // snap the arc base azimuth at the next sample (backtrack start)
    bool m_btSnapArc = false;     // snap the hidden arc rig onto the tank column's fight (backtrack start)
    bool m_arcInit = false;       // the arc rig has a look-at (it runs hidden during flyer/backtrack)

    // cut detector (log only): largest per-frame eye/look-at move since the last ACCAM line
    Math::Vector m_prevEye, m_prevLook;
    bool m_prevValid = false;
    float m_jumpMax = 0.0f;       // world units
    float m_eyeVMax = 0.0f;       // world units per real second
    int m_introState = 0;         // 0 none/done, 1 armed, 2 flying
    float m_introT = 0.0f;
    std::vector<Key> m_keys;

    bool m_enabled = false;
    bool m_manual = false;        // the human controls a unit: no camera writes (SetManual)
    float m_manualT0 = 0.0f;      // game time manual control began
    bool m_haveTarget = false;
    float m_nextSample = 0.0f;
    float m_nextLog = 0.0f;

    std::map<int, Track> m_tracks;
    std::vector<Event> m_events;
    std::vector<Point> m_points;

    // raw (per sample) and smoothed framing
    Math::Vector m_rawTarget;
    float m_rawRadius = 0.0f;
    Math::Vector m_look;          // smoothed look-at point (world units)
    Math::Vector m_lookVel;
    float m_radius = 0.0f;        // smoothed framing radius (world units)
    float m_farTime = 0.0f;       // how long the raw target has been far away
    float m_switchTime = 0.0f;    // how long a far cluster has out-scored the current one
    bool m_switchCut = false;     // ChooseTarget confirmed a switch to a far cluster
    float m_rawBaseAz = 0.0f;     // "behind the tanks" azimuth (rad, atan2(z, x)) from the last sample
    float m_baseAz = 0.0f;        // smoothed base azimuth
    float m_arcT = 0.0f;          // real seconds into the arc
    float m_azApplied = 0.0f;     // azimuth of the eye around the look-at as last applied
    float m_pitch = 0.0f;         // current pitch below horizontal (rad)

    // last applied camera (for the in-view statistics)
    Math::Vector m_eye;
    Math::Vector m_lookApplied;
    bool m_applied = false;
    int m_cuts = 0;
    float m_distApplied = 0.0f;
    float m_radiusShown = 0.0f;

    // stats since the last ACCAM line
    int m_combatSeen = 0, m_combatTotal = 0;
    // frame rate since the last ACCAM line (log only: the simulation step is speed x frame time)
    int m_frames = 0;
    float m_framesReal = 0.0f;
    float m_framesT0 = 0.0f;
};
