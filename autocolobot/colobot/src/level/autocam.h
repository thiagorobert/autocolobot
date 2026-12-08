/*
 * Autocolobot: automatic aerial "follow the battle" camera (no original equivalent).
 *
 * Render/log only: it reads object positions and shields and drives the existing
 * CAM_TYPE_SCRIPT camera. It creates no object and changes no game state, so it cannot
 * influence the fight. Enabled with COLOBOT_AUTOCAM=1 when autocolobot mode starts, or
 * toggled with the cheat "autocam".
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
    //! withIntro: fly the intro first (only when switched on at level start, env COLOBOT_AUTOCAM=1).
    void SetEnabled(bool enabled, bool withIntro = false);
    //! True while the intro flyover still has to run or is running; CRobotMain freezes the
    //! simulation (PAUSE_ENGINE | PAUSE_OBJECT_UPDATES) meanwhile.
    bool IntroActive() const { return m_enabled && m_introState != 0; }
    //! Intro step, called every frame while IntroActive() (realDt in real seconds).
    void IntroFrame(float realDt, float gameTime);
    bool GetEnabled() const { return m_enabled; }

    //! Called every simulation frame (rTime = game seconds since the last frame).
    void Frame(float rTime, float gameTime);

private:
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
    void PlaceCamera(Math::Vector look, float dist, float minPitch, float az, float azAhead,
                     float dtReal, bool snap);

    struct Key
    {
        Math::Vector look;
        float dist, pitch, az;
    };
    float m_introLen = 15.0f;     // real seconds (env COLOBOT_AUTOCAM_INTRO)
    int m_introState = 0;         // 0 none/done, 1 armed, 2 flying
    float m_introT = 0.0f;
    std::vector<Key> m_keys;

    bool m_enabled = false;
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

    // stats since the last ACCAM line
    int m_combatSeen = 0, m_combatTotal = 0;
    // frame rate since the last ACCAM line (log only: the simulation step is speed x frame time)
    int m_frames = 0;
    float m_framesReal = 0.0f;
    float m_framesT0 = 0.0f;
};
