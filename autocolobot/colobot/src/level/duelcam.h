/*
 * Autocolobot: the duel's camera director (the code battle: two teams of bots, both scripted).
 *
 * Render only: it reads object positions and shields and writes the script camera; nothing in the
 * simulation depends on it. Enabled with COLOBOT_AUTOCAM=duel when autocolobot mode starts.
 * See duelcam.cpp for the shots and the cut rules.
 */

#pragma once

#include "math/vector.h"

#include <map>
#include <vector>

class CObject;

class CDuelCam
{
public:
    CDuelCam();

    //! Forget everything (new level).
    void Reset();
    void SetEnabled(bool enabled);
    bool GetEnabled() const { return m_enabled; }
    //! The director has put a shot on the screen and holds the view (render only; see CRobotMain::EventFrame).
    bool OwnsView() const { return m_enabled && m_applied && m_shot != SH_NONE; }
    //! Called every simulation step (rTime = game seconds of the step).
    void Frame(float rTime, float gameTime);
    //! The free camera hands the view back (web/accam.js): glide from that view to the current shot, no snap.
    void GlideFrom(const Math::Vector& eye, const Math::Vector& look);
    //! The battle is decided and the world stays (web, COLOBOT_STAY): from now on slow orbits around the winning
    //! team's units, one after the other (the first glides from the current view).
    void Finale(int team);
    //! The fights for the free camera's "focus" key, nearest to \a from first: x, y, z (the middle of a pair of
    //! enemies in range of each other), their distance apart, heat. Without a fight: the director's best subject.
    struct Fight { Math::Vector pos; float size; float heat; };
    std::vector<Fight> Fights(const Math::Vector& from) const;

private:
    enum Shot { SH_NONE = 0, SH_ESTABLISH, SH_BASE, SH_CHASE, SH_DUEL, SH_AFTERMATH, SH_FINALE };
    static const char* ShotName(int s);

    struct Unit
    {
        int team = 0;
        int kind = 0;            // 0 ground shooter, 1 winged shooter, 2 grabber, 3 building
        Math::Vector pos;
        Math::Vector vel;        // low-passed, world units per game-s
        float shield = 1.0f;
        float heat = 0.0f;       // recent hits taken (decays)
        int enemy = -1;          // nearest enemy object
        float enemyDist = 1e9f;
        float score = 0.0f;
    };

    void Sample(float gameTime, float dt);
    int BestSubject(float* score) const;
    void StartShot(int shot, int subj, const char* why, float gameTime);
    void Choose(float gameTime);
    //! The shot's wanted framing right now; false if its subject is gone.
    bool Wanted(Math::Vector& eye, Math::Vector& look, float realAge);
    void Apply(float dtReal, bool snap);
    //! True if a building stands between the eye and the subject (or the eye is inside one).
    bool Blocked(const Math::Vector& eye, const Math::Vector& subj) const;
    //! The "behind the subject" direction \a back swung around it until no building blocks the view.
    Math::Vector ClearBack(const Math::Vector& subj, const Math::Vector& back, float dist, float lateral, float height);

    bool m_enabled = false;
    bool m_finale = false;
    float m_glideUntil = 0.0f;    // real clock: until then a new shot does not cut (the hand-back glide goes on)
    int m_finaleTeam = 0;
    std::map<int, Unit> m_units;
    float m_nextSample = 0.0f;
    float m_lastSample = 0.0f;
    float m_realClock = 0.0f;

    int m_shot = SH_NONE;
    int m_subj = -1;
    int m_opp = -1;
    float m_side = 1.0f;          // which shoulder
    float m_swing = 0.0f;         // the camera swung this far around the subject to see past a building
    float m_shotReal0 = 0.0f;
    float m_calmReal = 0.0f;      // real s the duel's subject has had no enemy near
    Math::Vector m_oppPos;        // last known opponent position
    Math::Vector m_subjPos;
    int m_baseTeam = 2;           // next base shot's team
    int m_cuts = 0;
    bool m_snap = false;

    // wanted (raw) and shown framing
    Math::Vector m_wEye, m_wLook;                       // wanted
    Math::Vector m_eye, m_look, m_eyeVel, m_lookVel;    // shown (before the lift)
    float m_lift = 0.0f;                                // eye lift for a clear line of sight
    bool m_applied = false;
};
