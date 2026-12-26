// Autocolobot, round 18: trial duel rules, all off by default (COLOBOT_RULES unset: nothing here is used).
//   COLOBOT_RULES=<name>[,<name>...]   the duel page's ?rules= and tools/evo/evo.py --rules set it
//     towers   (not in this tree: branch ac/20261223-duel-antiair) a DefenseTower hurts the robots of an enemy team (stock: its ray only hurts aliens and target bots).
//              It then aims at enemy robots only (not at buildings), within COLOBOT_TOWER_RANGE m (default 50,
//              the stock scope), and each 0.2 s of its 1.5 s ray takes COLOBOT_TOWER_DMG of a robot's shield
//              before the level's magnifyDamage (default 0.0075: with the duel's magnifyDamage=10 a shot takes
//              up to 0.53, two shots a robot, one shot every 5.5 s; stock: an alien dies at once). A cell is
//              still 8 shots. One line per hit in the log: ACTOWER t= tower= team= hit= hteam= shield=.
//     flycost  (round 24b) flyers cost more, two separate numbers, each 1 = stock:
//              COLOBOT_FLY_BUILD=<k>  the BotFactory takes k x 15 s to build a winged robot (stock: 15 s for every robot);
//              COLOBOT_FLY_DRAIN=<k>  a winged robot in the air uses its cell k times as fast, and hovering is charged
//                                     too: in the air it pays k x the stock motor and climb drain plus (k - 1) x 0.005 of
//                                     a cell per second (stock: hovering is free; 0.005/s is the stock cost of full motor).
//              Speed, gun, shield and price are stock. The duel's programs learn the drain at install (FLYDRAIN=<k>).
//     latephazer (round 40) the Phazer comes late: no team starts with the Phazer's research (the duel's "all" cheat gives
//              every other one). A team that wants a PhazerShooter builds a ResearchCenter (one Titanium) and runs the
//              research on a full cell (stock: 30 s; COLOBOT_PHAZER_RESEARCH=<k> = k x 30 s; 0 = no research step:
//              a team has the Phazer while a finished ResearchCenter of its own stands). The programs do it after the
//              PowerPlant stands (tools/evo/evo.py).
//     flylab   (round 49) flying has to be earned, as in the original game: no team starts with the flight research
//              (the duel gave it away: its saves say "DoneResearch bits=0", but autocolobot mode runs the "all" cheat,
//              which sets every research for team 0, and each team starts with a copy of team 0's). A team that wants a
//              winged robot builds a ResearchCenter (one Titanium) and runs the research on a full cell, which it uses
//              up (original: 9 s; COLOBOT_FLY_RESEARCH=<k> = k x 9 s; 0 = no research step and no cell: a team has it
//              for good once a ResearchCenter of its own is finished). Until then its BotFactory refuses winged
//              robots (ERR_BUILD_RESEARCH). The research stays done when the ResearchCenter is lost.
//     buildclean (round 50) a building whose builder is lost while it rises is removed, with the Titanium under it (stock:
//              both stay for good, locked: no radar() returns the building, and the next builder drives against it).
//              One log line each time: ACBUILDCLEAN builder= team= type= building= titanium= x= y=.
//     stand    (round 50) how much a team's BotFactory or its builder (WheeledGrabber) stands, two separate numbers, each
//              1 = stock: COLOBOT_STAND_FACTORY=<k>, COLOBOT_STAND_BUILDER=<k>: every loss of shield is divided by k.
//     mirrormap (round 50) is the installer's alone (codebattle/tools/install_cb.sh): the short map's relief mirrored.
// outboth is in the scripts (codebattle/rules/ai/cb_referee.txt; the engine's part is produce()'s team argument).
// (int17) The duel and the live page set flycost and outboth by default: codebattle/rules/default.
// Log only, any rule set: COLOBOT_KILLLOG=1 writes one ACKILL line per destroyed object (who, by whom).
#pragma once

#include <cstdlib>
#include <string>

inline bool AcRule(const char* name)
{
    static const std::string rules = [] { const char* e = getenv("COLOBOT_RULES"); return "," + std::string(e != nullptr ? e : "") + ","; }();
    return rules.find("," + std::string(name) + ",") != std::string::npos;
}

inline float AcRuleNum(const char* env, float def)
{
    const char* e = getenv(env);
    if (e == nullptr || *e == 0) return def;
    return static_cast<float>(atof(e));
}
