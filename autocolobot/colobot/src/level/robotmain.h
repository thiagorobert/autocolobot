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

/**
 * \file level/robotmain.h
 * \brief CRobotMain - main class of Colobot game engine
 */

#pragma once

#include "app/pausemanager.h"

#include "common/error.h"
#include "common/event.h"
#include "common/singleton.h"

#include "graphics/engine/camera.h"
#include "graphics/engine/particle.h"

#include "level/build_type.h"
#include "level/level_category.h"
#include "level/mainmovie.h"
#include "level/research_type.h"

#include "object/drive_type.h"
#include "object/mission_type.h"
#include "object/object_type.h"
#include "object/tool_type.h"

#include <deque>
#include <set>
#include <stdexcept>

enum Phase
{
    PHASE_WELCOME1,
    PHASE_WELCOME2,
    PHASE_WELCOME3,
    PHASE_PLAYER_SELECT,
    PHASE_APPERANCE,
    PHASE_MAIN_MENU,
    PHASE_LEVEL_LIST,
    PHASE_SIMUL,
    PHASE_SETUPd,
    PHASE_SETUPg,
    PHASE_SETUPp,
    PHASE_SETUPc,
    PHASE_SETUPs,
    PHASE_SETUPds,
    PHASE_SETUPgs,
    PHASE_SETUPps,
    PHASE_SETUPcs,
    PHASE_SETUPss,
    PHASE_WRITEs,
    PHASE_READ,
    PHASE_READs,
    PHASE_WIN,
    PHASE_LOST,
    PHASE_QUIT_SCREEN,
    PHASE_SATCOM,
};
std::string PhaseToString(Phase phase);
bool IsInSimulationConfigPhase(Phase phase);
bool IsPhaseWithWorld(Phase phase);
bool IsMainMenuPhase(Phase phase);


class CEventQueue;
class CSoundInterface;
class CLevelParserLine;
class CInput;
class CObjectManager;
class CSceneEndCondition;
class CAudioChangeCondition;
class CScoreboard;
class CPlayerProfile;
class CSettings;
class COldObject;
class CPauseManager;
struct ActivePause;

namespace Gfx
{
class CEngine;
class CLightManager;
class CWater;
class CCloud;
class CLightning;
class CPlanet;
class CTerrain;
class CModelManager;
}

namespace Ui
{
class CMainUserInterface;
class CMainShort;
class CMainMap;
class CInterface;
class CDisplayText;
class CDisplayInfo;
class CDebugMenu;
}

struct NewScriptName
{
    ObjectType  type = OBJECT_NULL;
    std::string name = "";

    NewScriptName(ObjectType type, const std::string& name) : type(type), name(name) {}
};


const int MAXSHOWLIMIT      = 5;
const int MAXSHOWPARTI      = 200;
const float SHOWLIMITTIME   = 20.0f;

const int MAXSCENE = 999;

struct ShowLimit
{
    bool            used = false;
    Math::Vector    pos;
    float           radius = 0.0f;
    int             total = 0;
    int             parti[MAXSHOWPARTI] = {};
    CObject*        link = nullptr;
    float           duration = 0.0f;
    float           time = 0.0f;
};

struct MinMax
{
    int min = -1;
    int max = -1;
};

struct Viewpoint
{
    Math::Vector    eye{};
    Math::Vector    look{};
    int             button = 13; // 13 is the camera button
};

const int SATCOM_HUSTON     = 0;
const int SATCOM_SAT        = 1;
const int SATCOM_OBJECT     = 2;
const int SATCOM_LOADING    = 3;
const int SATCOM_PROG       = 4;
const int SATCOM_SOLUCE     = 5;
const int SATCOM_MAX        = 6;

/**
 * \brief Main class managing the game world
 *
 * This is the main class of the whole game engine. It's main job is to manage main parts of the gameplay,
 * like loading levels and checking for win conditions, but it's also a place where all things that don't fit
 * elsewhere have landed.
 *
 * \todo In the future, it would be nice to refactor this class to remove as much unrelated stuff as possible
 *
 * \nosubgrouping
 */
class CAutoCam;
class CDuelCam;

class CRobotMain : public CSingleton<CRobotMain>
{
public:
    CRobotMain();
    virtual ~CRobotMain();

    Gfx::CCamera* GetCamera();
    Gfx::CTerrain* GetTerrain();
    Ui::CInterface* GetInterface();
    Ui::CDisplayText* GetDisplayText();
    CPauseManager* GetPauseManager();

    /**
     * \name Phase management
     */
    //@{
    void        ChangePhase(Phase phase);
    bool        ProcessEvent(Event &event);
    Phase       GetPhase();
    //@}

    //! Load the scene for apperance customization
    void        ScenePerso();

    void        SetMovieLock(bool lock);
    bool        GetMovieLock();
    bool        GetInfoLock();
    void        SetSatComLock(bool lock);
    bool        GetSatComLock();
    void        SetEditLock(bool lock, bool edit);
    bool        GetEditLock();
    void        SetEditFull(bool full);
    bool        GetEditFull();
    void        SetFriendAim(bool friendAim);
    bool        GetFriendAim();

    //! \name Simulation speed management
    //@{
    void        SetSpeed(float speed);
    float       GetSpeed();
    //@}

    //! \brief Create the shortcuts at the top of the screen, if they should be visible
    //! \see CMainShort::CreateShortcuts
    bool        CreateShortcuts();
    //! \brief Update the shortcuts at the top of the screen
    //! \see CMainShort::UpdateShortcuts
    void        UpdateShortcuts();
    //! Find the astronaut (::OBJECT_HUMAN) object
    CObject*    SearchHuman();
    /**
     * \brief Select an object
     * \param obj Object to select
     * \param displayError If true and the object is currently in error state, automatically display the error message
     *
     * \note This function automatically adds objects to selection history (see PushToSelectionHistory())
     */
    bool        SelectObject(CObject* obj, bool displayError=true);
    //! Return the object that was selected at the start of the scene
    CObject*    GetSelectObject();
    //! Deselect currently selected object
    //! \return Object that was deselected
    CObject*    DeselectAll();

    void        ResetObject();
    void        UpdateAudio(bool frame);
    void        SetMissionResultFromScript(Error result, float delay);
    Error       CheckEndMission(bool frame);
    Error       ProcessEndMissionTake();
    Error       ProcessEndMissionTakeForGroup(std::vector<CSceneEndCondition*>& endTakes);
    const std::map<std::string, MinMax>& GetObligatoryTokenList();
    void        UpdateMap();
    bool        GetShowMap();

    MainMovieType GetMainMovie();

    void        FlushDisplayInfo();
    void        StartDisplayInfo(int index, bool movie);
    void        StartDisplayInfo(const std::string& filename, int index);
    void        StopDisplayInfo();
    char*       GetDisplayInfoName(int index);

    void        StartSuspend();
    void        StopSuspend();

    float       GetGameTime();

    const std::string& GetScriptName();
    const std::string& GetScriptFile();
    bool        GetTrainerPilot();
    bool        GetFixScene();
    bool        GetShowSoluce();
    bool        GetSceneSoluce();
    bool        GetShowAll();
    bool        GetRadar();
    MissionType GetMissionType();

    int         GetGamerFace();
    int         GetGamerGlasses();
    bool        GetGamerOnlyHead();
    float       GetPersoAngle();

    void        SetLevel(LevelCategory cat, int chap, int rank);
    LevelCategory GetLevelCategory();
    int         GetLevelChap();
    int         GetLevelRank();
    std::string GetCustomLevelDir();
    void        SetReadScene(std::string path);
    void        UpdateChapterPassed();

    void        StartMusic();
    void        UpdatePause(PauseType pause);
    void        UpdatePauseMusic(PauseMusic music);
    void        ClearInterface();
    void        ChangeColor();

    bool        FreeSpace(Math::Vector &center, float minRadius, float maxRadius, float space, CObject *exclu);
    bool        FlatFreeSpace(Math::Vector &center, float minFlat, float minRadius, float maxRadius, float space, CObject *exclu);
    //! \name In-world indicators
    //@{
    float       GetFlatZoneRadius(Math::Vector center, float maxRadius, CObject *exclu);
    void        HideDropZone(CObject* metal);
    void        ShowDropZone(CObject* metal, CObject* transporter);
    void        FlushShowLimit(int i);
    void        SetShowLimit(int i, Gfx::ParticleType parti, CObject *obj, Math::Vector pos,
                             float radius, float duration=SHOWLIMITTIME);
    void        StartShowLimit();
    void        FrameShowLimit(float rTime);
    //@}

    void        SaveAllScript();
    void        SaveOneScript(CObject *obj);
    bool        SaveFileStack(CObject *obj, FILE *file, int objRank);
    bool        ReadFileStack(CObject *obj, FILE *file, int objRank);

    //! Return list of scripts to load to robot created in BotFactory
    //! Autocolobot look: a team's colour as the level sets it (VehicleColor team=N), grey if it sets none. Draw-only.
    Gfx::Color AcTeamColor(int team) const
    {
        auto it = m_colorNewBot.find(team);
        return it != m_colorNewBot.end() ? it->second : Gfx::Color(0.5f, 0.5f, 0.5f, 1.0f);
    }
    std::vector<std::string> GetNewScriptNames(ObjectType type);

    //! Return the scoreboard manager
    //! Note: this may return nullptr if the scoreboard is not enabled!
    CScoreboard* GetScoreboard();

    void        SelectPlayer(std::string playerName);
    CPlayerProfile* GetPlayerProfile();

    /**
     * \name Saved game read/write
     */
    //@{
    bool        IOIsBusy();
    bool        IOWriteScene(std::string filename, std::string filecbot, std::string filescreenshot, const std::string& info, bool emergencySave = false);
    void        IOWriteSceneFinished();
    CObject*    IOReadScene(std::string filename, std::string filecbot);
    void        IOWriteObject(CLevelParserLine *line, CObject* obj, const std::string& programDir, int objRank);
    CObject*    IOReadObject(CLevelParserLine *line, const std::string& programDir, const std::string& objCounterText, float objectProgress, int objRank = -1);
    //@}

    int         CreateSpot(Math::Vector pos, Gfx::Color color);

    //! Find the currently selected object
    CObject*    GetSelect();

    void        DisplayError(Error err, CObject* pObj, float time=10.0f);
    void        DisplayError(Error err, Math::Vector goal, float height=15.0f, float dist=60.0f, float time=10.0f);

    void        UpdateCustomLevelList();
    std::string GetCustomLevelName(int id);
    const std::vector<std::string>& GetCustomLevelList();

    //! Returns true if the game is on the loading screen
    bool        IsLoading();

    void        StartMissionTimer();

    /**
     * \name Autosave management
     */
    //@{
    void        SetAutosave(bool enable);
    bool        GetAutosave();
    void        SetAutosaveInterval(int interval);
    int         GetAutosaveInterval();
    void        SetAutosaveSlots(int slots);
    int         GetAutosaveSlots();
    //@}

    //! Enable mode where completing mission closes the game
    void        SetExitAfterMission(bool exit);

    //! Returns true if player can interact with things manually
    bool        CanPlayerInteract();

    /**
     * \name Team definition management
     */
    //@{
    //! Returns team name for the given team id
    const std::string& GetTeamName(int id);

    //! Returns true if team-specific colored texture is available
    bool        IsTeamColorDefined(int id);
    //@}

    /**
     * \name EnableBuild/EnableResearch/DoneResearch
     * Management of enabled buildings, enabled researches, and completed researches
     */
    //@{
    /**
     * \brief Get enabled buildings
     * \return Bitmask of BuildType values
     */
    int         GetEnableBuild();
    /**
     * \brief Set enabled buildings
     * \param enableBuild Bitmask of BuildType values
     */
    void        SetEnableBuild(int enableBuild);

    /**
     * \brief Get enabled researches
     * \return Bitmask of ResearchType values
     */
    int         GetEnableResearch();
    /**
     * \brief Set enabled researches
     * \param enableResearch Bitmask of ResearchType values
     */
    void        SetEnableResearch(int enableResearch);
    /**
     * \brief Get done researches
     * \param team Team to get researches for
     * \return Bitmask of ResearchType values
     */
    int         GetDoneResearch(int team = 0);
    /**
     * \brief Set done researches
     * \param doneResearch Bitmask of ResearchType values
     * \param team Team to set researches for
     */
    void        SetDoneResearch(int doneResearch, int team = 0);

    //! \brief Check if the given building is enabled
    bool        IsBuildingEnabled(BuildType type);
    //! \brief Check if the given building is enabled
    bool        IsBuildingEnabled(ObjectType type);
    //! \brief Check if the given research is enabled
    bool        IsResearchEnabled(ResearchType type);
    //! \brief Check if the given research is done
    bool        IsResearchDone(ResearchType type, int team);
    //! \brief Mark given research as done
    void        MarkResearchDone(ResearchType type, int team);

    /**
     * \brief Check if all requirements to build this object are met (EnableBuild + DoneResearch)
     * \return true if the building can be built, false otherwise
     * \see CanBuildError() for a version which returns a specific reason for the build being denied
     */
    inline bool CanBuild(ObjectType type, int team)
    {
        return CanBuildError(type, team) == ERR_OK;
    }
    /**
     * \brief Check if all requirements to build this object are met (EnableBuild + DoneResearch)
     * \return One of Error values - ::ERR_OK if the building can be built, ::ERR_BUILD_DISABLED or ::ERR_BUILD_RESEARCH otherwise
     * \see CanBuild() for a version which returns a boolean
     */
    Error       CanBuildError(ObjectType type, int team);

    /**
     * \brief Check if all requirements to build this object in BotFactory are met (DoneResearch)
     * \return true if the robot can be built, false otherwise
     * \see CanFactoryError() for a version which returns a specific reason for the build being denied
     */
    inline bool CanFactory(ObjectType type, int team)
    {
        return CanFactoryError(type, team) == ERR_OK;
    }
    /**
     * \brief Check if all requirements to build this object in BotFactory are met (DoneResearch)
     * \return One of Error values - ::ERR_OK if the robot can be built, ::ERR_BUILD_DISABLED or ::ERR_BUILD_RESEARCH otherwise
     * \see CanFactory() for a version which returns a boolean
     */
    Error       CanFactoryError(ObjectType type, int team);
    //@}

    void        RemoveFromSelectionHistory(CObject* object);

    //! Returns global magnifyDamage setting
    float       GetGlobalMagnifyDamage();

    void        StartDetectEffect(COldObject* object, CObject* target);

    //! Enable crash sphere debug rendering
    void SetDebugCrashSpheres(bool draw);
    //! Check if crash sphere debug rendering is enabled
    bool GetDebugCrashSpheres();

    //! Returns a set of all team IDs in the current level
    std::set<int> GetAllTeams();
    //! Returns a set of all team IDs in the current level that are still active
    std::set<int> GetAllActiveTeams();

    void        SetCodeBattleSpectatorMode(bool mode);
    void        ToggleAutocolobot();
    void        LogAutocolobotStatus();  // Autocolobot: excitement-metrics status line
    void        LogAcGun();  // Autocolobot: ACGUN shot/hit counters (log only)
    // Autocolobot: wrecks (2026-12-09, code battle). A bot destroyed by fire (every gun) burns, then stays as a
    // Wreck for good (stock). Scene line "WreckDecay delay=<game-s>" makes such wrecks vanish that long after
    // they form; 0 / no line = stock. ACWRECK log lines either way.
    void        AcWreckCreated(CObject* wreck, ObjectType was);  //!< CPyro::BurnTerminate: log + schedule decay
    void        AcWreckFrame();                                  //!< removes the wrecks whose decay time has come
    //! Autocolobot: true while the autocam intro flyover runs (CBOT introactive())
    bool        AcIntroActive();
    // Autocolobot: manual control of a unit with Tab while the autocam runs (2026-12-08; robotmain.cpp
    // "Manual control"). Original: Tab selects, but a running program blocks driving and firing.
    bool        AcManualKey(const Event& event);     //!< key-down hook; true = key consumed
    void        AcManualMouse();                     //!< left click (selects, or fires in the gun sight)
    void        AcManualFrame();                     //!< per simulation frame
    void        AcTakeControl(CObject* obj, const char* why);
    void        AcHandBack(int id, const char* reason);
    void        AcReturnToAuto(const char* reason);
    void        AcTestKeysFrame();                   //!< env COLOBOT_TESTKEYS (headless tests)

protected:
    bool        EventFrame(const Event &event);
    bool        EventObject(const Event &event);
    void        InitEye();

    void        ShowSaveIndicator(bool show);

    void        CreateScene(bool soluce, bool fixScene, bool resetObject);
    void        ResetCreate();

    void        LevelLoadingError(const std::string& error, const std::runtime_error& exception, Phase exitPhase = PHASE_LEVEL_LIST);

    int         CreateLight(Math::Vector direction, Gfx::Color color);
    void        HiliteClear();
    void        HiliteObject(Math::Point pos);
    void        HiliteFrame(float rTime);
    void        CreateTooltip(Math::Point pos, const std::string& text);
    void        ClearTooltip();
public:
    // Autocolobot (web, a finger): tooltips shown only while a finger rests (robotmain.cpp, acweb_setting "tiphold", "tip")
    void        AcTip(bool show);
    bool        m_acTipHold = false, m_acTip = false;
protected:
    CObject*    DetectObject(Math::Point pos);
    void        ChangeCamera();
    void        AbortMovie();
    //! \brief Select an object, without deselecting the previous one
    void        SelectOneObject(CObject* obj, bool displayError=true);
    void        HelpObject();
    //! \brief Switch to previous object
    //! \see PopFromSelectionHistory()
    bool        DeselectObject();
    void        DeleteAllObjects();
    void        UpdateInfoText();
    void        StartDisplayVisit(EventType event);
    void        FrameVisit(float rTime);
    void        StopDisplayVisit();
    void        ExecuteCmd(const std::string& cmd);
    void        AcCheatListOpen();    // Autocolobot: the list of cheat codes (console: list, help)
    void        AcCheatListClose();
    bool        AcCheatListEvent(const Event& event);   // false = the event was the list's
    void        AcConsoleOpen(const std::string& text);
    void        UpdateSpeedLabel();

    void        AutosaveRotate();
    void        Autosave();
    void        QuickSave();
    void        QuickLoad();
    bool        DestroySelectedObject();
    void        PushToSelectionHistory(CObject* obj);
    CObject*    PopFromSelectionHistory();

    //! \name Code battle interface
    //@{
    void        CreateCodeBattleInterface();
    void        UpdateCodeBattleInterface();
    void        ApplyCodeBattleInterface();
    void        DestroyCodeBattleInterface();
    //@}

    void        UpdateDebugCrashSpheres();

    //! Adds element to the beginning of command history
    void        PushToCommandHistory(std::string cmd);
    //! Returns next/previous element from command history and updates index
    //@{
    std::string    GetNextFromCommandHistory();
    std::string    GetPreviousFromCommandHistory();
    //@}

/** Autocolobot hack - made these public. */
public:
    Gfx::CEngine*       m_engine = nullptr;
    std::unique_ptr<Gfx::CCamera> m_camera;
    std::unique_ptr<Ui::CMainShort> m_short;

protected:
    CApplication*       m_app = nullptr;
    CEventQueue*        m_eventQueue = nullptr;
    Gfx::CParticle*     m_particle = nullptr;
    Gfx::CWater*        m_water = nullptr;
    Gfx::CCloud*        m_cloud = nullptr;
    Gfx::CLightning*    m_lightning = nullptr;
    Gfx::CPlanet*       m_planet = nullptr;
    Gfx::COldModelManager* m_oldModelManager = nullptr;
    Gfx::CLightManager* m_lightMan = nullptr;
    CSoundInterface*    m_sound = nullptr;
    CInput*             m_input = nullptr;
    std::unique_ptr<CObjectManager> m_objMan;
    std::unique_ptr<CMainMovie> m_movie;
    std::unique_ptr<CPauseManager> m_pause;
    std::unique_ptr<Gfx::CModelManager> m_modelManager;
    std::unique_ptr<Gfx::CTerrain> m_terrain;
    std::unique_ptr<Ui::CMainUserInterface> m_ui;
    std::unique_ptr<Ui::CMainMap> m_map;
    std::unique_ptr<Ui::CInterface> m_interface;
    std::unique_ptr<Ui::CDisplayInfo> m_displayInfo;
    std::unique_ptr<Ui::CDisplayText> m_displayText;
    std::unique_ptr<Ui::CDebugMenu> m_debugMenu;
    std::unique_ptr<CSettings> m_settings;

    //! Progress of loaded player
    std::unique_ptr<CPlayerProfile> m_playerProfile;


    //! Time since level start, including pause and intro movie
    float           m_time = 0.0f;
    //! Playing time since level start
    float           m_gameTime = 0.0f;
    //! Playing time since level start, not dependent on simulation speed
    float           m_gameTimeAbsolute = 0.0f;

    LevelCategory   m_levelCategory;
    int             m_levelChap = 0;
    int             m_levelRank = 0;
    //! if set, loads this file instead of building from category/chap/rank
    std::string     m_levelFile = "";
    std::string     m_sceneReadPath;

    float           m_winDelay = 0.0f;
    float           m_lostDelay = 0.0f;
    bool            m_fixScene = false;        // scene fixed, no interraction
    CObject*        m_base = nullptr;        // OBJECT_BASE exists in mission
    CObject*        m_selectObject = nullptr;

    Phase           m_phase = PHASE_WELCOME1;
    ActivePause*    m_userPause = nullptr;
    ActivePause*    m_focusPause = nullptr;
    ActivePause*    m_freePhotoPause = nullptr;
    ActivePause*    m_autocamIntroPause = nullptr;   // Autocolobot: autocam intro freeze
    bool            m_cmdEdit = false;
    ActivePause*    m_cmdEditPause = nullptr;
    bool            m_acCheatList = false;           // Autocolobot: the list of cheat codes is open (console: list)
    ActivePause*    m_acCheatPause = nullptr;
    int             m_acCheatSel = 0;
    bool            m_cheatSelectInsect = false;
    bool            m_cheatShowSoluce = false;
    bool            m_cheatAllMission = false;
    bool            m_cheatRadar = false;
    bool            m_shortCut = false;
    std::string     m_audioTrack;
    bool            m_audioRepeat = false;
    std::string     m_satcomTrack;
    bool            m_satcomRepeat = false;
    std::string     m_editorTrack;
    bool            m_editorRepeat = false;
    int             m_movieInfoIndex = 0;

    CObject*        m_controller = nullptr;

    MissionType     m_missionType = MISSION_NORMAL;
    bool            m_immediatSatCom = false;  // SatCom immediately?
    bool            m_beginSatCom = false;     // messages SatCom poster?
    bool            m_lockedSatCom = false;    // SatCom locked?
    bool            m_movieLock = false;       // movie in progress?
    bool            m_satComLock = false;      // call of SatCom is possible?
    bool            m_editLock = false;        // edition in progress?
    bool            m_editFull = false;        // edition in full screen?
    bool            m_hilite = false;
    bool            m_cheatTrainerPilot = false;    // remote trainer?
    bool            m_cheatAutocolobot = false;    // Autocolobot mode.
    float           m_acNextStatusTime = 0.0f;     // Autocolobot: next ACSTATUS log (game time)
    int             m_acStatusCount = 0;           // Autocolobot: ACSTATUS lines written
    float           m_acWreckDecay = 0.0f;         // Autocolobot: scene WreckDecay delay (game-s; 0 = stock, wrecks stay)
    bool            m_acIntroLive = false;         // Autocolobot: scene "AutocamIntro live=1": the world runs during the intro
    int             m_webLevelDefer = 0;           // Autocolobot web: frames until a deferred level load (ChangePhase)
    ActivePause*    m_webLevelPause = nullptr;     // Autocolobot web: the pause held over a world while a level load is deferred
    bool            m_webLevelDeferred = false;    // Autocolobot web: this ChangePhase(PHASE_SIMUL) is the deferred one
    bool            m_acIntroLiveLogged = false;
    std::map<int, float> m_acWreckDue;             // Autocolobot: wreck id -> game time it vanishes
    int             m_acFrames = 0;                // Autocolobot: frames since the last ACSTATUS (log only)
    float           m_acFramesReal = 0.0f;         // Autocolobot: real seconds over those frames
    float           m_acFramesGame0 = 0.0f;        // Autocolobot: game time at the last ACSTATUS
    long long       m_acStatusReal0 = 0;           // Autocolobot: real (wall) time at the last ACSTATUS, ns
    long long       m_acStatusGame0 = 0;           // Autocolobot: exact game time (CApplication) at the last ACSTATUS, ns
    double          m_gameTimeCarry = 0.0;         // Autocolobot: m_gameTime's float rounding, carried (COLOBOT_CLOCK_CARRY)
    bool            m_acReseedPending = false;     // Autocolobot: a mission was created; its first step re-seeds rand()
    double          m_acGameTimeExact = 0.0;       // Autocolobot: the exact (double) sum of the steps since the level loaded, from
                                                   // the level's start time (ACSTATUS clk= = m_gameTime - this; log only)
    float           m_acGameTime0 = 0.0f;   // Autocolobot web: m_gameTime when the level finished loading (the save restores m_gameTime)
public:
    //! Autocolobot capture hooks: freeze the whole simulation now (on) or release it; freeze when the game time
    //! reaches t; pin the camera (eye, look-at in world units) or release it; the game time.
    void AcShotFreeze(bool on);
    void AcShotFreezeAt(float t) { m_acShotPauseAt = t; }
    void AcShotCamera(bool pin, Math::Vector eye, Math::Vector look);
    //! The view stays with the duel's director or the pinned camera (render only; before each camera update).
    void AcHoldView();
    float AcGameTime() const { return m_gameTime; }
    //! The free camera (web/accam.js): unpin with a glide back to the duel's director; the fights for its focus key
    void AcCameraHandBack();
    std::string AcFightsJson(Math::Vector from);
    bool AcShotFrozen() const { return m_acShotPause != nullptr; }
    //! Autocolobot web (COLOBOT_STAY=1, the duel page): the result is in, the world stays to be looked at.
    bool AcStayed() const { return m_acStayed; }
    //! Autocolobot "Auto" (round 33): ready-made programs play the level for the player. The spec is text:
    //! "@unit <ObjectType> <n>" (the n-th unit of that type the player has, in the order they were made), then that
    //! unit's CBOT program up to the next "@unit". A unit that does not exist yet gets its program when it appears.
    //! A head line "# select=<ObjectType>" (round 45) selects the first such unit the player has, once, at Auto's
    //! first step, as the player's key would (SelectObject); without the line the selection is not touched.
    //! Nothing of it reaches the profile or a save; a win after Auto drove is not recorded as passed (AcAutoWatched).
    bool AcAutoStart(const std::string& spec);
    //! Stops Auto's programs and takes them away again: the player has the controls back.
    void AcAutoStop();
    //! Autocolobot "Auto": may this unit lift off the ground? (false only for a unit that runs a program Auto handed
    //! out while the level's winged research is not done: the player's own up key is dead then)
    bool AcAutoMayFly(CObject* obj, bool report = true);
    //! 1 = Auto is driving, 2 = Auto drove at some time in this game of the level
    int AcAutoState() const { return (m_acAuto ? 1 : 0) | (m_acAutoUsed ? 2 : 0) | (m_acAuto && m_acAutoBattle ? 4 : 0); }   // (4: a code battle Auto started: it can only be watched)
    //! "missions101" while a level is played, "" otherwise
    std::string AcLevelName() const;
    //! A level won by Auto ("watched"): opens the next mission as a passed one does, without the tick
    bool AcAutoWatched(LevelCategory cat, int chap, int rank);
    //! The units and buildings of the two teams, with where each is on the screen (web/accam.js: follow a unit).
    std::string AcUnitsJson();
protected:
    std::unique_ptr<CAutoCam> m_autocam;          // Autocolobot: aerial follow-the-battle camera
    std::unique_ptr<CDuelCam> m_duelcam;          // Autocolobot: the duel's camera director (COLOBOT_AUTOCAM=duel)
    // Autocolobot capture hooks (render only; web exports acweb_freeze_at / acweb_freeze / acweb_camera, see robotmain.cpp)
    ActivePause*    m_acShotPause = nullptr;       // the capture freeze
    bool            AcStay(bool win);              // true: stayed (the caller skips the phase change)
    bool            m_acStayed = false;
    struct AcAutoRule { ObjectType type; int nth; std::string source; int id; bool failed; bool again = false; };   // (again: its unit is gone, the next free one of the type takes the program)
    std::vector<AcAutoRule> m_acAutoRules;
    bool            m_acAuto = false;
    bool            m_acAutoUsed = false;
    int             m_acAutoSteps = 0;             // simulation steps since the level started (capped)
    float           m_acAutoLimit = 0.0f;          // COLOBOT_AUTO_LIMIT: game-s after which the runner gives up (0 = none)
    bool            m_acAutoRunner = false;        // COLOBOT_AUTO=<spec file>: the headless solve-and-check runner
    std::set<std::string> m_acAutoWatched;
    bool            m_acAutoWatchedRead = false;
    void            AcAutoFrame();
    std::map<int, float> m_acAutoAir;              // runner check: since when a unit that may not fly has been off the ground
    std::set<int>   m_acAutoRefused;               // units whose Auto program asked to fly and was refused (logged once each)
    ObjectType      m_acAutoSelect = OBJECT_NULL;  // the head's "# select=<type>": the unit Auto selects at its first step (once)
    int             m_acAutoTeam = 0;              // Auto hands programs to this team's units only (the selected unit's team)
    bool            m_acAutoBattle = false;        // Auto pressed this code battle's Start (once): no Stop Auto after that
    void            AcAutoResult(const char* result);
    ActivePause*    m_acStayPause = nullptr;
    float           m_acShotPauseAt = -1.0f;       // freeze when the game time reaches this (< 0 = no)
    bool            m_acCamPinned = false;
    Math::Vector    m_acCamEye, m_acCamLook;
    // Autocolobot: manual control (Tab) state
    std::map<int, int> m_acTaken;                   // unit id -> index of the program its AI was running
    const char*     m_acSelPending = nullptr;       // a human selection key/click this frame (reason)
    int             m_acLastSelId = -2;             // selection seen by the last frame (log only)
    bool            m_acHudShown = false;           // the HUD was turned on for manual control
    float           m_acNoUnitReal = 0.0f;          // real s in manual mode with no unit selected
    float           m_acNextCtlLog = 0.0f;          // next ACCTL state line (game time)
    struct AcTestKey { float t; bool down; bool virt; unsigned int key; std::string name; };
    std::vector<AcTestKey> m_acTestKeys;            // env COLOBOT_TESTKEYS, sorted by time
    std::size_t     m_acTestNext = 0;
    float           m_acTestT0 = -1.0f;             // game time of the first frame (keys are relative)
    bool            m_cheatExpectator = false;    // Expectator mode.
    bool            m_friendAim = false;
    bool            m_resetCreate = false;
    bool            m_mapShow = false;
    bool            m_mapImage = false;
    char            m_mapFilename[100] = {};

    ActivePause*    m_suspend = nullptr;

    Math::Point     m_tooltipPos;
    std::string     m_tooltipName;
    float           m_tooltipTime = 0.0f;

    char            m_infoFilename[SATCOM_MAX][100] = {}; // names of text files
    CObject*        m_infoObject = nullptr;
    int             m_infoUsed = 0;
    ActivePause*    m_satcomMoviePause = nullptr;

    std::string     m_scriptName = "";
    std::string     m_scriptFile = "";
    std::string     m_endingWin = "";
    std::string     m_endingLost = "";
    bool            m_winTerminate = false;

    float           m_globalMagnifyDamage = 0.0f;

    bool            m_exitAfterMission = false;

    bool            m_codeBattleInit = false;
    bool            m_codeBattleStarted = false;
    //! Code battle spectator mode, hides object UI, changes camera to CAM_TYPE_PLANE and allows for switching to free camera by clicking outside of any object
    bool            m_codeBattleSpectator = true;

    std::map<int, std::string> m_teamNames;

    std::vector<NewScriptName> m_newScriptName;

    EventType       m_visitLast = EVENT_NULL;
    CObject*        m_visitObject = nullptr;
    CObject*        m_visitArrow = nullptr;
    float           m_visitTime = 0.0f;
    float           m_visitParticle = 0.0f;
    Math::Vector    m_visitPos;
    Math::Vector    m_visitPosArrow;
    ActivePause*    m_visitPause = nullptr;

    std::vector<std::unique_ptr<CSceneEndCondition>> m_endTake;
    //! If true, the mission ends immediately after completing the requirements without requiring SpaceShip takeoff
    bool            m_endTakeImmediat = false;
    long            m_endTakeResearch = 0;
    float           m_endTakeTimeout = -1.0f;
    bool            m_endTakeTeamImmediateWin = false;
    float           m_endTakeWinDelay = 0.0f;
    float           m_endTakeLostDelay = 0.0f;
    //! Set to true for teams that have already finished
    std::map<int, bool> m_teamFinished;

    std::vector<std::unique_ptr<CAudioChangeCondition>> m_audioChange;

    //! The scoreboard
    //! If the scoreboard is not enabled for this level, this will be null
    std::unique_ptr<CScoreboard> m_scoreboard;

    std::map<std::string, MinMax> m_obligatoryTokens;

    //! Enabled buildings
    int             m_build = 0;
    //! Available researches
    long            m_researchEnable = 0;
    //! Done researches for each team
    std::map<int, int>  m_researchDone;

    Error           m_missionResult = ERR_OK;
    //! true if m_missionResult has been set by LevelController script, this disables normal EndMissionTake processing
    bool            m_missionResultFromScript = false;

    ShowLimit       m_showLimit[MAXSHOWLIMIT];

    std::map<int, Gfx::Color> m_colorNewBot;
    Gfx::Color      m_colorNewAlien;
    Gfx::Color      m_colorNewGreen;
    Gfx::Color      m_colorNewWater;
    float           m_colorShiftWater = 0.0f;

    bool            m_missionTimerEnabled = false;
    bool            m_missionTimerStarted = false;
    float           m_missionTimer = 0.0f;

    bool            m_autosave = false;
    int             m_autosaveInterval = 0;
    int             m_autosaveSlots = 0;
    float           m_autosaveLast = 0.0f;

    int             m_shotSaving = 0;

    std::deque<CObject*> m_selectionHistory;
    bool            m_debugCrashSpheres;

    //! Cheat console command history
    std::deque<std::string> m_commandHistory;
    //! Index of currently selected element in command history
    int             m_commandHistoryIndex;

    //! Vector of available viewpoints
    std::vector<Viewpoint> m_viewpoints;

    // Autocolobot - used to control how often 'tab' gets auto
    int autocolobot_hack_n;
};
