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

#include "app/app.h"

#include "app/controller.h"
#include "app/input.h"
#include "app/pathman.h"

#include "common/config_file.h"
#include "common/image.h"
#include "common/key.h"
#include "common/logger.h"
#include "common/make_unique.h"
#include "common/profiler.h"
#include "common/stringutils.h"
#include "common/version.h"

#include "common/resources/resourcemanager.h"

#include "common/system/system.h"

#include "common/thread/thread.h"

#include "graphics/core/nulldevice.h"

#include "graphics/opengl/glutil.h"

#include "level/robotmain.h"

#include "object/object_manager.h"

#include "sound/sound.h"
#ifdef __EMSCRIPTEN__
    #include "sound/websound/websound.h"   // Autocolobot: the web build's sound backend (Web Audio)
#endif
#ifdef OPENAL_SOUND
    #include "sound/oalsound/alsound.h"
#endif

#include <boost/tokenizer.hpp>

#include <SDL.h>
#include <SDL_image.h>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#include <emscripten/eventloop.h>
#endif

#include <stdlib.h>
#include <chrono>
#include <cmath>
#include <random>
#include <thread>
#include <libintl.h>
#include <getopt.h>
#include <localename.h>

char CApplication::m_languageLocale[] = { 0 };


//! Interval of timer called to update joystick state
const int JOYSTICK_TIMER_INTERVAL = 1000/30;

//! Function called by the timer
Uint32 JoystickTimerCallback(Uint32 interval, void *);


/**
 * \struct ApplicationPrivate
 * \brief Private data of CApplication class
 *
 * Contains SDL-specific variables that should not be visible outside application module.
 */
struct ApplicationPrivate
{
    //! Main game window
    SDL_Window *window;
    //! Main game OpenGL context
    SDL_GLContext glcontext;
    //! Currently handled event
    SDL_Event currentEvent;
    //! Mouse motion event to be handled
    SDL_Event lastMouseMotionEvent;
    //! Joystick
    SDL_Joystick *joystick;
    //! Id of joystick timer
    SDL_TimerID joystickTimer;
    //! Haptic subsystem for the joystick
    SDL_Haptic *haptic;

    ApplicationPrivate()
    {
        SDL_memset(&currentEvent, 0, sizeof(SDL_Event));
        SDL_memset(&lastMouseMotionEvent, 0, sizeof(SDL_Event));
        window = nullptr;
        glcontext = nullptr;
        joystick = nullptr;
        joystickTimer = 0;
        haptic = nullptr;
    }
};



CApplication::CApplication(CSystemUtils* systemUtils)
    : m_systemUtils(systemUtils),
      m_private(MakeUnique<ApplicationPrivate>()),
      m_configFile(MakeUnique<CConfigFile>()),
      m_input(MakeUnique<CInput>()),
      m_pathManager(MakeUnique<CPathManager>(systemUtils))
{
    m_exitCode      = 0;
    m_active        = false;
    m_debugModes    = 0;

    m_windowTitle = "Colobot: Gold Edition";

    m_simulationSuspended = false;

    m_simulationSpeed = 1.0f;

    m_realAbsTimeBase = 0LL;
    m_realAbsTime = 0LL;
    m_realRelTime = 0LL;

    m_absTimeBase = 0LL;
    m_exactAbsTime = 0LL;
    m_exactRelTime = 0LL;

    m_absTime = 0.0f;
    m_relTime = 0.0f;

    m_baseTimeStamp = m_systemUtils->CreateTimeStamp();
    m_curTimeStamp = m_systemUtils->CreateTimeStamp();
    m_lastTimeStamp = m_systemUtils->CreateTimeStamp();

    m_manualFrameLast = m_systemUtils->CreateTimeStamp();
    m_manualFrameTime = m_systemUtils->CreateTimeStamp();


    m_joystickEnabled = false;

    m_mouseMode = MOUSE_SYSTEM;

    m_runSceneCategory = LevelCategory::Max;
    m_runSceneRank = 0;

    m_sceneTest = false;
    m_headless = false;
    m_resolutionOverride = false;
    m_forceWindowed = false;

    m_language = LANGUAGE_ENV;

    // Autocolobot: COLOBOT_AUTOCOLOBOT=1 (or --autocolobot) turns on autocolobot mode. Before
    // 2026-12-09 it was always on; the harness scripts (run_volcano.sh, auto.py, run_cb.sh) set it.
    if (const char* v = getenv("COLOBOT_AUTOCOLOBOT"))
        m_autocolobotMode = std::string(v) == "1";

    // Autocolobot: simulation substeps and fixed frame time (see UpdateSimulation, CreateUpdateEvent).
    // Original: neither (one update per frame, the clock's time).
    if (const char* v = getenv("COLOBOT_SUBSTEPS"))
        m_substeps = std::string(v) == "auto" ? 0 : std::max(1, atoi(v));
    if (const char* v = getenv("COLOBOT_SUBSTEPS_MAX"))
        m_substepsMax = std::max(1, atoi(v));
    if (const char* v = getenv("COLOBOT_SUBSTEP_TARGET"))
        m_substepTarget = std::max(0.001f, static_cast<float>(atof(v)));
    if (const char* v = getenv("COLOBOT_SUBSTEP_BUDGET_MS"))
        m_substepBudgetMs = std::max(0.0f, static_cast<float>(atof(v)));
    if (const char* v = getenv("COLOBOT_SUBSTEP_MAXSTEP"))
        m_substepMaxStep = std::max(0.0f, static_cast<float>(atof(v)));
    // COLOBOT_SEED: seed rand() (Math::Rand, CBOT rand()), for varied headless batches. With
    // COLOBOT_FIXED_FRAME and a fixed COLOBOT_SUBSTEPS a seeded game replays exactly (since 2026-12-09: the pyro
    // effects are processed in creation order, not heap-address order). Unset: seeded from OS entropy in
    // ResolveFixedStep. Original: never seeded.
    if (const char* v = getenv("COLOBOT_SEED"))
    {
        m_seed = static_cast<long long>(strtoul(v, nullptr, 10));
        srand(static_cast<unsigned>(m_seed));
        m_seedSource = "COLOBOT_SEED";
    }
    if (const char* v = getenv("COLOBOT_FIXED_FRAME"))   // seconds, or "1/<fps>"
    {
        std::string f = v;
        double sec = f.compare(0, 2, "1/") == 0 ? 1.0 / std::max(1.0, atof(f.c_str() + 2)) : atof(f.c_str());
        if (sec > 0.0) m_fixedFrameNs = static_cast<long long>(sec * 1e9 + 0.5);
    }
    // COLOBOT_FIXED_STEP=<game-s>: every simulation step is exactly that much game time (see CreateUpdateEvent),
    // so the game doesn't depend on the frame rate. 0 = off (the variable step). Unset: on at 0.0048828125 in
    // autocolobot mode, off in the stock game (ResolveFixedStep, once --autocolobot is parsed). Original: one step
    // per frame, of the frame's time.
    if (const char* v = getenv("COLOBOT_FIXED_STEP"))
    {
        if (*v != '\0')
        {
            m_fixedStepEnv = v;
            double sec = atof(v);
            if (sec > 0.0) m_fixedStepNs = static_cast<long long>(sec * 1e9 + 0.5);
        }
    }
    if (const char* v = getenv("COLOBOT_FIXED_STEP_MAX"))
        m_fixedStepMax = std::max(1, atoi(v));
    if (const char* v = getenv("COLOBOT_FIXED_STEP_BUDGET_MS"))
        m_fixedStepBudgetMs = std::max(0.0f, static_cast<float>(atof(v)));
    // COLOBOT_FIXED_STEP_BUDGET_SHARE (2026-12-21): the budget is at least this share of the frame's real time, so a
    // machine whose frames are slow because drawing is slow (a phone, a software renderer) still gets all its steps
    // and the game keeps its speed; only a machine too slow for the simulation itself runs in slow motion.
    if (const char* v = getenv("COLOBOT_FIXED_STEP_BUDGET_SHARE"))
        m_fixedStepBudgetShare = std::min(0.9f, std::max(0.0f, static_cast<float>(atof(v))));
    // COLOBOT_FRAME_CAP_MS (web): the longest real time one frame may stand for (see CreateUpdateEvent).
    if (const char* v = getenv("COLOBOT_FRAME_CAP_MS"))
        m_frameCapNs = static_cast<long long>(std::min(2000.0, std::max(20.0, atof(v))) * 1e6);
    // COLOBOT_MAX_FPS=<n> (native): at most n frames per real second, e.g. 60 to pace a headless game like a 60-Hz
    // display. Original: none (vsync only).
    if (const char* v = getenv("COLOBOT_MAX_FPS"))
        m_maxFps = std::max(0.0f, static_cast<float>(atof(v)));
    // COLOBOT_CLOCK_CARRY (2026-12-10): the game clock CBOT's abstime() reads (CRobotMain::m_gameTime, a float) carries
    // its float rounding from step to step, so it stays the exact sum of the steps (see CRobotMain::EventFrame). On by
    // default everywhere, autocolobot mode and the stock game alike: it changes only abstime()'s value. 0 = off, the
    // stock float sum. Original: the stock float sum.
    if (const char* v = getenv("COLOBOT_CLOCK_CARRY"))
    {
        if (*v != '\0')
        {
            m_clockCarryEnv = v;
            m_clockCarry = std::string(v) != "0";
        }
    }
}

// Autocolobot (2026-12-10): the fixed step's default and the entropy seed, once the arguments are parsed (--autocolobot).
void CApplication::ResolveFixedStep()
{
    // In autocolobot mode the fixed step is on by default, at 0.0048828125 (5/1024) game-s: phase e's native
    // baseline (v5-duo 10 W / 0 L, the same game at any frame rate). COLOBOT_FIXED_STEP=0 switches it off. Stock
    // game: off unless set.
    if (m_fixedStepEnv.empty() && m_autocolobotMode)
        m_fixedStepNs = static_cast<long long>(0.0048828125 * 1e9 + 0.5);   // as COLOBOT_FIXED_STEP=0.0048828125

    // An unseeded game takes its seed from OS entropy (2026-12-11; was the clock): std::random_device("/dev/urandom"),
    // the one token both standard libraries take for the OS's source - libstdc++ reads /dev/urandom (its default
    // would read the CPU's RDSEED/RDRAND on x86), Emscripten's libc++ calls getentropy(), i.e. crypto.getRandomValues().
    // Then the library's default source, then the clock. With the fixed step nothing else varies between runs (the
    // engine is deterministic since 2026-12-09, and rand() starts from the same seed when never seeded), so every
    // unseeded game would be the same game; the log names the seed, and COLOBOT_SEED=<it> replays the game. In
    // autocolobot mode the variable step (COLOBOT_FIXED_STEP=0) is seeded too (before 2026-12-11 it wasn't: frame-timing
    // jitter varied its games, and still does, so there a seed doesn't replay). The stock game on the variable step
    // stays unseeded, as stock. The seed is in [1, 2^31 - 1], which COLOBOT_SEED takes on every build.
    if (m_seed < 0 && (m_fixedStepNs > 0 || m_autocolobotMode))
    {
        unsigned long long r = 0;
        for (const char* token : {"/dev/urandom", "default"})
        {
            try
            {
                std::random_device rd(token);
                r = (static_cast<unsigned long long>(rd()) << 32) ^ rd();
                m_seedSource = "entropy";
                break;
            }
            catch (const std::exception& e)
            {
                GetLogger()->Warn("Random seed: std::random_device(\"%s\") failed (%s)\n", token, e.what());
            }
        }
        if (m_seedSource.empty())   // no entropy source: the clock, as before 2026-12-11
        {
            r = static_cast<unsigned long long>(std::chrono::system_clock::now().time_since_epoch().count());
            m_seedSource = "the clock";
        }
        m_seed = static_cast<long long>(1 + r % 2147483647ULL);
        srand(static_cast<unsigned>(m_seed));
    }
}

CApplication::~CApplication()
{
    m_systemUtils->DestroyTimeStamp(m_baseTimeStamp);
    m_systemUtils->DestroyTimeStamp(m_curTimeStamp);
    m_systemUtils->DestroyTimeStamp(m_lastTimeStamp);

    m_systemUtils->DestroyTimeStamp(m_manualFrameLast);
    m_systemUtils->DestroyTimeStamp(m_manualFrameTime);

    m_joystickEnabled = false;

    m_controller.reset();
    m_sound.reset();

    if (m_engine != nullptr)
    {
        m_engine->Destroy();

        m_engine.reset();
    }

    if (m_device != nullptr)
    {
        m_device->Destroy();

        m_device.reset();
    }

    if (m_private->joystick != nullptr)
    {
        SDL_JoystickClose(m_private->joystick);
        m_private->joystick = nullptr;
    }

    if (m_private->glcontext != nullptr)
    {
        SDL_GL_DeleteContext(m_private->glcontext);
        m_private->glcontext = nullptr;
    }

    if (m_private->window != nullptr)
    {
        SDL_DestroyWindow(m_private->window);
        m_private->window = nullptr;
    }

    IMG_Quit();

    if (SDL_WasInit(0))
        SDL_Quit();
}

CEventQueue* CApplication::GetEventQueue()
{
    return m_eventQueue.get();
}

CSoundInterface* CApplication::GetSound()
{
    return m_sound.get();
}

ParseArgsStatus CApplication::ParseArguments(int argc, char *argv[])
{
    enum OptionType
    {
        OPT_HELP = 1,
        OPT_DEBUG,
        OPT_RUNSCENE,
        OPT_SCENETEST,
        OPT_LOGLEVEL,
        OPT_LANGDIR,
        OPT_DATADIR,
        OPT_SAVEDIR,
        OPT_MOD,
        OPT_RESOLUTION,
        OPT_HEADLESS,
        OPT_DEVICE,
        OPT_OPENGL_VERSION,
        OPT_OPENGL_PROFILE,
        OPT_WINDOWED,  // Autocolobot: --windowed (original: none)
        OPT_AUTOCOLOBOT  // Autocolobot: --autocolobot (original: none)
    };

    option options[] =
    {
        { "help", no_argument, nullptr, OPT_HELP },
        { "debug", required_argument, nullptr, OPT_DEBUG },
        { "runscene", required_argument, nullptr, OPT_RUNSCENE },
        { "scenetest", no_argument, nullptr, OPT_SCENETEST },
        { "loglevel", required_argument, nullptr, OPT_LOGLEVEL },
        { "langdir", required_argument, nullptr, OPT_LANGDIR },
        { "datadir", required_argument, nullptr, OPT_DATADIR },
        { "savedir", required_argument, nullptr, OPT_SAVEDIR },
        { "mod", required_argument, nullptr, OPT_MOD },
        { "resolution", required_argument, nullptr, OPT_RESOLUTION },
        { "headless", no_argument, nullptr, OPT_HEADLESS },
        { "graphics", required_argument, nullptr, OPT_DEVICE },
        { "glversion", required_argument, nullptr, OPT_OPENGL_VERSION },
        { "glprofile", required_argument, nullptr, OPT_OPENGL_PROFILE },
        { "windowed", no_argument, nullptr, OPT_WINDOWED },
        { "autocolobot", no_argument, nullptr, OPT_AUTOCOLOBOT },
        { nullptr, 0, nullptr, 0}
    };

    opterr = 0;
    optind = 1;

    int c = 0;
    int index = -1;
    while ((c = getopt_long_only(argc, argv, "", options, &index)) != -1)
    {
        if (c == '?')
        {
            if (optopt == 0)
                GetLogger()->Error("Invalid argument: %s\n", argv[optind-1]);
            else
                GetLogger()->Error("Expected argument for option: %s\n", argv[optind-1]);

            m_exitCode = 1;
            return PARSE_ARGS_FAIL;
        }

        index = -1;

        switch (c)
        {
            case OPT_HELP:
            {
                GetLogger()->Message("\n");
                GetLogger()->Message("%s\n", COLOBOT_FULLNAME);
                GetLogger()->Message("\n");
                GetLogger()->Message("List of available options:\n");
                GetLogger()->Message("  -help               this help\n");
                GetLogger()->Message("  -debug modes        enable debug modes (more info printed in logs; see code for reference of modes)\n");
                GetLogger()->Message("  -runscene sceneNNN  run given scene on start\n");
                GetLogger()->Message("  -scenetest          win every mission right after it's loaded\n");
                GetLogger()->Message("  -loglevel level     set log level to level (one of: trace, debug, info, warn, error, none)\n");
                GetLogger()->Message("  -langdir path       set custom language directory path\n");
                GetLogger()->Message("  -datadir path       set custom data directory path\n");
                GetLogger()->Message("  -savedir path       set custom save directory path (must be writable)\n");
                GetLogger()->Message("  -mod path           load datadir mod from given path\n");
                GetLogger()->Message("  -resolution WxH     set resolution\n");
                GetLogger()->Message("  -headless           headless mode - disables graphics, sound and user interaction\n");
                GetLogger()->Message("  -windowed           run in a window, never fullscreen (Autocolobot)\n");
                GetLogger()->Message("  -autocolobot        autocolobot mode: -runscene loads the volcano save, levels play the autonomous battle (or COLOBOT_AUTOCOLOBOT=1)\n");
                GetLogger()->Message("  -graphics           changes graphics device (one of: default, auto, opengl, gl14, gl21, gl33\n");
                GetLogger()->Message("  -glversion          sets OpenGL context version to use (either default or version in format #.#)\n");
                GetLogger()->Message("  -glprofile          sets OpenGL context profile to use (one of: default, core, compatibility, opengles)\n");
                return PARSE_ARGS_HELP;
            }
            case OPT_DEBUG:
            {
                if (optarg == nullptr)
                {
                    m_debugModes = DEBUG_ALL;
                    GetLogger()->Info("All debug modes active\n");
                }
                else
                {
                    int debugModes;
                    if (! ParseDebugModes(optarg, debugModes))
                    {
                        return PARSE_ARGS_FAIL;
                    }

                    m_debugModes = debugModes;
                    GetLogger()->Info("Active debug modes: %s\n", optarg);
                }
                break;
            }
            case OPT_RUNSCENE:
            {
                std::string file = optarg;
                std::string cat = file.substr(0, file.size()-3);
                m_runSceneCategory = GetLevelCategoryFromDir(cat);
                m_runSceneRank = StrUtils::FromString<int>(file.substr(file.size()-3, 3));
                if(m_runSceneCategory != LevelCategory::Max)
                {
                    GetLogger()->Info("Running scene '%s%d' on start\n", cat.c_str(), m_runSceneRank);
                }
                else
                {
                    GetLogger()->Error("Requested to run scene from unknown category '%s'\n", cat.c_str());
                    return PARSE_ARGS_FAIL;
                }
                break;
            }
            case OPT_SCENETEST:
            {
                m_sceneTest = true;
                break;
            }
            case OPT_LOGLEVEL:
            {
                LogLevel logLevel;
                if (! CLogger::ParseLogLevel(optarg, logLevel))
                {
                    GetLogger()->Error("Invalid log level: '%s'\n", optarg);
                    return PARSE_ARGS_FAIL;
                }

                GetLogger()->Message("[*****] Log level changed to %s\n", optarg);
                GetLogger()->SetLogLevel(logLevel);
                break;
            }
            case OPT_DATADIR:
            {
                m_pathManager->SetDataPath(optarg);
                GetLogger()->Info("Using data dir: '%s'\n", optarg);
                break;
            }
            case OPT_LANGDIR:
            {
                m_pathManager->SetLangPath(optarg);
                GetLogger()->Info("Using language dir: '%s'\n", optarg);
                break;
            }
            case OPT_SAVEDIR:
            {
                m_pathManager->SetSavePath(optarg);
                GetLogger()->Info("Using save dir: '%s'\n", optarg);
                break;
            }
            case OPT_MOD:
            {
                m_pathManager->AddMod(optarg);
                break;
            }
            case OPT_RESOLUTION:
            {
                std::istringstream resolution(optarg);
                std::string w, h;
                std::getline(resolution, w, 'x');
                std::getline(resolution, h, 'x');

                m_deviceConfig.size.x = atoi(w.c_str());
                m_deviceConfig.size.y = atoi(h.c_str());
                m_resolutionOverride = true;
                break;
            }
            case OPT_HEADLESS:
            {
                m_headless = true;
                break;
            }
            case OPT_WINDOWED:
            {
                // Autocolobot: force a window (never change the display mode).
                m_forceWindowed = true;
                break;
            }
            case OPT_AUTOCOLOBOT:
            {
                m_autocolobotMode = true;
                break;
            }
            case OPT_DEVICE:
            {
                m_graphics = optarg;
                m_graphicsOverride = true;
                break;
            }
            case OPT_OPENGL_VERSION:
            {
                if (strcmp(optarg, "default") == 0)
                {
                    m_glMajor = -1;
                    m_glMinor = -1;
                    m_glVersionOverride = true;
                }
                else
                {
                    int major = 1, minor = 1;

                    int parsed = sscanf(optarg, "%d.%d", &major, &minor);

                    if (parsed < 2)
                    {
                        GetLogger()->Error("Invalid OpenGL version: %s\n", optarg);
                        return PARSE_ARGS_FAIL;
                    }

                    m_glMajor = major;
                    m_glMinor = minor;
                    m_glVersionOverride = true;
                }
                break;
            }
            case OPT_OPENGL_PROFILE:
            {
                if (strcmp(optarg, "default") == 0)
                {
                    m_glProfile = 0;
                    m_glProfileOverride = true;
                }
                else if (strcmp(optarg, "core") == 0)
                {
                    m_glProfile = SDL_GL_CONTEXT_PROFILE_CORE;
                    m_glProfileOverride = true;
                }
                else if (strcmp(optarg, "compatibility") == 0)
                {
                    m_glProfile = SDL_GL_CONTEXT_PROFILE_COMPATIBILITY;
                    m_glProfileOverride = true;
                }
                else if (strcmp(optarg, "opengles") == 0)
                {
                    m_glProfile = SDL_GL_CONTEXT_PROFILE_ES;
                    m_glProfileOverride = true;
                }
                else
                {
                    GetLogger()->Error("Invalid OpenGL profile: %s\n", optarg);
                    return PARSE_ARGS_FAIL;
                }
                break;
            }
            default:
                assert(false); // should never get here
        }
    }

    return PARSE_ARGS_OK;
}

bool CApplication::Create()
{
    std::string path;

    GetLogger()->Info("Creating CApplication\n");

    ResolveFixedStep();  // Autocolobot

    m_errorMessage = m_pathManager->VerifyPaths();
    if (!m_errorMessage.empty())
    {
        m_exitCode = 1;
        return false;
    }
    m_pathManager->InitPaths();

    if (!GetConfigFile().Init())
    {
        GetLogger()->Warn("Config could not be loaded. Default values will be used!\n");
    }

    // Create the sound instance.
    #ifdef OPENAL_SOUND
    if (!m_headless)
    {
        m_sound = MakeUnique<CALSound>();
    }
    else
    {
        m_sound = MakeUnique<CSoundInterface>();
    }
    #elif defined(__EMSCRIPTEN__)
    // Autocolobot: the web build plays through the page's Web Audio mixer (sound/websound). Headless
    // (Node) it stays the null interface, unless COLOBOT_SOUND_TRACE=1 asks for the ACSND event log.
    {
        const char* soundTrace = std::getenv("COLOBOT_SOUND_TRACE");
        if (!m_headless || (soundTrace != nullptr && soundTrace[0] != '\0' && soundTrace[0] != '0'))
            m_sound = MakeUnique<CWebSound>();
        else
            m_sound = MakeUnique<CSoundInterface>();
    }
    #else
    GetLogger()->Info("No sound support.\n");
    m_sound = MakeUnique<CSoundInterface>();
    #endif

    m_sound->Create();

    GetLogger()->Info("CApplication created successfully\n");

    std::string standardInfoMessage =
      "\nPlease see the console output or log file\n"
      "to get more information on the source of error";

    /* SDL initialization sequence */


    Uint32 initFlags = SDL_INIT_VIDEO | SDL_INIT_TIMER;
#ifdef __EMSCRIPTEN__
    // Autocolobot web: headless under Node there is no canvas, and SDL's video init fails there.
    // Headless needs no window anyway. Original: SDL_INIT_VIDEO always.
    if (m_headless)
        initFlags = SDL_INIT_TIMER | SDL_INIT_EVENTS;
#endif

    if (SDL_Init(initFlags) < 0)
    {
        m_errorMessage = std::string("SDL initialization error:\n") +
                         std::string(SDL_GetError());
        GetLogger()->Error(m_errorMessage.c_str());
        m_exitCode = 2;
        return false;
    }

    // This is non-fatal and besides seems to fix some memory leaks
    if (SDL_InitSubSystem(SDL_INIT_JOYSTICK) < 0)
    {
        GetLogger()->Warn("Joystick subsystem init failed\nJoystick(s) will not be available\n");
    }
    if (SDL_InitSubSystem(SDL_INIT_HAPTIC) < 0)
    {
        GetLogger()->Warn("Joystick haptic subsystem init failed\nForce feedback will not be available\n");
    }

    if ((IMG_Init(IMG_INIT_PNG) & IMG_INIT_PNG) == 0)
    {
        m_errorMessage = std::string("SDL_Image initialization error:\n") +
                         std::string(IMG_GetError());
        GetLogger()->Error(m_errorMessage.c_str());
        m_exitCode = 3;
        return false;
    }

    if (!m_headless)
    {
        // load settings from profile
        int iValue;
        std::string sValue;

        // GetVideoResolutionList() has to be called here because it is responsible
        // for list of resolutions in options menu, not calling it results in empty list
        std::vector<Math::IntPoint> modes;
        GetVideoResolutionList(modes);

        if ( GetConfigFile().GetStringProperty("Setup", "Resolution", sValue) && !m_resolutionOverride )
        {
            std::istringstream resolution(sValue);
            std::string ws, hs;
            std::getline(resolution, ws, 'x');
            std::getline(resolution, hs, 'x');
            int w = 800, h = 600;
            if (!ws.empty() && !hs.empty())
            {
                w = atoi(ws.c_str());
                h = atoi(hs.c_str());
            }

            // Why not just set m_deviceConfig.size to w,h? Because this way if the resolution is no longer supported (e.g. changimg monitor) defaults will be used instead
            for (auto it = modes.begin(); it != modes.end(); ++it)
            {
                if (it->x == w && it->y == h)
                {
                    m_deviceConfig.size = *it;
                    break;
                }
            }
        }

        // Autocolobot - always full screen!
        m_deviceConfig.fullScreen = true;

        if ( GetConfigFile().GetIntProperty("Setup", "Fullscreen", iValue) && !m_resolutionOverride )
        {
            m_deviceConfig.fullScreen = (iValue == 1);
        }

        // Autocolobot: --windowed wins over the forced fullscreen above (original: no such flag).
        if (m_forceWindowed)
            m_deviceConfig.fullScreen = false;

        if (! CreateVideoSurface())
            return false; // dialog is in function

        if (m_private->window == nullptr)
        {
            m_errorMessage = std::string("SDL error while setting video mode:\n") +
                            std::string(SDL_GetError());
            GetLogger()->Error(m_errorMessage.c_str());
            m_exitCode = 4;
            return false;
        }
    }

    // Don't generate joystick events
    SDL_JoystickEventState(SDL_IGNORE);

    // Report joystick list to log, since we still don't have a GUI for them so you have to set the ID manually in the config
    auto joysticks = GetJoystickList();
    bool first = true;
    for (const auto& joystick : joysticks)
    {
        if (first)
        {
            ChangeJoystick(joystick);
            first = false;
        }
        GetLogger()->Info("Detected joystick: %s [ID %d]\n", joystick.name.c_str(), joystick.index);
    }
    if (first)
    {
        GetLogger()->Info("No joysticks detected\n");
    }

    if (!m_headless)
    {
        std::string graphics = "default";
        std::string value;

        if (m_graphicsOverride)
        {
            graphics = m_graphics;
        }
        else if (GetConfigFile().GetStringProperty("Experimental", "GraphicsDevice", value))
        {
            graphics = value;
        }

        m_device = Gfx::CreateDevice(m_deviceConfig, graphics.c_str());

        if (m_device == nullptr)
        {
            GetLogger()->Error("Unknown graphics device: %s\n", graphics.c_str());
            GetLogger()->Info("Changing to default device\n");
            m_systemUtils->SystemDialog(SDT_ERROR, "Graphics initialization error", "You have selected invalid graphics device with -graphics switch. Game will use default OpenGL device instead.");
            m_device = Gfx::CreateDevice(m_deviceConfig, "opengl");
        }
    }
    else
    {
        m_device = MakeUnique<Gfx::CNullDevice>();
    }

    if (! m_device->Create() )
    {
        m_errorMessage = std::string("Error in CDevice::Create()\n")
            + "\n\n"
            + m_device->GetError()
            + standardInfoMessage;
        m_exitCode = 5;
        return false;
    }

    // Create the 3D engine
    m_engine = MakeUnique<Gfx::CEngine>(this, m_systemUtils);

    m_engine->SetDevice(m_device.get());

    if (! m_engine->Create() )
    {
        m_errorMessage = std::string("Error in CEngine::Init()\n") + standardInfoMessage;
        m_exitCode = 6;
        return false;
    }

    m_eventQueue = MakeUnique<CEventQueue>();

    // Create the robot application.
    m_controller = MakeUnique<CController>();

    CThread musicLoadThread([this]()
    {
        GetLogger()->Debug("Cache sounds...\n");
        SystemTimeStamp* musicLoadStart = m_systemUtils->CreateTimeStamp();
        m_systemUtils->GetCurrentTimeStamp(musicLoadStart);

        m_sound->CacheAll();

        SystemTimeStamp* musicLoadEnd = m_systemUtils->CreateTimeStamp();
        m_systemUtils->GetCurrentTimeStamp(musicLoadEnd);
        float musicLoadTime = m_systemUtils->TimeStampDiff(musicLoadStart, musicLoadEnd, STU_MSEC);
        GetLogger()->Debug("Sound loading took %.2f ms\n", musicLoadTime);
    },
    "Sound loading thread");
    musicLoadThread.Start();

    GetLogger()->Info("Autocolobot mode: %s\n", m_autocolobotMode ? "on" : "off (stock game)");  // Autocolobot
    // Autocolobot: the step and where it comes from: "env" (COLOBOT_FIXED_STEP=<s>), "default (autocolobot mode)"
    // (unset in autocolobot mode), "off" (COLOBOT_FIXED_STEP=0, or unset in the stock game: the variable step)
    std::string stepSource;
    if (!m_fixedStepEnv.empty())
        stepSource = std::string(m_fixedStepNs > 0 ? "env" : "off") + " (COLOBOT_FIXED_STEP=" + m_fixedStepEnv + ")";
    else
        stepSource = m_fixedStepNs > 0 ? "default (autocolobot mode)" : "off (stock game)";
    if (m_fixedStepNs <= 0)
        GetLogger()->Info("Fixed simulation step: off, the variable step; source: %s\n", stepSource.c_str());
    else
    {
        GetLogger()->Info("Fixed simulation step: %.10g game-s, at most %d per frame, budget %.0f ms per frame; source: %s\n",
                          m_fixedStepNs / 1e9, m_fixedStepMax, m_fixedStepBudgetMs, stepSource.c_str());
        if (m_substeps != 1)
            GetLogger()->Warn("COLOBOT_SUBSTEPS is ignored under the fixed step (COLOBOT_FIXED_STEP=0 for substeps)\n");
        // A step that divides a script duration exactly is a trap: the float sums of the steps land a hair below
        // it. CTaskFire emits a burst's bullets every 0.05 s of its time, but ends it when its progress (the same
        // time x 1/duration) reaches 1: with such a step a fire(0.05) burst got its bullet only from the "a fire()
        // always fires" rule (2026-12-10; before it, none: v5-duo's tanks never fired at 0.005), longer bursts
        // lose their last bullet, and wait(t) runs a step long. 0.0048828125 (5/1024) divides no decimal duration
        // (0.05 / it = 10.24). Log only.
        std::string divides;
        for (double d : {0.05, 0.1, 0.2, 0.25, 0.3, 0.5, 1.0, 2.0})
        {
            const double n = d * 1e9 / m_fixedStepNs;
            if (std::fabs(n - std::round(n)) < 1e-6 * n)
                divides += StrUtils::Format(" %g", d);
        }
        if (!divides.empty())
            GetLogger()->Warn("COLOBOT_FIXED_STEP=%.10g divides%s s exactly: fire(0.05) bursts fire late (at their "
                              "end), longer fire()/wait() lose a bullet or run a step long. Use 0.0048828125 (5/1024)\n",
                              m_fixedStepNs / 1e9, divides.c_str());
    }
    // Autocolobot: the game clock (abstime()): carried (exact) or the stock float sum, and where that comes from
    GetLogger()->Info("Game clock: %s; source: %s\n", m_clockCarry ? "carry on (exact sum of the steps)" : "carry off (stock float sum)",
                      m_clockCarryEnv.empty() ? "default" : ("env (COLOBOT_CLOCK_CARRY=" + m_clockCarryEnv + ")").c_str());
    if (m_seed >= 0)  // Autocolobot
        GetLogger()->Info("Random seed: COLOBOT_SEED=%lld (from %s)\n", m_seed, m_seedSource.c_str());
    if (m_runSceneCategory == LevelCategory::Max)
        m_controller->StartApp();
    else
    {
        m_controller->GetRobotMain()->UpdateCustomLevelList(); // To load the userlevels
        m_controller->GetRobotMain()->SetExitAfterMission(true);
        m_controller->StartGame(m_runSceneCategory, m_runSceneRank/100, m_runSceneRank%100);
    }

    return true;
}

bool CApplication::CreateVideoSurface()
{
    Uint32 videoFlags = SDL_WINDOW_OPENGL;

    if (m_deviceConfig.fullScreen)
        videoFlags |= SDL_WINDOW_FULLSCREEN;

#ifdef __EMSCRIPTEN__
    // Autocolobot web: the page owns the canvas size. It passes --resolution in device pixels (CSS
    // size x devicePixelRatio) and calls acweb_resize() when the canvas changes size. SDL's own
    // resizable mode would set the canvas to its CSS size and so drop the pixel ratio.
    // Original: SDL_WINDOW_RESIZABLE when resizeable (windowed mode).
#else
    if (m_deviceConfig.resizeable)
        videoFlags |= SDL_WINDOW_RESIZABLE;
#endif

    // Set OpenGL attributes

    SDL_GL_SetAttribute(SDL_GL_RED_SIZE,   m_deviceConfig.redSize);
    SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, m_deviceConfig.greenSize);
    SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE,  m_deviceConfig.blueSize);
    SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, m_deviceConfig.alphaSize);

    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, m_deviceConfig.depthSize);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, m_deviceConfig.stencilSize);

    if (m_deviceConfig.doubleBuf)
        SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);

    std::string value;

    // set OpenGL context version
    // -glversion switch overrides config settings
    if (m_glVersionOverride)
    {
        if ((m_glMajor >= 0) && (m_glMinor >= 0))
        {
            SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, m_glMajor);
            SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, m_glMinor);

            GetLogger()->Info("Requesting OpenGL context version %d.%d\n", m_glMajor, m_glMinor);
        }
    }
    else if (GetConfigFile().GetStringProperty("Experimental", "OpenGLVersion", value))
    {
        int major = 1, minor = 1;

        sscanf(value.c_str(), "%d.%d", &major, &minor);

        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, major);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, minor);

        GetLogger()->Info("Requesting OpenGL context version %d.%d\n", major, minor);
    }

    // set OpenGL context profile
    // -glprofile switch overrides config settings
    int profile = 0;

    if (m_glProfileOverride)
    {
        profile = m_glProfile;
    }
    else if (GetConfigFile().GetStringProperty("Experimental", "OpenGLProfile", value))
    {
        if (value == "core")
        {
            profile = SDL_GL_CONTEXT_PROFILE_CORE;
        }
        else if (value == "compatibility")
        {
            profile = SDL_GL_CONTEXT_PROFILE_COMPATIBILITY;
        }
        else if (value == "opengles")
        {
            profile = SDL_GL_CONTEXT_PROFILE_ES;
        }
    }

    if (profile != 0)
    {
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, profile);

        switch (profile)
        {
        case SDL_GL_CONTEXT_PROFILE_CORE:
            GetLogger()->Info("Requesting OpenGL core profile\n");
            break;
        case SDL_GL_CONTEXT_PROFILE_COMPATIBILITY:
            GetLogger()->Info("Requesting OpenGL compatibility profile\n");
            break;
        case SDL_GL_CONTEXT_PROFILE_ES:
            GetLogger()->Info("Requesting OpenGL ES profile\n");
            break;
        }
    }

#ifdef __EMSCRIPTEN__
    // Autocolobot web: always OpenGL ES 3.0, which Emscripten's SDL maps to a WebGL 2 context (what
    // the GL 3.3 device needs). Overrides -glversion/-glprofile and the config. Original: none.
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
#endif

    int msaa = 0;
    if (GetConfigFile().GetIntProperty("Experimental", "MSAA", msaa))
    {
        if (msaa > 1)
        {
            SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, 1);
            SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, msaa);

            GetLogger()->Info("Using MSAA on default framebuffer (%d samples)\n", msaa);
        }
    }

    /* If hardware acceleration specifically requested, this will force the hw accel
       and fail with error if not available */
    if (m_deviceConfig.hardwareAccel)
        SDL_GL_SetAttribute(SDL_GL_ACCELERATED_VISUAL, 1);

    m_private->window = SDL_CreateWindow(m_windowTitle.c_str(),
                                         SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED,
                                         m_deviceConfig.size.x, m_deviceConfig.size.y,
                                         videoFlags);

    m_private->glcontext = SDL_GL_CreateContext(m_private->window);

    int vsync = 0;
#ifdef __EMSCRIPTEN__
    // Autocolobot web: the browser paces frames (requestAnimationFrame). On Emscripten a swap
    // interval of 0 switches the main loop to setTimeout(0), i.e. uncapped, so it is never set.
    // Original: the VSync setting applied here and in ChangeVideoConfig().
    if (false)
#else
    if (GetConfigFile().GetIntProperty("Setup", "VSync", vsync))
#endif
    {
        while (SDL_GL_SetSwapInterval(vsync) == -1)
        {
            switch(vsync)
            {
                case -1: //failed with adaptive sync?
                    GetLogger()->Warn("Adaptive sync not supported.\n");
                    vsync = 1;
                    break;
                case 1: //failed with VSync enabled?
                    GetLogger()->Warn("Couldn't enable VSync.\n");
                    vsync = 0;
                    break;
                case 0: //failed with VSync disabled?
                    GetLogger()->Warn("Couldn't disable VSync.\n");
                    vsync = 1;
                    break;
            }
        }
        GetConfigFile().SetIntProperty("Setup", "VSync", vsync);

        GetLogger()->Info("Using Vsync: %s\n", (vsync == -1 ? "adaptive" : (vsync ? "true" : "false")));
    }

    return true;
}

bool CApplication::ChangeVideoConfig(const Gfx::DeviceConfig &newConfig)
{
    m_deviceConfig = newConfig;

    // TODO: Somehow this doesn't work for maximized windows (at least on Ubuntu)
    SDL_SetWindowSize(m_private->window, m_deviceConfig.size.x, m_deviceConfig.size.y);
    SDL_SetWindowFullscreen(m_private->window, m_deviceConfig.fullScreen ? SDL_WINDOW_FULLSCREEN : 0);

    int vsync = m_engine->GetVSync();
#ifndef __EMSCRIPTEN__ // Autocolobot web: no swap interval (see CreateVideoSurface)
    while (SDL_GL_SetSwapInterval(vsync) == -1)
    {
        switch(vsync)
        {
            case -1: //failed with adaptive sync?
                GetLogger()->Warn("Adaptive sync not supported.\n");
                vsync = 1;
                break;
            case 1: //failed with VSync enabled?
                GetLogger()->Warn("Couldn't enable VSync.\n");
                vsync = 0;
                break;
            case 0: //failed with VSync disabled?
                GetLogger()->Warn("Couldn't disable VSync.\n");
                vsync = 1;
                break;
        }
    }
#endif
    m_engine->SetVSync(vsync);

    m_device->ConfigChanged(m_deviceConfig);

    m_eventQueue->AddEvent(Event(EVENT_RESOLUTION_CHANGED));

    return true;
}

bool CApplication::OpenJoystick()
{
    if ( (m_joystick.index < 0) || (m_joystick.index >= SDL_NumJoysticks()) )
        return false;

    assert(m_private->joystick == nullptr);
    GetLogger()->Info("Opening joystick %d\n", m_joystick.index);

    m_private->joystick = SDL_JoystickOpen(m_joystick.index);
    if (m_private->joystick == nullptr)
        return false;

    m_joystick.axisCount   = SDL_JoystickNumAxes(m_private->joystick);
    m_joystick.buttonCount = SDL_JoystickNumButtons(m_private->joystick);

    // Create the vectors with joystick axis & button states to exactly the required size
    m_joyAxeState = std::vector<int>(m_joystick.axisCount, 0);
    m_joyButtonState = std::vector<bool>(m_joystick.buttonCount, false);

    // Create a timer for polling joystick state
    m_private->joystickTimer = SDL_AddTimer(JOYSTICK_TIMER_INTERVAL, JoystickTimerCallback, nullptr);

    // Initialize haptic subsystem
    m_private->haptic = SDL_HapticOpenFromJoystick(m_private->joystick);
    if (m_private->haptic == nullptr)
    {
        GetLogger()->Warn("Haptic subsystem open failed: %s\n", SDL_GetError());
        return true;
    }

    if (SDL_HapticRumbleInit(m_private->haptic) != 0)
    {
        GetLogger()->Warn("Haptic rumble effect init failed: %s\n", SDL_GetError());
        return true;
    }

    return true;
}

void CApplication::CloseJoystick()
{
    // Timer will remove itself automatically

    GetLogger()->Info("Closing joystick\n");

    StopForceFeedbackEffect();

    SDL_HapticClose(m_private->haptic);
    m_private->haptic = nullptr;

    SDL_JoystickClose(m_private->joystick);
    m_private->joystick = nullptr;
}

bool CApplication::ChangeJoystick(const JoystickDevice &newJoystick)
{
    if ( (newJoystick.index < 0) || (newJoystick.index >= SDL_NumJoysticks()) )
        return false;

    m_joystick = newJoystick;

    if (m_private->joystick != nullptr)
        CloseJoystick();

    if (m_joystickEnabled)
        return OpenJoystick();
    else
        return true;
}

Uint32 JoystickTimerCallback(Uint32 interval, void *)
{
    CApplication *app = CApplication::GetInstancePointer();
    if ((app == nullptr) || (! app->GetJoystickEnabled()))
        return 0; // don't run the timer again

    app->UpdateJoystick();

    return interval; // run for the same interval again
}

/** Updates the state info in CApplication and on change, creates SDL events and pushes them to SDL event queue.
    This way, the events get handled properly in the main event loop and besides, SDL_PushEvent() ensures thread-safety. */
void CApplication::UpdateJoystick()
{
    if (! m_joystickEnabled)
        return;

    SDL_JoystickUpdate();

    for (int axis = 0; axis < static_cast<int>( m_joyAxeState.size() ); ++axis)
    {
        int newValue = SDL_JoystickGetAxis(m_private->joystick, axis);

        if (m_joyAxeState[axis] != newValue)
        {
            m_joyAxeState[axis] = newValue;

            SDL_Event joyAxisEvent;

            joyAxisEvent.jaxis.type = SDL_JOYAXISMOTION;
            joyAxisEvent.jaxis.which = 0;
            joyAxisEvent.jaxis.axis = axis;
            joyAxisEvent.jaxis.value = newValue;

            SDL_PushEvent(&joyAxisEvent);
        }
    }

    for (int button = 0; button < static_cast<int>( m_joyButtonState.size() ); ++button)
    {
        bool newValue = SDL_JoystickGetButton(m_private->joystick, button) == 1;

        if (m_joyButtonState[button] != newValue)
        {
            m_joyButtonState[button] = newValue;

            SDL_Event joyButtonEvent;

            if (newValue)
            {
                joyButtonEvent.jbutton.type = SDL_JOYBUTTONDOWN;
                joyButtonEvent.jbutton.state = SDL_PRESSED;
            }
            else
            {
                joyButtonEvent.jbutton.type = SDL_JOYBUTTONUP;
                joyButtonEvent.jbutton.state = SDL_RELEASED;
            }
            joyButtonEvent.jbutton.which = 0;
            joyButtonEvent.jbutton.button = button;

            SDL_PushEvent(&joyButtonEvent);
        }
    }
}

void CApplication::UpdateMouse()
{
    Math::IntPoint pos;
    SDL_GetMouseState(&pos.x, &pos.y);
    m_input->MouseMove(pos);
}

int CApplication::Run()
{
    m_active = true;

    m_systemUtils->GetCurrentTimeStamp(m_baseTimeStamp);
    m_systemUtils->GetCurrentTimeStamp(m_lastTimeStamp);
    m_systemUtils->GetCurrentTimeStamp(m_curTimeStamp);

    MoveMouse(Math::Point(0.5f, 0.5f)); // center mouse on start

#ifdef __EMSCRIPTEN__
    // Autocolobot web: the browser owns the loop. It calls Frame() once per animation frame
    // (requestAnimationFrame). Headless (under Node) there is no frame clock, so frames run back to
    // back (setImmediate). Run() never returns on the web: unwinding hands control to the JS event
    // loop (main() keeps its objects in static storage for this), and WebFrame() ends the program
    // when Frame() says so. Original: the while loop below on every platform.
    emscripten_set_main_loop_arg(WebFrame, this, 0, false);
    if (m_headless)
        emscripten_set_main_loop_timing(EM_TIMING_SETIMMEDIATE, 0);
    emscripten_unwind_to_js_event_loop();
#endif

    while (Frame())
    {
    }

    return m_exitCode;
}

#ifdef __EMSCRIPTEN__
void CApplication::WebResize(int w, int h)
{
    if (m_private->window == nullptr || w < 64 || h < 64)
        return;
    // Sets the canvas backing store to w x h (its CSS size is the page's) and queues
    // SDL_WINDOWEVENT_SIZE_CHANGED; the event loop then calls ChangeVideoConfig() as for a
    // resized native window (viewport, projection, multisample framebuffer, interface).
    SDL_SetWindowSize(m_private->window, w, h);
}

// Autocolobot web: called by the page (Module._acweb_resize) when the canvas changes size.
extern "C" EMSCRIPTEN_KEEPALIVE void acweb_resize(int w, int h);
extern "C" EMSCRIPTEN_KEEPALIVE void acweb_resize(int w, int h)
{
    if (CApplication::GetInstancePointer() != nullptr)
        CApplication::GetInstancePointer()->WebResize(w, h);
}

// Autocolobot web (perf, 2026-12-23): the last frame's own counters (CProfiler, the stock F12 statistics' numbers), in
// microseconds, in the enum's order: events, update (all, engine, particles, game, CBot), render (all, particles in
// the world, in the interface, water, terrain, objects, interface, shadow map), swap, the whole frame. Read only:
// the page's ?bench=1&benchprof=1 puts them beside its counts of WebGL calls.
extern "C" EMSCRIPTEN_KEEPALIVE const char* acweb_perf();
extern "C" EMSCRIPTEN_KEEPALIVE const char* acweb_perf()
{
    static char buf[PCNT_MAX * 12 + 4];
    int n = 0;
    for (int i = 0; i < PCNT_MAX; i++)
        n += snprintf(buf + n, sizeof(buf) - n, "%s%lld", i ? "," : "", CProfiler::GetPerformanceCounterTime(static_cast<PerformanceCounter>(i)) / 1000);
    return buf;
}

void CApplication::WebFrame(void* app)
{
    CApplication* self = static_cast<CApplication*>(app);
    if (self->Frame())
        return;

    emscripten_cancel_main_loop();
    GetLogger()->Info("Exiting with code %d\n", self->m_exitCode);
    // Node: the process exits with this code. Browser: Module.onExit(code) is called.
    emscripten_force_exit(self->m_exitCode);
}
#endif

// Autocolobot: the body of Run()'s former while(true) loop, so the browser can drive it one frame
// at a time; "goto end" became "return false". Returns false when the game should exit.
bool CApplication::Frame()
{
    if (m_active)
    {
        CProfiler::StartPerformanceCounter(PCNT_ALL);
        CProfiler::StartPerformanceCounter(PCNT_EVENT_PROCESSING);
    }

    // To be sure no old event remains
    m_private->currentEvent.type = SDL_LASTEVENT;

    // Call SDL_PumpEvents() only once here
    // (SDL_PeepEvents() doesn't call it)
    if (m_active)
        SDL_PumpEvents();

    m_private->lastMouseMotionEvent.type = SDL_LASTEVENT;

    bool haveEvent = true;
    while (haveEvent)
    {
        haveEvent = false;

        int count = 0;
        // Use SDL_PeepEvents() if the app is active, so we can use idle time to
        // render the scene. Else, use SDL_WaitEvent() to avoid eating CPU time.
        if (m_active)
            count = SDL_PeepEvents(&m_private->currentEvent, 1, SDL_GETEVENT, SDL_FIRSTEVENT, SDL_LASTEVENT);
        else
#ifdef __EMSCRIPTEN__
            // Autocolobot web: never block (SDL_WaitEvent would spin forever without ASYNCIFY); the
            // browser already paces frames and stops them in a hidden tab. Original: SDL_WaitEvent.
            count = SDL_PollEvent(&m_private->currentEvent);
#else
            count = SDL_WaitEvent(&m_private->currentEvent);
#endif

        // If received an event
        if (count > 0)
        {
            haveEvent = true;

            // Autocolobot: COLOBOT_INPUT=0 (the duel page: watch-only) drops every keyboard, text, mouse, joystick,
            // controller and touch event here, so no input reaches the interface, the camera or the simulation;
            // the page flies its own camera through acweb_camera (web/accam.js). Original: every event is handled.
            static const bool noInput = [] { const char* e = getenv("COLOBOT_INPUT"); return e != nullptr && std::string(e) == "0"; }();
            if (noInput)
            {
                Uint32 t = m_private->currentEvent.type;
                if ((t >= SDL_KEYDOWN && t < SDL_CLIPBOARDUPDATE) || (t >= SDL_DROPFILE && t <= SDL_DROPCOMPLETE))
                    continue;
            }

            // Skip mouse motion events, for now
            if (m_private->currentEvent.type == SDL_MOUSEMOTION)
            {
                m_private->lastMouseMotionEvent = m_private->currentEvent;
                continue;
            }

            Event event = ProcessSystemEvent();

            if (event.type == EVENT_SYS_QUIT)
                return false; // exit the loop

            Event virtualEvent = CreateVirtualEvent(event);

            if (event.type != EVENT_NULL)
                m_eventQueue->AddEvent(std::move(event));

            if (virtualEvent.type != EVENT_NULL)
                m_eventQueue->AddEvent(std::move(virtualEvent));
        }
    }

    // Now, process the last received mouse motion
    if (m_private->lastMouseMotionEvent.type != SDL_LASTEVENT)
    {
        m_private->currentEvent = m_private->lastMouseMotionEvent;

        Event event = ProcessSystemEvent();

        if (event.type == EVENT_SYS_QUIT)
            return false; // exit the loop

        if (event.type != EVENT_NULL)
            m_eventQueue->AddEvent(std::move(event));
    }

    // Enter game update & frame rendering only if active
    if (m_active)
    {
        while (! m_eventQueue->IsEmpty())
        {
            Event event = m_eventQueue->GetEvent();

            if (event.type == EVENT_SYS_QUIT || event.type == EVENT_QUIT)
                return false; // exit the main loop

            LogEvent(event);

            m_input->EventProcess(event);

            bool passOn = true;
            if (m_engine != nullptr)
                passOn = m_engine->ProcessEvent(event);

            if (passOn && m_controller != nullptr)
                m_controller->ProcessEvent(event);
        }

        CProfiler::StopPerformanceCounter(PCNT_EVENT_PROCESSING);

        CProfiler::StartPerformanceCounter(PCNT_UPDATE_ALL);

        // Prepare and process step simulation event
        Event event = CreateUpdateEvent();
        if (event.type != EVENT_NULL && m_controller != nullptr)
        {
            LogEvent(event);

            m_sound->FrameMove(m_relTime);

            UpdateSimulation(event);
        }

        CProfiler::StopPerformanceCounter(PCNT_UPDATE_ALL);

        /* Update mouse position explicitly right before rendering
         * because mouse events are usually way behind */
        UpdateMouse();

        Render();

        CProfiler::StopPerformanceCounter(PCNT_ALL);

#ifndef __EMSCRIPTEN__
        // Autocolobot: COLOBOT_MAX_FPS: sleep out the rest of the frame's 1/n s (the browser paces frames itself).
        if (m_maxFps > 0.0f)
        {
            using Clock = std::chrono::steady_clock;
            static Clock::time_point next = Clock::now();
            next += std::chrono::nanoseconds(static_cast<long long>(1e9 / m_maxFps));
            const Clock::time_point now = Clock::now();
            if (next > now)
                std::this_thread::sleep_for(next - now);
            else if (now - next > std::chrono::milliseconds(100))
                next = now;   // fell behind (a slow frame): don't run a burst of frames to catch up
        }
#endif

#ifdef __EMSCRIPTEN__
        // Autocolobot web, log only: frame rate and game seconds per frame, every 2.5 real s
        // ("ACWEB fps=... step=..."), to compare with native ACSTATUS fps=/step=. Original: none.
        // Since phase (c) also: sub = mean simulation substeps per frame, sim = game-s per substep,
        // simms = wall ms per substep (moving average), split into ctl (controller: objects, physics,
        // CBOT, camera) and eng (CEngine::FrameUpdate: particles, bullet hit tests).
        static int webFrames = 0, webSubsteps = 0;
        static float webGameTime = 0.0f;
        static double webT0 = emscripten_get_now();
        webFrames++;
        webSubsteps += m_lastSubsteps;
        webGameTime += m_relTime;
        double webNow = emscripten_get_now();
        if (webNow - webT0 >= 2500.0)
        {
            GetLogger()->Info("ACWEB fps=%.0f step=%.4f sub=%.2f sim=%.4f simms=%.2f ctl=%.2f eng=%.2f\n",
                              webFrames * 1000.0 / (webNow - webT0), webGameTime / webFrames,
                              static_cast<float>(webSubsteps) / webFrames, webGameTime / std::max(1, webSubsteps),
                              m_substepCostMs, m_substepCtlMs, m_substepEngMs);
            webFrames = 0;
            webSubsteps = 0;
            webGameTime = 0.0f;
            webT0 = webNow;
        }
#endif
    }

    return true;
}

// Autocolobot: one frame's simulation update. With n substeps (COLOBOT_SUBSTEPS) each is a whole stock
// update with 1/n of the frame's time: EVENT_FRAME to the controller (objects, physics, CBOT, camera)
// and CEngine::FrameUpdate (particles, i.e. bullet flight and hit tests). The relative and absolute
// times (game and real) advance substep by substep, then hold the frame's totals again for the render.
// Why: on the web a frame is 1/60 s, i.e. 0.067 game-s at speed 4, against about 0.005 natively
// headless; bullets (200 units/s) then jump 13 units per step past hit radii of 5, and CBOT runs its
// instructions per frame. Original: one update per frame (n = 1, the default).
void CApplication::UpdateSimulation(Event& event)
{
    // Fixed step (COLOBOT_FIXED_STEP): the frame's whole steps, each exactly the step's game time; none when the
    // frame was too short (the time is carried). Otherwise the substeps (COLOBOT_SUBSTEPS) split the frame.
    const int n = m_fixedStepNs > 0 ? m_fixedSteps : SubstepCount(event.rTime);
    m_lastSubsteps = n;
    if (n <= 0)
        return;
    float ctlMs = 0.0f, engMs = 0.0f;

    // One stock update: the controller (objects, physics, CBOT, camera, interface), then the engine
    // (light progression, particles incl. bullet hit tests, render bookkeeping).
    auto update = [&](Event& e)
    {
        const auto t0 = std::chrono::steady_clock::now();
        CProfiler::StartPerformanceCounter(PCNT_UPDATE_GAME);
        m_controller->ProcessEvent(e);
        CProfiler::StopPerformanceCounter(PCNT_UPDATE_GAME);
        const auto t1 = std::chrono::steady_clock::now();
        CProfiler::StartPerformanceCounter(PCNT_UPDATE_ENGINE);
        m_engine->FrameUpdate();
        CProfiler::StopPerformanceCounter(PCNT_UPDATE_ENGINE);
        const auto t2 = std::chrono::steady_clock::now();
        ctlMs += std::chrono::duration<float, std::milli>(t1 - t0).count();
        engMs += std::chrono::duration<float, std::milli>(t2 - t1).count();
    };

    if (n <= 1)
    {
        update(event);
    }
    else
    {
        const long long exactRel = m_exactRelTime, realRel = m_realRelTime;
        const long long exactAbsEnd = m_exactAbsTime, realAbsEnd = m_realAbsTime;
        const float relTime = m_relTime, absTime = m_absTime;
        const auto start = std::chrono::steady_clock::now();
        const float budgetMs = std::max(m_fixedStepBudgetMs, m_fixedStepBudgetShare * static_cast<float>(realRel / 1e6));
        int done = n;
        for (int i = 0; i < n; i++)
        {
            const long long e0 = exactRel * i / n, e1 = exactRel * (i + 1) / n;
            const long long r0 = realRel * i / n, r1 = realRel * (i + 1) / n;
            m_exactRelTime = e1 - e0;
            m_realRelTime = r1 - r0;
            m_relTime = m_exactRelTime / 1e9f;
            m_exactAbsTime = exactAbsEnd - exactRel + e1;
            m_realAbsTime = realAbsEnd - realRel + r1;
            m_absTime = i == n - 1 ? absTime : m_exactAbsTime / 1e9f;

            Event sub(EVENT_FRAME);
            sub.rTime = m_relTime;
            m_input->EventProcess(sub);
            update(sub);

            // Fixed step over its wall-time budget (COLOBOT_FIXED_STEP_BUDGET_MS): drop the frame's other steps.
            // Every step is still exactly the fixed step, so this changes only how fast the game runs, not the game.
            if (m_fixedStepNs > 0 && m_fixedStepBudgetMs > 0.0f && i < n - 1 &&
                std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - start).count() > budgetMs)
            {
                done = i + 1;
                break;
            }
        }
        if (done < n)
        {
            // The game clock stays at the last step taken (m_exactAbsTime); real time is the frame's.
            const long long kept = exactRel * done / n;
            m_fixedStepDropNs += exactRel - kept;
            m_exactRelTime = kept;
            m_relTime = kept / 1e9f;
            m_absTime = m_exactAbsTime / 1e9f;
            m_realAbsTime = realAbsEnd;
            m_realRelTime = realRel;
            m_lastSubsteps = done;
        }
        else
        {
            m_exactRelTime = exactRel;
            m_realRelTime = realRel;
            m_relTime = relTime;
        }
    }

    // Moving averages per substep, for the auto substep count and the ACWEB log
    const int ran = m_lastSubsteps;
    const float ms = (ctlMs + engMs) / ran;
    const float a = m_substepCostMs <= 0.0f ? 1.0f : 0.1f;
    m_substepCostMs += a * (ms - m_substepCostMs);
    m_substepCtlMs += a * (ctlMs / ran - m_substepCtlMs);
    m_substepEngMs += a * (engMs / ran - m_substepEngMs);
}

int CApplication::SubstepCount(float rTime) const
{
    if (m_substeps > 0)
        return m_substeps;
    if (rTime <= 0.0f)
        return 1;
    // A little slack, so a frame that runs a bit long doesn't get one more substep (60 fps x speed 4
    // with the default target: 12 for 0.067-0.069 game-s, before the budget cap).
    int n = static_cast<int>(std::ceil(rTime / m_substepTarget - 0.25f));
    int cap = m_substepsMax;
    if (m_substepBudgetMs > 0.0f && m_substepCostMs > 0.0f)
        cap = std::min(cap, static_cast<int>(m_substepBudgetMs / m_substepCostMs));
    // Floor: never a coarser step than m_substepMaxStep (phase b's 60-fps step), whatever the budget.
    // The budget alone can spiral down: with CBOT IPF scaled to game time, a substep's cost grows with
    // its length, so fewer substeps cost more each and the cap drops further (SwiftShader at peak
    // combat fell to 1 substep, 0.33 game-s, for ~15 real s). A slow frame then costs frame rate (the
    // web's 0.1-s frame cap bounds it: at most 6 substeps at speed 4), not accuracy.
    int least = 1;
    if (m_substepMaxStep > 0.0f)
        least = std::min(m_substepsMax, static_cast<int>(std::ceil(rTime / m_substepMaxStep - 0.25f)));
    return std::max(std::max(1, least), std::min(n, cap));
}

int CApplication::GetExitCode() const
{
    return m_exitCode;
}

const std::string& CApplication::GetErrorMessage() const
{
    return m_errorMessage;
}

/** The SDL event parsed is stored internally.
    If event is not available or is not understood, returned event is of type EVENT_NULL. */
Event CApplication::ProcessSystemEvent()
{
    Event event;

    if (m_private->currentEvent.type == SDL_QUIT)
    {
        event.type = EVENT_SYS_QUIT;
    }
    else if (m_private->currentEvent.type == SDL_WINDOWEVENT)
    {
        if (m_private->currentEvent.window.event == SDL_WINDOWEVENT_SIZE_CHANGED)
        {
            Gfx::DeviceConfig newConfig = m_deviceConfig;
            newConfig.size.x = m_private->currentEvent.window.data1;
            newConfig.size.y = m_private->currentEvent.window.data2;
            if (newConfig.size != m_deviceConfig.size)
                ChangeVideoConfig(newConfig);
        }

        if (m_private->currentEvent.window.event == SDL_WINDOWEVENT_ENTER)
        {
            event.type = EVENT_MOUSE_ENTER;
        }

        if (m_private->currentEvent.window.event == SDL_WINDOWEVENT_LEAVE)
        {
            event.type = EVENT_MOUSE_LEAVE;
        }

        if (m_private->currentEvent.window.event == SDL_WINDOWEVENT_FOCUS_GAINED)
        {
            event.type = EVENT_FOCUS_GAINED;
        }

        if (m_private->currentEvent.window.event == SDL_WINDOWEVENT_FOCUS_LOST)
        {
            event.type = EVENT_FOCUS_LOST;
        }
    }
    else if ( (m_private->currentEvent.type == SDL_KEYDOWN) ||
              (m_private->currentEvent.type == SDL_KEYUP) )
    {
        if (m_private->currentEvent.type == SDL_KEYDOWN)
            event.type = EVENT_KEY_DOWN;
        else
            event.type = EVENT_KEY_UP;

        auto data = MakeUnique<KeyEventData>();

        data->virt = false;
        data->key = m_private->currentEvent.key.keysym.sym;
        event.kmodState = m_private->currentEvent.key.keysym.mod;

        // Some keyboards return numerical enter keycode instead of normal enter
        // See issue #427 for details
        if (data->key == KEY(KP_ENTER))
            data->key = KEY(RETURN);

        if (data->key == KEY(TAB) && ((event.kmodState & KEY_MOD(ALT)) != 0))
        {
            GetLogger()->Debug("Minimize to taskbar\n");
            SDL_MinimizeWindow(m_private->window);
            event.type = EVENT_NULL;
        }

        event.data = std::move(data);
    }
    else if (m_private->currentEvent.type == SDL_TEXTINPUT)
    {
        event.type = EVENT_TEXT_INPUT;
        auto data = MakeUnique<TextInputData>();
        data->text = m_private->currentEvent.text.text;
        event.data = std::move(data);
    }
    else if (m_private->currentEvent.type == SDL_MOUSEWHEEL)
    {
        event.type = EVENT_MOUSE_WHEEL;

        auto data = MakeUnique<MouseWheelEventData>();
        data->y = m_private->currentEvent.wheel.y;
        data->x = m_private->currentEvent.wheel.x;

        event.data = std::move(data);
    }
    else if ( (m_private->currentEvent.type == SDL_MOUSEBUTTONDOWN) ||
         (m_private->currentEvent.type == SDL_MOUSEBUTTONUP) )
    {
        auto data = MakeUnique<MouseButtonEventData>();

        if (m_private->currentEvent.type == SDL_MOUSEBUTTONDOWN)
            event.type = EVENT_MOUSE_BUTTON_DOWN;
        else
            event.type = EVENT_MOUSE_BUTTON_UP;

        data->button = static_cast<MouseButton>(1 << m_private->currentEvent.button.button);

        event.data = std::move(data);
    }
    else if (m_private->currentEvent.type == SDL_MOUSEMOTION)
    {
        event.type = EVENT_MOUSE_MOVE;

        m_input->MouseMove(Math::IntPoint(m_private->currentEvent.button.x, m_private->currentEvent.button.y));
    }
    else if (m_private->currentEvent.type == SDL_JOYAXISMOTION)
    {
        event.type = EVENT_JOY_AXIS;

        auto data = MakeUnique<JoyAxisEventData>();
        data->axis = m_private->currentEvent.jaxis.axis;
        data->value = m_private->currentEvent.jaxis.value;
        event.data = std::move(data);
    }
    else if ( (m_private->currentEvent.type == SDL_JOYBUTTONDOWN) ||
              (m_private->currentEvent.type == SDL_JOYBUTTONUP) )
    {
        if (m_private->currentEvent.type == SDL_JOYBUTTONDOWN)
            event.type = EVENT_JOY_BUTTON_DOWN;
        else
            event.type = EVENT_JOY_BUTTON_UP;

        auto data = MakeUnique<JoyButtonEventData>();
        data->button = m_private->currentEvent.jbutton.button;
        event.data = std::move(data);
    }

    return event;
}

void CApplication::LogEvent(const Event &event)
{
    CLogger *l = GetLogger();

    auto PrintEventDetails = [&]()
    {
        l->Trace(" rTime = %f\n", event.rTime);
        l->Trace(" kmodState = %04x\n", event.kmodState);
        l->Trace(" mousePos = %f, %f\n", event.mousePos.x, event.mousePos.y);
        l->Trace(" mouseButtonsState = %02x\n", event.mouseButtonsState);
        l->Trace(" customParam = %d\n", event.customParam);
    };

    // Print the events in debug mode to test the code
    if (IsDebugModeActive(DEBUG_SYS_EVENTS) || IsDebugModeActive(DEBUG_UPDATE_EVENTS) || IsDebugModeActive(DEBUG_APP_EVENTS))
    {
        std::string eventType = ParseEventType(event.type);

        if (IsDebugModeActive(DEBUG_UPDATE_EVENTS) && event.type == EVENT_FRAME)
        {
            l->Trace("Update event: %s\n", eventType.c_str());
            PrintEventDetails();
        }

        if (IsDebugModeActive(DEBUG_SYS_EVENTS) && (event.type <= EVENT_SYS_MAX && event.type != EVENT_FRAME))
        {
            l->Trace("System event %s:\n", eventType.c_str());
            switch (event.type)
            {
                case EVENT_KEY_DOWN:
                case EVENT_KEY_UP:
                {
                    auto data = event.GetData<KeyEventData>();
                    l->Trace(" virt    = %s\n", data->virt ? "true" : "false");
                    l->Trace(" key     = %d\n", data->key);
                    break;
                }
                case EVENT_TEXT_INPUT:
                {
                    auto data = event.GetData<TextInputData>();
                    l->Trace(" text = %s\n", data->text.c_str());
                    break;
                }
                case EVENT_MOUSE_BUTTON_DOWN:
                case EVENT_MOUSE_BUTTON_UP:
                {
                    auto data = event.GetData<MouseButtonEventData>();
                    l->Trace(" button = %d\n", data->button);
                    break;
                }
                case EVENT_MOUSE_WHEEL:
                {
                    auto data = event.GetData<MouseWheelEventData>();
                    l->Trace(" y = %d\n", data->y);
                    l->Trace(" x = %d\n", data->x);
                    break;
                }
                case EVENT_JOY_AXIS:
                {
                    auto data = event.GetData<JoyAxisEventData>();
                    l->Trace(" axis  = %d\n", data->axis);
                    l->Trace(" value = %d\n", data->value);
                    break;
                }
                case EVENT_JOY_BUTTON_DOWN:
                case EVENT_JOY_BUTTON_UP:
                {
                    auto data = event.GetData<JoyButtonEventData>();
                    l->Trace(" button = %d\n", data->button);
                    break;
                }
                default:
                    break;
            }

            PrintEventDetails();
        }

        if (IsDebugModeActive(DEBUG_APP_EVENTS) && event.type > EVENT_SYS_MAX)
        {
            l->Trace("App event %s:\n", eventType.c_str());
            PrintEventDetails();
        }
    }
}


Event CApplication::CreateVirtualEvent(const Event& sourceEvent)
{
    Event virtualEvent;

    if ((sourceEvent.type == EVENT_KEY_DOWN) || (sourceEvent.type == EVENT_KEY_UP))
    {
        auto sourceData = sourceEvent.GetData<KeyEventData>();
        auto virtualKey = GetVirtualKey(sourceData->key);

        if (virtualKey == sourceData->key)
        {
            virtualEvent.type = EVENT_NULL;
        }
        else
        {
            virtualEvent.type = sourceEvent.type;

            auto data = sourceData->Clone();
            auto keyData = static_cast<KeyEventData*>(data.get());
            keyData->key = virtualKey;
            keyData->virt = true;
            virtualEvent.data = std::move(data);
        }
    }
    else if ((sourceEvent.type == EVENT_JOY_BUTTON_DOWN) || (sourceEvent.type == EVENT_JOY_BUTTON_UP))
    {
        if (sourceEvent.type == EVENT_JOY_BUTTON_DOWN)
            virtualEvent.type = EVENT_KEY_DOWN;
        else
            virtualEvent.type = EVENT_KEY_UP;

        auto sourceData = sourceEvent.GetData<JoyButtonEventData>();

        auto data = MakeUnique<KeyEventData>();
        data->virt = true;
        data->key = VIRTUAL_JOY(sourceData->button);
        virtualEvent.data = std::move(data);
    }
    else
    {
        virtualEvent.type = EVENT_NULL;
    }

    return virtualEvent;
}

/** Renders the frame and swaps buffers as necessary */
void CApplication::Render()
{
    CProfiler::StartPerformanceCounter(PCNT_RENDER_ALL);
    m_engine->Render();
    CProfiler::StopPerformanceCounter(PCNT_RENDER_ALL);

    CProfiler::StartPerformanceCounter(PCNT_SWAP_BUFFERS);
    if (m_deviceConfig.doubleBuf)
        SDL_GL_SwapWindow(m_private->window);
    CProfiler::StopPerformanceCounter(PCNT_SWAP_BUFFERS);
}

void CApplication::RenderIfNeeded(int updateRate)
{
    m_systemUtils->GetCurrentTimeStamp(m_manualFrameTime);
    long long diff = m_systemUtils->TimeStampExactDiff(m_manualFrameLast, m_manualFrameTime);
    if (diff < 1e9f / updateRate)
    {
        return;
    }
    m_systemUtils->CopyTimeStamp(m_manualFrameLast, m_manualFrameTime);

    Render();
}

void CApplication::SuspendSimulation()
{
    m_simulationSuspended = true;
    GetLogger()->Info("Suspend simulation\n");
}

void CApplication::ResumeSimulation()
{
    m_simulationSuspended = false;
    InternalResumeSimulation();

    GetLogger()->Info("Resume simulation\n");
}

void CApplication::ResetTimeAfterLoading()
{
    InternalResumeSimulation();

    GetLogger()->Trace("Resume simulation on loading\n");
}

void CApplication::InternalResumeSimulation()
{
    m_systemUtils->GetCurrentTimeStamp(m_baseTimeStamp);
    m_systemUtils->CopyTimeStamp(m_curTimeStamp, m_baseTimeStamp);
    m_realAbsTimeBase = m_realAbsTime;
    m_absTimeBase = m_exactAbsTime;
}

bool CApplication::GetSimulationSuspended() const
{
    return m_simulationSuspended;
}

void CApplication::SetSimulationSpeed(float speed)
{
    m_simulationSpeed = speed;

    m_systemUtils->GetCurrentTimeStamp(m_baseTimeStamp);
    m_realAbsTimeBase = m_realAbsTime;
    m_absTimeBase = m_exactAbsTime;

    GetLogger()->Info("Simulation speed = %.2f\n", speed);
}

Event CApplication::CreateUpdateEvent()
{
    if (m_simulationSuspended)
        return Event(EVENT_NULL);

    m_systemUtils->CopyTimeStamp(m_lastTimeStamp, m_curTimeStamp);
    m_systemUtils->GetCurrentTimeStamp(m_curTimeStamp);

    long long absDiff = m_systemUtils->TimeStampExactDiff(m_baseTimeStamp, m_curTimeStamp);
    long long newRealAbsTime = m_realAbsTimeBase + absDiff;
    long long newRealRelTime = m_systemUtils->TimeStampExactDiff(m_lastTimeStamp, m_curTimeStamp);

    // Autocolobot: COLOBOT_FIXED_FRAME: each frame advances a fixed real time instead of the clock's
    // (absDiff counts from the time base, which a speed change or resume resets). Original: the clock.
    if (m_fixedFrameNs > 0)
    {
        newRealRelTime = m_fixedFrameNs;
        newRealAbsTime = m_realAbsTime + m_fixedFrameNs;
        absDiff = newRealAbsTime - m_realAbsTimeBase;
    }

#ifdef __EMSCRIPTEN__
    // Autocolobot web: a hidden tab stops requestAnimationFrame, and on return one frame would
    // advance the game by the whole gap. Cap a frame at 0.1 s real time; the rest of the gap counts
    // as a pause (the time base moves forward, so absolute and relative times stay consistent).
    // Original: no cap. COLOBOT_FRAME_CAP_MS changes it: under 10 frames per second every frame is over 0.1 s and
    // the game ran in slow motion (the duel page sets 250).
    const long long maxRealRelTime = m_frameCapNs;
    if (newRealRelTime > maxRealRelTime)
    {
        newRealRelTime = maxRealRelTime;
        m_systemUtils->CopyTimeStamp(m_baseTimeStamp, m_curTimeStamp);
        m_realAbsTimeBase = m_realAbsTime + maxRealRelTime;
        m_absTimeBase = m_exactAbsTime + static_cast<long long>(m_simulationSpeed * maxRealRelTime);
        absDiff = 0;
        newRealAbsTime = m_realAbsTimeBase;
    }
#endif

    if (newRealAbsTime < m_realAbsTime || newRealRelTime < 0)
    {
        GetLogger()->Error("Fatal error: got negative system counter difference!\n");
        GetLogger()->Error("This should never happen. Please report this error.\n");
        m_eventQueue->AddEvent(Event(EVENT_SYS_QUIT));
        return Event(EVENT_NULL);
    }
    else
    {
        m_realAbsTime = newRealAbsTime;
        m_realRelTime = newRealRelTime;
        if (m_fixedStepNs > 0)
        {
            // Autocolobot: COLOBOT_FIXED_STEP. The frame's game time (real time x speed) goes into an accumulator,
            // and the game advances by as many whole steps as fit (UpdateSimulation runs one stock update per
            // step); the remainder waits for the next frame. So the game is the same at any frame rate: a fast
            // frame may have no step, a slow one several. More than m_fixedStepMax steps in one frame: the rest
            // is dropped, and a machine too slow for the speed runs in slow motion instead of stepping coarser.
            // The game clock is the sum of the steps. Original: the else branch, one step of the frame's time.
            m_fixedStepAcc += static_cast<long long>(static_cast<double>(m_simulationSpeed) * newRealRelTime + 0.5);
            long long steps = m_fixedStepAcc / m_fixedStepNs;
            m_fixedStepAcc -= steps * m_fixedStepNs;
            if (steps > m_fixedStepMax)
            {
                m_fixedStepDropNs += (steps - m_fixedStepMax) * m_fixedStepNs;
                steps = m_fixedStepMax;
            }
            m_fixedSteps = static_cast<int>(steps);
            m_exactRelTime = steps * m_fixedStepNs;
            m_exactAbsTime += m_exactRelTime;
            m_absTime = m_exactAbsTime / 1e9f;
            m_relTime = m_exactRelTime / 1e9f;
        }
        else
        {
            // m_baseTimeStamp is updated on simulation speed change, so this is OK
            m_exactAbsTime = m_absTimeBase + m_simulationSpeed * absDiff;
            m_absTime = (m_absTimeBase + m_simulationSpeed * absDiff) / 1e9f;

            m_exactRelTime = m_simulationSpeed * m_realRelTime;
            m_relTime = (m_simulationSpeed * m_realRelTime) / 1e9f;
        }
    }

    Event frameEvent(EVENT_FRAME);
    frameEvent.rTime = m_relTime;
    m_input->EventProcess(frameEvent);

    return frameEvent;
}

float CApplication::GetSimulationSpeed() const
{
    return m_simulationSpeed;
}

float CApplication::GetAbsTime() const
{
    return m_absTime;
}

long long CApplication::GetExactAbsTime() const
{
    return m_exactAbsTime;
}

long long CApplication::GetRealAbsTime() const
{
    return m_realAbsTime;
}

float CApplication::GetRelTime() const
{
    return m_relTime;
}

long long CApplication::GetExactRelTime() const
{
    return m_exactRelTime;
}

long long CApplication::GetRealRelTime() const
{
    return m_realRelTime;
}

Gfx::DeviceConfig CApplication::GetVideoConfig() const
{
    return m_deviceConfig;
}

void CApplication::GetVideoResolutionList(std::vector<Math::IntPoint> &resolutions, int display) const
{
    resolutions.clear();

    for(int i = 0; i < SDL_GetNumDisplayModes(display); i++)
    {
        SDL_DisplayMode mode;
        SDL_GetDisplayMode(display, i, &mode);
        Math::IntPoint resolution = Math::IntPoint(mode.w, mode.h);

        if (std::find(resolutions.begin(), resolutions.end(), resolution) == resolutions.end())
            resolutions.push_back(resolution);
    }
}

void CApplication::SetDebugModeActive(DebugMode mode, bool active)
{
    if (active)
        m_debugModes |= mode;
    else
        m_debugModes &= (~mode);
}

bool CApplication::IsDebugModeActive(DebugMode mode) const
{
    return (m_debugModes & mode) != 0;
}

bool CApplication::ParseDebugModes(const std::string& str, int& debugModes)
{
    debugModes = 0;

    boost::char_separator<char> sep(",");
    boost::tokenizer<boost::char_separator<char>> tokens(str, sep);
    for (const auto& modeToken : tokens)
    {
        if (modeToken == "sys_events")
        {
            debugModes |= DEBUG_SYS_EVENTS;
        }
        else if (modeToken == "update_events")
        {
            debugModes |= DEBUG_UPDATE_EVENTS;
        }
        else if (modeToken == "app_events")
        {
            debugModes |= DEBUG_APP_EVENTS;
        }
        else if (modeToken == "events")
        {
            debugModes |= DEBUG_EVENTS;
        }
        else if (modeToken == "models")
        {
            debugModes |= DEBUG_MODELS;
        }
        else if (modeToken == "all")
        {
            debugModes = DEBUG_ALL;
        }
        else
        {
            GetLogger()->Error("Invalid debug mode: '%s'\n", modeToken.c_str());
            return false;
        }
    }

    return true;
}

void CApplication::SetMouseMode(MouseMode mode)
{
    m_mouseMode = mode;
    if ((m_mouseMode == MOUSE_SYSTEM) || (m_mouseMode == MOUSE_BOTH))
        SDL_ShowCursor(SDL_ENABLE);
    else
        SDL_ShowCursor(SDL_DISABLE);
}

MouseMode CApplication::GetMouseMode() const
{
    return m_mouseMode;
}

void CApplication::MoveMouse(Math::Point pos)
{
    Math::IntPoint windowPos = m_engine->InterfaceToWindowCoords(pos);
    m_input->MouseMove(windowPos);
    SDL_WarpMouseInWindow(m_private->window, windowPos.x, windowPos.y);
}

std::vector<JoystickDevice> CApplication::GetJoystickList() const
{
    std::vector<JoystickDevice> result;

    int count = SDL_NumJoysticks();

    for (int index = 0; index < count; ++index)
    {
        JoystickDevice device;
        device.index = index;
        device.name = SDL_JoystickNameForIndex(index);
        result.push_back(device);
    }

    return result;
}

JoystickDevice CApplication::GetJoystick() const
{
    return m_joystick;
}

void CApplication::SetJoystickEnabled(bool enable)
{
    m_joystickEnabled = enable;

    if (m_joystickEnabled)
    {
        if (! OpenJoystick())
        {
            m_joystickEnabled = false;
        }
    }
    else
    {
        CloseJoystick();
    }
}

bool CApplication::GetJoystickEnabled() const
{
    return m_joystickEnabled;
}

Language CApplication::GetLanguage() const
{
    return m_language;
}

char CApplication::GetLanguageChar() const
{
    char langChar = 'E';
    switch (m_language)
    {
        default:
        case LANGUAGE_ENV:
        case LANGUAGE_ENGLISH:
            langChar = 'E';
            break;

        case LANGUAGE_CZECH:
            langChar = 'C';
            break;

        case LANGUAGE_GERMAN:
            langChar = 'D';
            break;

        case LANGUAGE_FRENCH:
            langChar = 'F';
            break;

        case LANGUAGE_POLISH:
            langChar = 'P';
            break;

        case LANGUAGE_RUSSIAN:
            langChar = 'R';
            break;

        case LANGUAGE_PORTUGUESE_BRAZILIAN:
            langChar = 'B';
            break;

    }
    return langChar;
}

void CApplication::SetLanguage(Language language)
{
    m_language = language;

    /* Gettext initialization */

    static char envLang[50] = { 0 };
    if (envLang[0] == 0)
    {
        // Get this only at the first call, since this code modifies it
        const char* currentEnvLang = gl_locale_name(LC_MESSAGES, "LC_MESSAGES");
        if (currentEnvLang != nullptr)
        {
            strcpy(envLang, currentEnvLang);
        }
    }

    if (language == LANGUAGE_ENV)
    {
        if (envLang[0] == 0)
        {
            GetLogger()->Error("Failed to get language from environment, setting default language\n");
            m_language = LANGUAGE_ENGLISH;
        }
        else
        {
            GetLogger()->Trace("gl_locale_name: '%s'\n", envLang);

            if (strncmp(envLang,"en",2) == 0)
            {
                m_language = LANGUAGE_ENGLISH;
            }
            else if (strncmp(envLang,"cs",2) == 0)
            {
                m_language = LANGUAGE_CZECH;
            }
            else if (strncmp(envLang,"de",2) == 0)
            {
                m_language = LANGUAGE_GERMAN;
            }
            else if (strncmp(envLang,"fr",2) == 0)
            {
                m_language = LANGUAGE_FRENCH;
            }
            else if (strncmp(envLang,"pl",2) == 0)
            {
                m_language = LANGUAGE_POLISH;
            }
            else if (strncmp(envLang,"ru",2) == 0)
            {
                m_language = LANGUAGE_RUSSIAN;
            }
            else if (strncmp(envLang,"pt",2) == 0)
            {
                m_language = LANGUAGE_PORTUGUESE_BRAZILIAN;
            }
            else
            {
                GetLogger()->Warn("Enviromnent locale ('%s') is not supported, setting default language\n", envLang);
                m_language = LANGUAGE_ENGLISH;
            }
        }
    }

    std::string locale = "";
    switch (m_language)
    {
        default:
            locale = "";
            break;

        case LANGUAGE_CZECH:
            locale = "cs_CZ.utf8";
            break;

        case LANGUAGE_ENGLISH:
            locale = "en_US.utf8";
            break;

        case LANGUAGE_GERMAN:
            locale = "de_DE.utf8";
            break;

        case LANGUAGE_FRENCH:
            locale = "fr_FR.utf8";
            break;

        case LANGUAGE_POLISH:
            locale = "pl_PL.utf8";
            break;

        case LANGUAGE_RUSSIAN:
            locale = "ru_RU.utf8";
            break;

        case LANGUAGE_PORTUGUESE_BRAZILIAN:
            locale = "pt_BR.utf8";
            break;
    }

    std::string langStr = "LANGUAGE=";
    langStr += locale;
    strcpy(m_languageLocale, langStr.c_str());
    putenv(m_languageLocale);
    GetLogger()->Trace("SetLanguage: Set LANGUAGE=%s in environment\n", locale.c_str());

    char* defaultLocale = setlocale(LC_ALL, ""); // Load system locale
    GetLogger()->Debug("Default system locale: %s\n", defaultLocale);
    if (!locale.empty()) // Override system locale?
    {
        setlocale(LC_ALL, locale.c_str());
    }
    setlocale(LC_NUMERIC, "C"); // Force numeric locale to "C" (fixes decimal point problems)
    std::string systemLocale = setlocale(LC_ALL, nullptr); // Get current locale configuration
    GetLogger()->Debug("Setting locale: %s\n", systemLocale.c_str());
    // Update C++ locale
    try
    {
#if defined(_MSC_VER) && defined(_DEBUG)
        // Avoids failed assertion in VS debugger
        throw -1;
#else
        std::locale::global(std::locale(systemLocale.c_str()));
#endif
    }
    catch (...)
    {
        GetLogger()->Warn("Failed to update locale, possibly incorect system configuration. Will fallback to classic locale.\n");
        try
        {
            std::locale::global(std::locale::classic());
        }
        catch (...)
        {
            GetLogger()->Warn("Failed to set classic locale. Something is really messed up in your system configuration. Translations might not work.\n");
        }

        // C locale might still work correctly
        setlocale(LC_ALL, "");
        setlocale(LC_NUMERIC, "C");
    }

    bindtextdomain("colobot", m_pathManager->GetLangPath().c_str());
    bind_textdomain_codeset("colobot", "UTF-8");
    textdomain("colobot");

#ifdef __EMSCRIPTEN__
    // Autocolobot web: English has no catalogue (the texts in the source are English), and this C library then tries
    // to open one for every text it is asked for: 564 failed opens while the duel loads. With the messages' locale
    // "C" it answers with the source text at once. The other categories stay as set above.
    if (m_language == LANGUAGE_ENGLISH)
        setlocale(LC_MESSAGES, "C");
#endif

    GetLogger()->Debug("SetLanguage: Test gettext translation: '%s'\n", gettext("Colobot rules!"));
}

bool CApplication::GetSceneTestMode()
{
    return m_sceneTest;
}

void CApplication::SetTextInput(bool textInputEnabled, int id)
{
    m_textInputEnabled[id] = textInputEnabled;
    bool any = std::any_of(m_textInputEnabled.begin(), m_textInputEnabled.end(), [](std::pair<int, bool> v) { return v.second; });
    if (any)
    {
        SDL_StartTextInput();
    }
    else
    {
        SDL_StopTextInput();
    }
#ifdef __EMSCRIPTEN__
    // Autocolobot web: the page hears when an edit box takes or loses the focus (a phone shows or hides its keyboard).
    static int last = -1;
    if (last != (any ? 1 : 0))
    {
        last = any ? 1 : 0;
        EM_ASM({ if (Module.acwebTextInput) Module.acwebTextInput($0); }, last);
    }
#endif
}

#ifdef __EMSCRIPTEN__
// Autocolobot web: text typed on the page's side (a phone's keyboard, web/index.html) reaches the focused edit box as
// SDL's own text events do. The edit boxes take one byte per event (CEdit::EventProcess), so: one event per ASCII character.
extern "C" EMSCRIPTEN_KEEPALIVE void acweb_text(const char* text);
extern "C" EMSCRIPTEN_KEEPALIVE void acweb_text(const char* text)
{
    for (; text != nullptr && *text != 0; text++)
    {
        if (static_cast<unsigned char>(*text) < 32 || static_cast<unsigned char>(*text) > 126) continue;
        SDL_Event e;
        SDL_zero(e);
        e.type = SDL_TEXTINPUT;
        e.text.text[0] = *text;
        SDL_PushEvent(&e);
    }
}
#endif

void CApplication::PlayForceFeedbackEffect(float strength, int length)
{
    if (m_private->haptic == nullptr) return;

    GetLogger()->Trace("Force feedback! length = %d ms, strength = %.2f\n", length, strength);
    if (SDL_HapticRumblePlay(m_private->haptic, strength, length) != 0)
    {
        GetLogger()->Debug("Failed to play haptic effect: %s\n", SDL_GetError());
    }
}

void CApplication::StopForceFeedbackEffect()
{
    if (m_private->haptic == nullptr) return;
    SDL_HapticRumbleStop(m_private->haptic);
}
