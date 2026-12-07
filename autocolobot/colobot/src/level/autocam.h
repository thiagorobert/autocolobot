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
    void SetEnabled(bool enabled);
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
    void ApplyDrawDistance();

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
    Math::Vector m_azimuth;       // horizontal unit vector from look-at towards the eye
    float m_pitch = 0.0f;         // current pitch below horizontal (rad)

    // last applied camera (for the in-view statistics)
    Math::Vector m_eye;
    Math::Vector m_lookApplied;
    bool m_applied = false;
    int m_cuts = 0;

    // stats since the last ACCAM line
    int m_combatSeen = 0, m_combatTotal = 0;
};
