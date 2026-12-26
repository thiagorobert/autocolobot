#!/usr/bin/env bash
# Install the code battle into its OWN save dir (PhysFS search order: --savedir first, then mods, then the
# datadir), so nothing in the shared datadir or in ~/.local/share/colobot (the volcano save) changes:
#   $CB_SAVEDIR/savegame/thiago/saveTropica3/data.sav      <- saves/<variant>/data.sav
#   $CB_SAVEDIR/ai/cb_*.txt                                 <- ai/cb_*.txt   (script1= and factory() programs)
#                                                              + ai/shared/cb_lof.txt + cb_range.txt + cb_aim.txt + cb_btime.txt
#                                                                appended to the ground shooters
#                                                              + ai/shared/cb_flee.txt appended to the bases
#                                                              + (12-22) ai/shared/cb_drive.txt and cb_eco.txt appended to the bases
#                                                              + ai/shared/cb_fodelay.txt appended to the bases and the referee
#                                                              + ai/shared/cb_ipf.txt appended to every program
#                                                              + (12-12) cb_c_shooter.txt = the installed cb_a_shooter.txt
#                                                                with the Thieves' log tag (CBC) and entry CB_C_Shooter
#   $CB_SAVEDIR/levels/battles/chapter001/level004/...      <- level/...     (the scene the save selects)
#
#   (12-23) long-<start>-<sides> = the same game on the long map (level005; LONGFIX=0 = without the map's numbers, below)
#   [DRIVE=0|1] [ECO=0|1] [LOF=0|1] [WRECK=<s>] [IPF=<factor>] [AIM=0|1|2] [BTLOG=<n>] [FODELAY=0|1] [SLOPE=0|1] [BANK=0|1] [HOME_=0|1] [UNITCAT=<category>] [OVER=0|1] [ROUTE=0|1] [HEIST=0|1] [THTARGET=1|2]
#   install_cb.sh <stock|quick>-<A1|B1|CA|AC|CB|BC|RA|AR|RB|BR|RC|CR|WA|AW|WB|BW|WC|CW|RW|WR>
#   (A1/B1 = Blitz vs Hawk with Blitz / Hawk as team 1; 12-12: XY = team 1 strategy X vs team 2 strategy Y, C = Thieves)
#   (LOF: line-of-fire mode, default 1; WRECK: wreck decay delay in game-s, 0 = off, unset = the scene's;
#    IPF: the scripts' instructions-per-step factor, unset = cb_ipf.txt's default; AIM: burst-rise aim mode, unset = cb_aim.txt's;
#    BTLOG: log-only burst timing, the first n shoot calls per ground shooter, 0/unset = off;
#    FODELAY: seeded random delay (0-3 s) before each team's first factory order, unset = cb_fodelay.txt's default (1 = on);
#    SLOPE: Blitz's shooter on "target above the gun", 1 = drive to a firing spot, 0 = back off (before), unset = BzSlope()'s;
#    HEIST / THTARGET: (12-12) the Thieves' opening heist on/off (ThHeist()) and its target rule (ThTarget(): 1 = the enemy
#           grabber's own cell first, 2 = loose cells and the PowerPlant's cell only), unset = the file's)
set -eu
HERE=$(cd "$(dirname "$0")/.." && pwd)
VARIANT=${1:?variant: <stock|quick>-<A1|B1|CA|AC|CB|BC|RA|AR|RB|BR|RC|CR|WA|AW|WB|BW|WC|CW|RW|WR>}
RT=${RT:-/workspace/autocolobot-runtime}
SAVEDIR=${CB_SAVEDIR:-$RT/codebattle/save}
[ -f "$HERE/saves/$VARIANT/data.sav" ] || { echo "no save $HERE/saves/$VARIANT/data.sav" >&2; exit 1; }
case "$SAVEDIR" in */codebattle/save) ;; *) echo "refusing: CB_SAVEDIR must end in /codebattle/save ($SAVEDIR)" >&2; exit 1;; esac

SG=$SAVEDIR/savegame/thiago/saveTropica3
LV=$SAVEDIR/levels/battles/chapter001/level004
# (12-23) the long map: a variant named long-<start>-<sides> plays level005 (tools/make_longmap.py, saves from
# make_saves.py --map long); its level goes in beside level004 and the programs get the map's numbers (below)
case "$VARIANT" in long-*) MAP=long; LV5=$SAVEDIR/levels/battles/chapter001/level005 ;; *) MAP=stock ;; esac
mkdir -p "$SG" "$SAVEDIR/ai" "$LV"
# a stale cbot.run (saved execution stacks) or prog*.txt in the save dir would be loaded with the save
rm -f "$SG"/*
cp "$HERE/saves/$VARIANT/data.sav" "$SG/data.sav"
# (12-26, round 50, a trial number, off by default) START_CELLS=<n>: n more full PowerCells lie at each base at the
# start, beside the quick start's one (3 m apart, the same place on both sides). Only a quick start has that row.
if [ -n "${START_CELLS:-}" ] && [ "$START_CELLS" != 0 ]; then
  grep -q 'type=PowerCell id=1009 ' "$SG/data.sav" || { echo "START_CELLS: $VARIANT has no cell row" >&2; exit 1; }
  for k in $(seq 1 "$START_CELLS"); do
    sed -i -E "/type=PowerCell id=([12])009 /{p;s/id=([12])009 pos=11;/id=\\101$k pos=$((11 + 3 * k));/}" "$SG/data.sav"
  done
fi
cp "$HERE"/ai/cb_*.txt "$SAVEDIR/ai/"
# (12-23, int13) CB_AI_OVERLAY=<dir>: its cb_*.txt replace the stock ones in the installed copy. The evolved teams'
# games (tools/evo/evo.py) install evo/ai/ this way: Blitz's two programs with the gene hooks. The hooks cost a few
# instructions, which moved one stock picker game by a second, so the stock games keep the programs without them.
[ -n "${CB_AI_OVERLAY:-}" ] && cp "$CB_AI_OVERLAY"/cb_*.txt "$SAVEDIR/ai/"
# (12-24, int17) The duel's rules (codebattle/rules/README.md). COLOBOT_RULES not set at all = the duel's default set
# (rules/default: flycost with its numbers, outboth); COLOBOT_RULES= (empty) or "none" = the stock rules, and then
# nothing below runs and the installed programs are the stock ones. Whoever runs the game must give the engine the
# same COLOBOT_RULES / COLOBOT_FLY_* (tools/cbrules.py does it for the runners, the page's build for the browser).
if [ -z "${COLOBOT_RULES+x}" ]; then
  while IFS='=' read -r k v; do case "$k" in COLOBOT_RULES|COLOBOT_FLY_DRAIN|COLOBOT_FLY_BUILD|COLOBOT_PHAZER_RESEARCH) export "$k=$v";; esac; done < "$HERE/rules/default"
fi
[ "$COLOBOT_RULES" = none ] && COLOBOT_RULES=
for r in ${COLOBOT_RULES//,/ }; do
  case "$r" in flycost|outboth|towers|latephazer|flylab|mirrormap|flyapart|nopush|buildclean|stand|holdbank) ;; *) echo "COLOBOT_RULES: unknown rule $r (flycost, outboth, towers, latephazer, flylab, mirrormap, flyapart, nopush, buildclean, stand, holdbank)" >&2; exit 1;; esac
done
# flycost (round 24b; the engine's switch): the flyers' program is the copy that knows the drain (rules/ai/cb_b_flyer.txt;
# Rush's and Skyrush's flyers are made from it below).
case ",$COLOBOT_RULES," in *,flycost,*)
  FLYDRAIN=${COLOBOT_FLY_DRAIN:-1}
  case "$FLYDRAIN" in [1-9]|[1-9].[0-9]) ;; *) echo "COLOBOT_FLY_DRAIN must be 1-9.9" >&2; exit 1;; esac
  cp "$HERE/rules/ai/cb_b_flyer.txt" "$SAVEDIR/ai/cb_b_flyer.txt"
  sed -i "s/^float HkDrain() { return 1; }/float HkDrain() { return $FLYDRAIN; }/" "$SAVEDIR/ai/cb_b_flyer.txt" ;;
esac
# (12-25, round 42) the flyers' shared height rule (ai/shared/cb_fly.txt): appended to the flyers' program, from which
# Rush's and Skyrush's and the evolved teams' flyers are made. CALM=0 = the three jet settings as before (FlCalm()).
case "${CALM:-}" in ''|0|1) ;; *) echo "CALM must be 0 or 1" >&2; exit 1;; esac
# TRIM=<m>: the height aimed at is that much under the program's own (FlTrim(); unset = the file's, 1.5).
case "${TRIM:-}" in ''|[0-9]|[0-9].[0-9]) ;; *) echo "TRIM must be 0-9.9" >&2; exit 1;; esac
sed -e "s/^int FlCalm() { return [01]; }/int FlCalm() { return ${CALM:-1}; }/" \
    ${TRIM:+-e "s/^float FlTrim() { return [0-9.]*; }/float FlTrim() { return $TRIM; }/"} \
    "$HERE/ai/shared/cb_fly.txt" >> "$SAVEDIR/ai/cb_b_flyer.txt"
# outboth (round 18): a team is out only when its builder AND its BotFactory are gone. The referee is the copy with
# that rule (rules/ai/cb_referee.txt); it gives a team whose factory stands a new builder, which runs the team's base
# program: the one its first builder has in the save (the evolution's assembler writes its own teams' over these).
case ",$COLOBOT_RULES," in *,outboth,*)
  cp "$HERE/rules/ai/cb_referee.txt" "$SAVEDIR/ai/cb_referee.txt"
  for k in 1 2; do
    b=$(sed -n "s/.* id=${k}001 .*script1=\"\([^\"]*\)\".*/\1/p" "$SG/data.sav")
    [ -n "$b" ] || { echo "outboth: no base program for team $k in the save" >&2; exit 1; }
    sed -i "s/^string RfBase$k() { return \"\"; }/string RfBase$k() { return \"$b\"; }/" "$SAVEDIR/ai/cb_referee.txt"
    grep -q "^string RfBase$k() { return \"$b\"; }" "$SAVEDIR/ai/cb_referee.txt" || { echo "outboth: RfBase$k not set" >&2; exit 1; }
  done ;;
esac
# Blitz's slope rule (12-11, brief-11): SLOPE=0 = on "target above the gun" reverse straight away (before), 1 = drive to a
# firing spot the gun reaches; unset = cb_a_shooter.txt's BzSlope()
SLOPE=${SLOPE:-}
case "$SLOPE" in ''|0|1) ;; *) echo "SLOPE must be 0 or 1" >&2; exit 1;; esac
[ -n "$SLOPE" ] && sed -i "s/^int BzSlope() { return [01]; }/int BzSlope() { return $SLOPE; }/" "$SAVEDIR/ai/cb_a_shooter.txt"
# (12-23, round 28) BANK=0|1: Blitz's shooter on the river bank (BzBank(): 1 = it holds its place while it fires nose up
# on a slope and leaves a flyer alone while it stands nose down; 0 = as before); unset = the file's
case "${BANK:-}" in ''|0|1) ;; *) echo "BANK must be 0 or 1" >&2; exit 1;; esac
[ -n "${BANK:-}" ] && sed -i "s/^int BzBank() { return [01]; } /int BzBank() { return $BANK; } /" "$SAVEDIR/ai/cb_a_shooter.txt"
# (12-23, round 30) UNITCAT=WheeledShooter|TrackedShooter|LeggedShooter: the chassis of the attack units Blitz, the
# Thieves, Rush and Skyrush build (BzUnitCat(), ThUnitCat()). Unset = the files' (WheeledShooter; cb_a_base.txt says why).
# UNITCAT_A, UNITCAT_C, UNITCAT_R, UNITCAT_W set one team's. Rush's first unit is RUSHCAT (TrackedShooter), Skyrush's a
# WingedShooter.
for v in "${UNITCAT:-}" "${UNITCAT_A:-}" "${UNITCAT_C:-}" "${UNITCAT_R:-}" "${UNITCAT_W:-}"; do
  case "$v" in ''|WheeledShooter|TrackedShooter|LeggedShooter) ;; *) echo "UNITCAT* must be WheeledShooter, TrackedShooter or LeggedShooter" >&2; exit 1;; esac
done
UCA=${UNITCAT_A:-${UNITCAT:-}}; UCC=${UNITCAT_C:-${UNITCAT:-}}
[ -n "$UCA" ] && sed -i "s/^int BzUnitCat() { return [A-Za-z]*; }/int BzUnitCat() { return $UCA; }/" "$SAVEDIR/ai/cb_a_base.txt"
[ -n "$UCC" ] && sed -i "s/^int ThUnitCat() { return [A-Za-z]*; }/int ThUnitCat() { return $UCC; }/" "$SAVEDIR/ai/cb_c_base.txt"
# (12-23, round 30) OVER=0|1: the same unit drives on over the river bank before it stops to fire (BzOver(); 0 = before)
case "${OVER:-}" in ''|0|1) ;; *) echo "OVER must be 0 or 1" >&2; exit 1;; esac
[ -n "${OVER:-}" ] && sed -i "s/^int BzOver() { return [01]; } /int BzOver() { return $OVER; } /" "$SAVEDIR/ai/cb_a_shooter.txt"
# ROUTE=0|1: the same unit chooses where to cross by the ground (BzRoute(); 0 = straight at its target, before).
# ROUTEBADW=<n>, ROUTEMAX=<m>: BzRouteBadW(), BzRouteMax()
case "${ROUTE:-}" in ''|0|1) ;; *) echo "ROUTE must be 0 or 1" >&2; exit 1;; esac
[ -n "${ROUTE:-}" ] && sed -i "s/^int BzRoute() { return [01]; } /int BzRoute() { return $ROUTE; } /" "$SAVEDIR/ai/cb_a_shooter.txt"
[ -n "${ROUTEBADW:-}" ] && sed -i "s/^float BzRouteBadW() { return [0-9.]*; } /float BzRouteBadW() { return $ROUTEBADW; } /" "$SAVEDIR/ai/cb_a_shooter.txt"
[ -n "${ROUTEMAX:-}" ] && sed -i "s/^float BzRouteMax() { return [0-9.]*; } /float BzRouteMax() { return $ROUTEMAX; } /" "$SAVEDIR/ai/cb_a_shooter.txt"
# HOME_=0|1 (HOME is the shell's): the same unit when the engine's goto() refuses the way to its PowerStation (BzHome(): 1 = it drives there itself)
case "${HOME_:-}" in ''|0|1) ;; *) echo "HOME_ must be 0 or 1" >&2; exit 1;; esac
[ -n "${HOME_:-}" ] && sed -i "s/^int BzHome() { return [01]; } /int BzHome() { return $HOME_; } /" "$SAVEDIR/ai/cb_a_shooter.txt"
# (12-12, brief-12) the Thieves' heist: HEIST=0|1 (ThHeist()), THTARGET=1|2 (ThTarget()); unset = cb_c_base.txt's
HEIST=${HEIST:-}; THTARGET=${THTARGET:-}
case "$HEIST" in ''|0|1) ;; *) echo "HEIST must be 0 or 1" >&2; exit 1;; esac
case "$THTARGET" in ''|1|2) ;; *) echo "THTARGET must be 1 or 2" >&2; exit 1;; esac
[ -n "$HEIST" ] && sed -i "s/^int ThHeist() { return [01]; }/int ThHeist() { return $HEIST; }/" "$SAVEDIR/ai/cb_c_base.txt"
# (12-22, round 8) HEISTSTOCK=0|1: the heist on the stock start too (ThHeistStock(); unset = the file's, 0)
case "${HEISTSTOCK:-}" in ''|0|1) ;; *) echo "HEISTSTOCK must be 0 or 1" >&2; exit 1;; esac
[ -n "${HEISTSTOCK:-}" ] && sed -i "s/^int ThHeistStock() { return [01]; }/int ThHeistStock() { return $HEISTSTOCK; }/" "$SAVEDIR/ai/cb_c_base.txt"
[ -n "$THTARGET" ] && sed -i "s/^int ThTarget() { return [12]; }/int ThTarget() { return $THTARGET; }/" "$SAVEDIR/ai/cb_c_base.txt"
# shared line-of-fire block (12-09): appended to the ground shooters' programs; LOF=0 = log only ("before")
LOF=${LOF:-1}
case "$LOF" in 0|1) ;; *) echo "LOF must be 0 or 1" >&2; exit 1;; esac
AIM=${AIM:-}
case "$AIM" in ''|0|1|2) ;; *) echo "AIM must be 0, 1 or 2" >&2; exit 1;; esac
BTLOG=${BTLOG:-0}
case "$BTLOG" in [0-9]|[0-9][0-9]|[0-9][0-9][0-9]) ;; *) echo "BTLOG must be 0-999 (shoot calls logged per unit)" >&2; exit 1;; esac
for f in cb_a_shooter.txt cb_b_guard.txt; do
  sed "s/^int LofMode() { return [01]; }/int LofMode() { return $LOF; }/" "$HERE/ai/shared/cb_lof.txt" >> "$SAVEDIR/ai/$f"
  # shared opening range (12-10, brief-07): the guard's 45-m rule, used by both ground shooters (needs cb_lof.txt)
  cat "$HERE/ai/shared/cb_range.txt" >> "$SAVEDIR/ai/$f"
  # shared burst-rise aim compensation (12-10 eve, brief-08 §4): AIM=0 off, 1 targets below the muzzle, 2 every target
  if [ -n "$AIM" ]; then
    sed "s/^int AimRiseMode() { return [0-9]; }/int AimRiseMode() { return $AIM; }/" "$HERE/ai/shared/cb_aim.txt" >> "$SAVEDIR/ai/$f"
  else
    cat "$HERE/ai/shared/cb_aim.txt" >> "$SAVEDIR/ai/$f"
  fi
  # shared burst timing, log only (12-11, brief-09 §3): BTLOG=<n> logs the first n shoot calls per unit (0/unset = off)
  sed "s/^int BtLogN() { return [0-9]*; }/int BtLogN() { return $BTLOG; }/" "$HERE/ai/shared/cb_btime.txt" >> "$SAVEDIR/ai/$f"
done
# shared grabber flee rule (12-10, brief-06): appended to the base programs (each has its own on/off switch; 12-12 + Thieves)
for f in cb_a_base.txt cb_b_base.txt cb_c_base.txt; do
  cat "$HERE/ai/shared/cb_flee.txt" >> "$SAVEDIR/ai/$f"
done
# shared builder driving (12-22, round 4): drGoto() in the bases and the flee block; DRIVE=0 = the engine's goto() as before
DRIVE=${DRIVE:-}
case "$DRIVE" in ''|0|1) ;; *) echo "DRIVE must be 0 or 1" >&2; exit 1;; esac
for f in cb_a_base.txt cb_b_base.txt cb_c_base.txt; do
  if [ -n "$DRIVE" ]; then
    sed "s/^int DrOn() { return [01]; }/int DrOn() { return $DRIVE; }/" "$HERE/ai/shared/cb_drive.txt" >> "$SAVEDIR/ai/$f"
  else
    cat "$HERE/ai/shared/cb_drive.txt" >> "$SAVEDIR/ai/$f"
  fi
done
# (12-23, round 26) SMART=0: the drive as before round 26 (DrSmart(): a circle the goal lies in is no obstacle, a stuck
# drive gives up at once) and the thief as before (ThLoose(): no loose cell while the enemy has a builder to rob)
case "${SMART:-}" in ''|0|1) ;; *) echo "SMART must be 0 or 1" >&2; exit 1;; esac
if [ -n "${SMART:-}" ]; then
  for f in cb_a_base.txt cb_b_base.txt cb_c_base.txt; do
    sed -i "s/^int DrSmart() { return [01]; }/int DrSmart() { return $SMART; }/" "$SAVEDIR/ai/$f"; done
  [ "$SMART" = 0 ] && sed -i "s/^int ThLoose() { return [012]; }/int ThLoose() { return 0; }/" "$SAVEDIR/ai/cb_c_base.txt"
  # ... and the rest of round 26 off too: the sidestep (BzSideAway), the blocked door (BzDoorClear, LofDoor; LofDoor
  # also covers the factory ruin as an obstacle). SMART=0 is the old rules, NOT the old games: 28 of 80 quick games
  # end as int15's reference lines say, the rest differ from about 170 s on (already with the drive change alone;
  # not traced further). For int15's lines, play int15's files.
  if [ "$SMART" = 0 ]; then
    sed -i -e "s/^int BzSideAway() { return 1; }/int BzSideAway() { return 0; }/" \
           -e "s/^int BzDoorClear() { return 1; }/int BzDoorClear() { return 0; }/" \
           -e "s/^int LofDoor() { return 1; }/int LofDoor() { return 0; }/" \
           -e "s/^int BzBank() { return 1; } /int BzBank() { return 0; } /" \
           -e "s/^int BzHome() { return 1; } /int BzHome() { return 0; } /" \
           -e "s/^int BzOver() { return 1; } /int BzOver() { return 0; } /" \
           -e "s/^int BzRoute() { return 1; } /int BzRoute() { return 0; } /" \
           -e "s/^int EcoRuin2() { return 1; } /int EcoRuin2() { return 0; } /" "$SAVEDIR"/ai/cb_*.txt
  fi
fi
# THLOOSE=0|1|2: the thief and a loose enemy cell within reach (ThLoose(): 0 left alone, 1 taken at once, 2 taken unless the
# builder is right there with its back open)
case "${THLOOSE:-}" in ''|0|1|2) ;; *) echo "THLOOSE must be 0, 1 or 2" >&2; exit 1;; esac
[ -n "${THLOOSE:-}" ] && sed -i "s/^int ThLoose() { return [012]; }/int ThLoose() { return $THLOOSE; }/" "$SAVEDIR/ai/cb_c_base.txt"
# DRLOG=1: the drive's CBDR lines (DrLog(); log only, but the lines cost instructions: not for reference games)
[ -n "${DRLOG:-}" ] && for f in cb_a_base.txt cb_b_base.txt cb_c_base.txt; do
  sed -i "s/^int DrLog() { return [01]; }/int DrLog() { return $DRLOG; }/" "$SAVEDIR/ai/$f"; done
# shared production pass (12-22, round 4): ecProduce() in the bases; ECO=0 = each base's old chain of blocking steps
ECO=${ECO:-}
case "$ECO" in ''|0|1) ;; *) echo "ECO must be 0 or 1" >&2; exit 1;; esac
for f in cb_a_base.txt cb_b_base.txt cb_c_base.txt; do
  if [ -n "$ECO" ]; then
    sed "s/^int EcoOn() { return [01]; }/int EcoOn() { return $ECO; }/" "$HERE/ai/shared/cb_eco.txt" >> "$SAVEDIR/ai/$f"
  else
    cat "$HERE/ai/shared/cb_eco.txt" >> "$SAVEDIR/ai/$f"
  fi
done
# (12-22, round 5) GUARD=0: the builders have no answer to a thief (EcoGuard()); THTAIL=0: the thief of round 3;
# AIR=0: nor to a flyer rush (EcoAir()); THLURK=<m>: the thief's shortest waiting distance (ThLurkD());
# HAWKFIRST=0..3: Hawk's first unit on the quick start (HkGuardFirst(): 0 after the PowerPlant, as before round 5; 3 a flyer at once)
GUARD=${GUARD:-}; THTAIL=${THTAIL:-}
case "$GUARD" in ''|0|1) ;; *) echo "GUARD must be 0 or 1" >&2; exit 1;; esac
case "$THTAIL" in ''|0|1) ;; *) echo "THTAIL must be 0 or 1" >&2; exit 1;; esac
if [ -n "$GUARD" ]; then for f in cb_a_base.txt cb_b_base.txt cb_c_base.txt; do
  sed -i "s/^int EcoGuard() { return [01]; }/int EcoGuard() { return $GUARD; }/" "$SAVEDIR/ai/$f"; done; fi
# (12-22, round 8) PREP=0: the bases' old chains as before round 8 (EcoPrep(): no ecTiPrep(), no "cell in the claw first")
case "${PREP:-}" in ''|0|1) ;; *) echo "PREP must be 0 or 1" >&2; exit 1;; esac
if [ -n "${PREP:-}" ]; then for f in cb_a_base.txt cb_b_base.txt cb_c_base.txt; do
  sed -i "s/^int EcoPrep() { return [01]; }/int EcoPrep() { return $PREP; }/" "$SAVEDIR/ai/$f"; done; fi
[ -n "${HAWKFIRST:-}" ] && sed -i "s/^int HkGuardFirst() { return [0-3]; }/int HkGuardFirst() { return $HAWKFIRST; }/" "$SAVEDIR/ai/cb_b_base.txt"
# PADGUARD=0: a flyer lands to recharge even with an enemy gun at the pad, as before round 5 (HkPadGuard())
[ -n "${PADGUARD:-}" ] && sed -i "s/^int HkPadGuard() { return [01]; }/int HkPadGuard() { return $PADGUARD; }/" "$SAVEDIR/ai/cb_b_flyer.txt"
# (12-24, round 38) UNSTUCK=0: as before round 38: a flyer that waits on the ground (rule flycost) sits on the rally
# point, in front of the Converter (HkParkOn()), and the Thieves' builder leaves its motors running after the way home
# from a heist (ThStopHome()). Unset or 1 = the files' (both fixed).
case "${UNSTUCK:-}" in ''|0|1) ;; *) echo "UNSTUCK must be 0 or 1" >&2; exit 1;; esac
if [ "${UNSTUCK:-}" = 0 ]; then
  sed -i "s/^int HkParkOn() { return 1; }/int HkParkOn() { return 0; }/" "$SAVEDIR/ai/cb_b_flyer.txt"
  sed -i "s/^int ThStopHome() { return 1; } /int ThStopHome() { return 0; } /" "$SAVEDIR/ai/cb_c_base.txt"
fi
# (12-24, round 39) UNSTUCK2=0 (or UNSTUCK=0): armed units as before round 39 (cb_lof.txt, LofUnstuck()): no waiting
# beside a taken charging pad (units: LofUnstuck(); builders: cb_drive.txt, DrPad()), no other way round what stops
# a unit, no tower seen from a pad, no look behind when backing off
case "${UNSTUCK2:-}" in ''|0|1) ;; *) echo "UNSTUCK2 must be 0 or 1" >&2; exit 1;; esac
if [ "${UNSTUCK2:-}" = 0 ] || [ "${UNSTUCK:-}" = 0 ]; then
  for f in cb_a_shooter.txt cb_b_guard.txt; do
    sed -i "s/^int LofUnstuck() { return 1; }/int LofUnstuck() { return 0; }/" "$SAVEDIR/ai/$f"; done
  for f in cb_a_base.txt cb_b_base.txt cb_c_base.txt; do
    sed -i "s/^int DrPad() { return 1; }/int DrPad() { return 0; }/" "$SAVEDIR/ai/$f"; done
fi
# (12-24, round 40) FLEEHIT=0: the builder leaves only for a gun within FleeR(), as before round 40 (cb_flee.txt, FleeHit()).
# FINISH=0: armed units go home on the old rule even when the enemy has no builder left (cb_a_shooter.txt, BzFinish()).
case "${FLEEHIT:-}" in ''|0|1) ;; *) echo "FLEEHIT must be 0 or 1" >&2; exit 1;; esac
if [ "${FLEEHIT:-}" = 0 ]; then
  for f in cb_a_base.txt cb_b_base.txt cb_c_base.txt; do
    sed -i "s/^int FleeHit() { return 1; }/int FleeHit() { return 0; }/" "$SAVEDIR/ai/$f"; done
fi
case "${FINISH:-}" in ''|0|1) ;; *) echo "FINISH must be 0 or 1" >&2; exit 1;; esac
if [ "${FINISH:-}" = 0 ]; then
  sed -i "s/^int BzFinish() { return 1; }/int BzFinish() { return 0; }/" "$SAVEDIR/ai/cb_a_shooter.txt"
fi
# (12-25, round 47) FLEE2=0: the builder's flight as round 44 played it (cb_flee.txt, FleeV2()): only teams with the flee
# switch leave, they stand at the back slot, and a build is begun whatever stands around.
case "${FLEE2:-}" in ''|0|1) ;; *) echo "FLEE2 must be 0 or 1" >&2; exit 1;; esac
if [ "${FLEE2:-}" = 0 ]; then
  for f in cb_a_base.txt cb_b_base.txt cb_c_base.txt; do
    sed -i "s/^int FleeV2() { return 1; }/int FleeV2() { return 0; }/" "$SAVEDIR/ai/$f"; done
fi
# (12-26, round 49) FLEE3=0: the builder's flight as round 47 played it (cb_flee.txt, FleeV3(): to its slots, a look a
# second in the bases' waits and every 0.4 s in a drive). DOCKFREE=0: cb_drive.txt's drDock() as before (DrDockFree()).
case "${FLEE3:-}" in ''|0|1) ;; *) echo "FLEE3 must be 0 or 1" >&2; exit 1;; esac
case "${DOCKFREE:-}" in ''|0|1) ;; *) echo "DOCKFREE must be 0 or 1" >&2; exit 1;; esac
for f in cb_a_base.txt cb_b_base.txt cb_c_base.txt; do
  if [ "${FLEE3:-}" = 0 ]; then
    sed -i -e 's/^int FleeV3() { return 1; }/int FleeV3() { return 0; }/' -e 's/^float FleeNap() { return 0.25; }/float FleeNap() { return 1; }/' \
      -e 's/^float FleeWatchT() { return 0.15; }/float FleeWatchT() { return 0.4; }/' "$SAVEDIR/ai/$f"
    grep -q '^int FleeV3() { return 0; }' "$SAVEDIR/ai/$f" || { echo "FLEE3: FleeV3() not found in $f" >&2; exit 1; }
  fi
  if [ "${DOCKFREE:-}" = 0 ]; then
    sed -i 's/^int DrDockFree() { return 1; } /int DrDockFree() { return 0; } /' "$SAVEDIR/ai/$f"
    grep -q '^int DrDockFree() { return 0; } ' "$SAVEDIR/ai/$f" || { echo "DOCKFREE: DrDockFree() not found in $f" >&2; exit 1; }
  fi
done
# PATROL=0: Hawk's guard (and the evolved teams' guards) stands at its post as before round 47 (cb_b_guard.txt, HkPatrol()).
case "${PATROL:-}" in ''|0|1) ;; *) echo "PATROL must be 0 or 1" >&2; exit 1;; esac
if [ "${PATROL:-}" = 0 ]; then
  sed -i "s/^int HkPatrol() { return 1; }/int HkPatrol() { return 0; }/" "$SAVEDIR/ai/cb_b_guard.txt"
fi
# FLEEJINK=<deg>: the zigzag of its legs (0 = straight)
if [ -n "${FLEEJINK:-}" ]; then
  for f in cb_a_base.txt cb_b_base.txt cb_c_base.txt; do
    sed -i "s/^float FleeJink() { return 35; }/float FleeJink() { return ${FLEEJINK}; }/" "$SAVEDIR/ai/$f"; done
fi
# (12-25, round 44) CELLFIRST=0: a unit is ordered with the first Titanium and its cell made from the next, as before
# round 44 (cb_eco.txt, EcoCellFirst()).
case "${CELLFIRST:-}" in ''|0|1) ;; *) echo "CELLFIRST must be 0 or 1" >&2; exit 1;; esac
if [ "${CELLFIRST:-}" = 0 ]; then
  for f in cb_a_base.txt cb_b_base.txt cb_c_base.txt; do
    sed -i "s/^int EcoCellFirst() { return 1; }/int EcoCellFirst() { return 0; }/" "$SAVEDIR/ai/$f"; done
fi
# BUILDSAFE=1 (a trial, off by default: 272 games of the best eight end with 448 builders lost against 456 and the
# same table): a builder does not begin a build while an armed enemy with a cell is within 50 m (cb_eco.txt,
# EcoBuildSafe()).
case "${BUILDSAFE:-}" in ''|0|1) ;; *) echo "BUILDSAFE must be 0 or 1" >&2; exit 1;; esac
if [ "${BUILDSAFE:-}" = 1 ]; then
  for f in cb_a_base.txt cb_b_base.txt cb_c_base.txt; do
    sed -i "s/^int EcoBuildSafe() { return 0; }/int EcoBuildSafe() { return 1; }/" "$SAVEDIR/ai/$f"; done
fi
# FIRSTCELL=1 (a trial, off by default: with it every team opens alike and one flyer team wins 90 % of the table):
# every team gives the start's spare cell to its first unit before it builds the PowerPlant, not only a team with
# the rush opening (cb_eco.txt, EcoFirstCell()).
case "${FIRSTCELL:-}" in ''|0|1) ;; *) echo "FIRSTCELL must be 0 or 1" >&2; exit 1;; esac
if [ "${FIRSTCELL:-}" = 1 ]; then
  for f in cb_a_base.txt cb_b_base.txt cb_c_base.txt; do
    sed -i "s/^int EcoFirstCell() { return 0; }/int EcoFirstCell() { return 1; }/" "$SAVEDIR/ai/$f"; done
fi
# RALLYMATE=0: a flyer waits at the rally point for a second flyer for up to 45 s whether one is in the making or not,
# as before round 44 (cb_b_flyer.txt, HkRallyMate()). Rewritten in every flyer program made further down too.
case "${RALLYMATE:-}" in ''|0|1) ;; *) echo "RALLYMATE must be 0 or 1" >&2; exit 1;; esac
if [ "${RALLYMATE:-}" = 0 ]; then
  sed -i "s/^int HkRallyMate() { return 1; }/int HkRallyMate() { return 0; }/" "$SAVEDIR/ai/cb_b_flyer.txt"
fi
AIR=${AIR:-}
case "$AIR" in ''|0|1) ;; *) echo "AIR must be 0 or 1" >&2; exit 1;; esac
if [ -n "$AIR" ]; then for f in cb_a_base.txt cb_b_base.txt cb_c_base.txt; do
  sed -i "s/^int EcoAir() { return [01]; }/int EcoAir() { return $AIR; }/" "$SAVEDIR/ai/$f"; done; fi
[ -n "${THLURK:-}" ] && sed -i "s/^float ThLurkD() { return [0-9.]*; }/float ThLurkD() { return $THLURK; }/" "$SAVEDIR/ai/cb_c_base.txt"
[ -n "$THTAIL" ] && sed -i "s/^int ThTail() { return [01]; }/int ThTail() { return $THTAIL; }/" "$SAVEDIR/ai/cb_c_base.txt"
# shared first-order delay (12-11, brief-09 §4): both bases (the rule) and the referee (CBSTART fodelay=); FODELAY=0 = off
FODELAY=${FODELAY:-}
case "$FODELAY" in ''|0|1) ;; *) echo "FODELAY must be 0 or 1" >&2; exit 1;; esac
for f in cb_a_base.txt cb_b_base.txt cb_c_base.txt cb_referee.txt; do
  if [ -n "$FODELAY" ]; then
    sed "s/^int FoDelayOn() { return [01]; }/int FoDelayOn() { return $FODELAY; }/" "$HERE/ai/shared/cb_fodelay.txt" >> "$SAVEDIR/ai/$f"
  else
    cat "$HERE/ai/shared/cb_fodelay.txt" >> "$SAVEDIR/ai/$f"
  fi
done
# (round 50, for measurements only) FOD1=<s> FOD2=<s>: the two teams' first-order delays as fixed numbers instead of the
# seed's two draws (0-3 s each). The seed's draws decide many games (README, round 50); with these a game can be played
# with the two delays changed over. Unset = the draws, and the installed files are the same byte for byte.
if [ -n "${FOD1:-}${FOD2:-}" ]; then
  for v in "${FOD1:-}" "${FOD2:-}"; do case "$v" in [0-9]|[0-9].[0-9]|[0-9].[0-9][0-9]|[0-9].[0-9][0-9][0-9]) ;; *) echo "FOD1 and FOD2 must both be set, 0-9.999" >&2; exit 1;; esac; done
  for f in cb_a_base.txt cb_b_base.txt cb_c_base.txt; do
    sed -i "s/^  float dl = rand() \* FoDelayMax();$/  float dl = $FOD2; if (team == 1) dl = $FOD1;/" "$SAVEDIR/ai/$f"
    grep -q "^  float dl = $FOD2; if (team == 1) dl = $FOD1;$" "$SAVEDIR/ai/$f" || { echo "FOD: line not found in $f" >&2; exit 1; }
  done
fi
# shared instructions per step (12-10 eve, brief-08 §3): appended to all six programs (every ipf() is its old value times
# CbIpfFactor()); IPF=<factor> overrides the block's default (IPF=1 = ipf as on master 13b53de)
IPF=${IPF:-}
case "$IPF" in ''|[1-9]|[1-9][0-9]) ;; *) echo "IPF must be an integer factor 1-99" >&2; exit 1;; esac
for f in "$HERE"/ai/cb_*.txt; do
  if [ -n "$IPF" ]; then
    sed "s/^int CbIpfFactor() { return [0-9]*; }/int CbIpfFactor() { return $IPF; }/" "$HERE/ai/shared/cb_ipf.txt" >> "$SAVEDIR/ai/$(basename "$f")"
  else
    cat "$HERE/ai/shared/cb_ipf.txt" >> "$SAVEDIR/ai/$(basename "$f")"
  fi
done
# (12-23) The long map's numbers (MAP=long: a long-* variant). The programs find most things from their own start
# ("home") and the mirror across the river, so they carry over; what follows are the places where a stock-map length
# is written into a program. Each is rewritten in the INSTALLED copy only, for the long map only, so on the stock
# map every installed file stays byte for byte what it was (a knob read through a function would cost instructions
# and move the stock games). mapset fails loudly if a line is no longer there. LONGFIX=0 = none of them (the
# programs as on the stock map: a control). Lengths: SHIFT = 45 m (each base is that much farther from the river),
# and 90 m more of driving home costs a wheeled or tracked bot ~10 % of a cell (measured: 0.11 % per m).
mapset() {   # mapset <file in ai/> <fixed string to find> <replacement>
  python3 -I - "$SAVEDIR/ai/$1" "$2" "$3" <<'PY'
import sys
path, old, new = sys.argv[1:4]
s = open(path, encoding='latin-1').read()
if old not in s:
    sys.exit('install_cb.sh: the long map expects "%s" in %s' % (old, path))
open(path, 'w', encoding='latin-1').write(s.replace(old, new))
PY
}
case "${LONGFIX:-1}" in 0|1) ;; *) echo "LONGFIX must be 0 or 1" >&2; exit 1;; esac
if [ "$MAP" = long ] && [ "${LONGFIX:-1}" = 1 ]; then
  # (round 47) cb_flee.txt's watch: the builders start 85 m from the river
  for f in cb_a_base.txt cb_b_base.txt cb_c_base.txt; do mapset $f 'float FlHomeY() { return 40; }' 'float FlHomeY() { return 85; }'; done
  # Hawk's guard picks its post at the plateau's edge by what it sees of the ground in front of the base: on the
  # stock map that ground is the river (0-16 m from the map's axis, the edge within 10 m of it); here it is 45 m out
  mapset cb_b_guard.txt 'for (float v = hv; v >= 10; v = v - 1)' 'for (float v = hv; v >= 55; v = v - 1)'
  mapset cb_b_guard.txt 'for (float tv = 0; tv <= 16; tv = tv + 8)' 'for (float tv = 45; tv <= 61; tv = tv + 8)'
  # "enough cell to drive home": Hawk's guard ends a raid, the thief ends a heist. (Not Blitz's unit, which goes to
  # recharge below 12 %: it calls the engine's goto(), and that gives up when the station is across the river, on
  # either map, so the unit stands where it is; a higher level only stops its fire sooner. README 4s.)
  mapset cb_b_guard.txt 'float HkRaidBackE() { return 0.3; }' 'float HkRaidBackE() { return 0.4; }'
  mapset cb_c_base.txt 'float ThMinE() { return 0.3; }' 'float ThMinE() { return 0.4; }'
  mapset cb_c_base.txt 'float ThMinENoSt() { return 0.6; }' 'float ThMinENoSt() { return 0.7; }'
  # the thief's way out of and back into its own yard: 11 m in front of home (0.72 x 40 on the stock map)
  mapset cb_c_base.txt 'gate.y = home.y * 0.72;' 'gate.y = home.y * 0.868;'
  mapset cb_c_base.txt 'back.y = home.y * 0.72;' 'back.y = home.y * 0.868;'
  # the builders' thief alarm: an enemy builder within 55 m of our home (the homes' distance less EcoGuardR())
  for f in cb_a_base.txt cb_b_base.txt cb_c_base.txt; do
    mapset $f 'float EcoGuardR() { return 25; }' 'float EcoGuardR() { return 115; }'
  done
fi
# (12-26, round 49) trial rule flylab (the engine's switch, common/acrules.h): no team starts with the flight research.
# Only under the rule: rules/ai/cb_flylab.txt is appended to Blitz's base (Rush and Skyrush are made from it below;
# Hawk's has the research already; the Thieves never fly), and the installed copies learn to research before they
# order a winged robot (tools/flylab_patch.py):
#   every base   ecAirAlarm() (cb_eco.txt: "the enemy flies, our next unit is a flyer") holds only once the research is done
#   Blitz's      the research (bzResearch) when flWant() says so: the next unit is winged (Skyrush's first; an evolved
#                team's plan), or the enemy has a flyer; with the spare cell if one lies at home, else after the PowerPlant
#   Hawk's       it researches right after its PowerPlant (that line was always there); its first unit on the quick
#                start is a guard (HkGuardFirst() 2), not a flyer (3)
# Without the rule nothing here runs and every installed file is what it was.
case ",$COLOBOT_RULES," in *,flylab,*)
  python3 -I "$HERE/tools/flylab_patch.py" "$SAVEDIR/ai" "$HERE/rules/ai/cb_flylab.txt" || exit 1 ;;
esac
# (12-26, round 50) trial rules flyapart (own flyers do not fly into each other) and nopush (a builder does not push
# its own finished unit): tools/fair_patch.py changes the installed programs, only under the rules. buildclean and
# stand are the engine's alone (common/acrules.h), no program knows them.
case ",$COLOBOT_RULES," in *,flyapart,*|*,nopush,*|*,holdbank,*)
  python3 -I "$HERE/tools/fair_patch.py" "$SAVEDIR/ai" "$COLOBOT_RULES" || exit 1 ;;
esac
# (12-12, brief-12) the Thieves' units run Blitz's WheeledShooter program, every switch and shared block included, under
# their own log tag: "CBA unit" -> "CBC unit", CBUNIT side=A -> side=C, entry CB_A_Shooter -> CB_C_Shooter
sed -e 's/"CBA unit /"CBC unit /g' -e 's/CBUNIT side=A /CBUNIT side=C /' -e 's/CB_A_Shooter/CB_C_Shooter/' \
  "$SAVEDIR/ai/cb_a_shooter.txt" > "$SAVEDIR/ai/cb_c_shooter.txt"
# (12-22, round 4) the team "Rush" = Blitz's installed base with BzRush() 1 under its own tag (CBA -> CBR, side=R,
# entry CB_R_Base), and its units = Blitz's shooter with the enemy's builder as first target (BzGrabberW() 12)
sed -e 's/"CBA /"CBR /g' -e 's/, "CBA")/, "CBR")/g' -e 's/side=A strategy=blitz/side=R strategy=rush/' -e 's/CB_A_Base/CB_R_Base/' \
  -e 's/cb_a_shooter\.txt/cb_r_shooter.txt/g' -e 's/^int BzRush() { return 0; }/int BzRush() { return 1; }/' \
  "$SAVEDIR/ai/cb_a_base.txt" > "$SAVEDIR/ai/cb_r_base.txt"
# RUSHOWN=1: on a start without a loose cell Rush's builder gives the unit its own cell (default 0: the unit cannot
# leave the factory past the builder, cb_a_base.txt); RUSHCAT=<category> = R's first unit (default TrackedShooter)
RUSHOWN=${RUSHOWN:-0}
case "$RUSHOWN" in 0|1) ;; *) echo "RUSHOWN must be 0 or 1" >&2; exit 1;; esac
sed -i "s/^int BzRushOwn() { return 0; }/int BzRushOwn() { return $RUSHOWN; }/" "$SAVEDIR/ai/cb_r_base.txt"
sed -e 's/"CBA unit /"CBR unit /g' -e 's/CBUNIT side=A /CBUNIT side=R /' -e 's/CB_A_Shooter/CB_R_Shooter/' \
  -e 's/^float BzGrabberW() { return 3.0; }/float BzGrabberW() { return 12.0; }/' \
  "$SAVEDIR/ai/cb_a_shooter.txt" > "$SAVEDIR/ai/cb_r_shooter.txt"
sed -e 's/"CBB flyer /"CBR flyer /g' -e 's/CBUNIT side=B /CBUNIT side=R /' -e 's/CB_B_Flyer/CB_R_Flyer/' \
  -e 's/^int HkFlRush() { return 0; }/int HkFlRush() { return 1; }/' \
  "$SAVEDIR/ai/cb_b_flyer.txt" > "$SAVEDIR/ai/cb_r_flyer.txt"
# (12-22, round 5) the team "Skyrush" (side letter W) = Rush whose first unit is a WingedShooter (cb_w_flyer.txt)
sed -e 's/"CBR /"CBW /g' -e 's/, "CBR")/, "CBW")/g' -e 's/side=R strategy=rush/side=W strategy=skyrush/' -e 's/CB_R_Base/CB_W_Base/' \
  -e 's/cb_r_shooter\.txt/cb_w_shooter.txt/g' -e 's/cb_r_flyer\.txt/cb_w_flyer.txt/g' \
  -e 's/^int BzRushCat() { return TrackedShooter; }/int BzRushCat() { return WingedShooter; }/' \
  "$SAVEDIR/ai/cb_r_base.txt" > "$SAVEDIR/ai/cb_w_base.txt"
sed -e 's/"CBR unit /"CBW unit /g' -e 's/CBUNIT side=R /CBUNIT side=W /' -e 's/CB_R_Shooter/CB_W_Shooter/' \
  "$SAVEDIR/ai/cb_r_shooter.txt" > "$SAVEDIR/ai/cb_w_shooter.txt"
sed -e 's/"CBR flyer /"CBW flyer /g' -e 's/CBUNIT side=R /CBUNIT side=W /' -e 's/CB_R_Flyer/CB_W_Flyer/' \
  "$SAVEDIR/ai/cb_r_flyer.txt" > "$SAVEDIR/ai/cb_w_flyer.txt"
# (round 30) Rush and Skyrush were written from Blitz's installed base: their own chassis, if asked for
for tw in r:"${UNITCAT_R:-${UNITCAT:-}}" w:"${UNITCAT_W:-${UNITCAT:-}}"; do
  [ -n "${tw#*:}" ] && sed -i "s/^int BzUnitCat() { return [A-Za-z]*; }/int BzUnitCat() { return ${tw#*:}; }/" "$SAVEDIR/ai/cb_${tw%%:*}_base.txt"
done
[ -n "${RUSHCAT:-}" ] && sed -i "s/^int BzRushCat() { return TrackedShooter; }/int BzRushCat() { return $RUSHCAT; }/" "$SAVEDIR/ai/cb_r_base.txt"
cp -r "$HERE/level/levels/battles/chapter001/level004/." "$LV/"
# (round 50, a trial rule, off by default) mirrormap: the short map as its own mirror image (rules/level004, written by
# tools/make_mirrormap.py: Blue's half of the relief copied onto Red's; the resource map stays the stock one). The long map is one already.
case ",$COLOBOT_RULES," in *,mirrormap,*) [ "$MAP" = stock ] && cp "$HERE"/rules/level004/scene.txt "$HERE"/rules/level004/relief.png "$LV/" ;; esac
if [ "$MAP" = long ]; then
  mkdir -p "$LV5"
  cp -r "$HERE/level/levels/battles/chapter001/level005/." "$LV5/"
  LV=$LV5          # WRECK below changes the scene that is played
fi
# wreck decay (12-09, engine scene line "WreckDecay delay=<game-s>"): WRECK=<s> overrides the scene's value,
# WRECK=0 = stock (wrecks of destroyed bots stay for good); unset = whatever scene.txt says
if [ -n "${WRECK:-}" ]; then
  case "$WRECK" in ''|*[!0-9.]*) echo "WRECK must be a number of game-s (0 = off)" >&2; exit 1;; esac
  sed -i '/^WreckDecay /d' "$LV/scene.txt"
  sed -i "/^Level /a WreckDecay delay=$WRECK" "$LV/scene.txt"
fi
echo "installed $VARIANT into $SAVEDIR (rules=${COLOBOT_RULES:-stock}, LOF=$LOF, IPF=${IPF:-default}, AIM=${AIM:-default}, BTLOG=$BTLOG, FODELAY=${FODELAY:-default}, SLOPE=${SLOPE:-default}, HEIST=${HEIST:-default}, THTARGET=${THTARGET:-default}, $(grep -m1 '^WreckDecay ' "$LV/scene.txt" || echo 'no WreckDecay'))"
