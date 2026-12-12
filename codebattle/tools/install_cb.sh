#!/usr/bin/env bash
# Install the code battle into its OWN save dir (PhysFS search order: --savedir first, then mods, then the
# datadir), so nothing in the shared datadir or in ~/.local/share/colobot (the volcano save) changes:
#   $CB_SAVEDIR/savegame/thiago/saveTropica3/data.sav      <- saves/<variant>/data.sav
#   $CB_SAVEDIR/ai/cb_*.txt                                 <- ai/cb_*.txt   (script1= and factory() programs)
#                                                              + ai/shared/cb_lof.txt + cb_range.txt + cb_aim.txt + cb_btime.txt
#                                                                appended to the ground shooters
#                                                              + ai/shared/cb_flee.txt appended to both bases
#                                                              + ai/shared/cb_fodelay.txt appended to both bases and the referee
#                                                              + ai/shared/cb_ipf.txt appended to all six programs
#   $CB_SAVEDIR/levels/battles/chapter001/level004/...      <- level/...     (the scene the save selects)
#
#   [LOF=0|1] [WRECK=<s>] [IPF=<factor>] [AIM=0|1|2] [BTLOG=<n>] [FODELAY=0|1] [SLOPE=0|1] install_cb.sh <stock-A1|stock-B1|quick-A1|quick-B1>
#   (LOF: line-of-fire mode, default 1; WRECK: wreck decay delay in game-s, 0 = off, unset = the scene's;
#    IPF: the scripts' instructions-per-step factor, unset = cb_ipf.txt's default; AIM: burst-rise aim mode, unset = cb_aim.txt's;
#    BTLOG: log-only burst timing, the first n shoot calls per ground shooter, 0/unset = off;
#    FODELAY: seeded random delay (0-3 s) before each team's first factory order, unset = cb_fodelay.txt's default (1 = on);
#    SLOPE: Blitz's shooter on "target above the gun", 1 = drive to a firing spot, 0 = back off (before), unset = BzSlope()'s)
set -eu
HERE=$(cd "$(dirname "$0")/.." && pwd)
VARIANT=${1:?variant: stock-A1 stock-B1 quick-A1 quick-B1}
RT=${RT:-/workspace/autocolobot-runtime}
SAVEDIR=${CB_SAVEDIR:-$RT/codebattle/save}
[ -f "$HERE/saves/$VARIANT/data.sav" ] || { echo "no save $HERE/saves/$VARIANT/data.sav" >&2; exit 1; }
case "$SAVEDIR" in */codebattle/save) ;; *) echo "refusing: CB_SAVEDIR must end in /codebattle/save ($SAVEDIR)" >&2; exit 1;; esac

SG=$SAVEDIR/savegame/thiago/saveTropica3
LV=$SAVEDIR/levels/battles/chapter001/level004
mkdir -p "$SG" "$SAVEDIR/ai" "$LV"
# a stale cbot.run (saved execution stacks) or prog*.txt in the save dir would be loaded with the save
rm -f "$SG"/*
cp "$HERE/saves/$VARIANT/data.sav" "$SG/data.sav"
cp "$HERE"/ai/cb_*.txt "$SAVEDIR/ai/"
# Blitz's slope rule (12-11, brief-11): SLOPE=0 = on "target above the gun" reverse straight away (before), 1 = drive to a
# firing spot the gun reaches; unset = cb_a_shooter.txt's BzSlope()
SLOPE=${SLOPE:-}
case "$SLOPE" in ''|0|1) ;; *) echo "SLOPE must be 0 or 1" >&2; exit 1;; esac
[ -n "$SLOPE" ] && sed -i "s/^int BzSlope() { return [01]; }/int BzSlope() { return $SLOPE; }/" "$SAVEDIR/ai/cb_a_shooter.txt"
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
# shared grabber flee rule (12-10, brief-06): appended to both base programs (each has its own on/off switch)
for f in cb_a_base.txt cb_b_base.txt; do
  cat "$HERE/ai/shared/cb_flee.txt" >> "$SAVEDIR/ai/$f"
done
# shared first-order delay (12-11, brief-09 §4): both bases (the rule) and the referee (CBSTART fodelay=); FODELAY=0 = off
FODELAY=${FODELAY:-}
case "$FODELAY" in ''|0|1) ;; *) echo "FODELAY must be 0 or 1" >&2; exit 1;; esac
for f in cb_a_base.txt cb_b_base.txt cb_referee.txt; do
  if [ -n "$FODELAY" ]; then
    sed "s/^int FoDelayOn() { return [01]; }/int FoDelayOn() { return $FODELAY; }/" "$HERE/ai/shared/cb_fodelay.txt" >> "$SAVEDIR/ai/$f"
  else
    cat "$HERE/ai/shared/cb_fodelay.txt" >> "$SAVEDIR/ai/$f"
  fi
done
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
cp -r "$HERE/level/levels/battles/chapter001/level004/." "$LV/"
# wreck decay (12-09, engine scene line "WreckDecay delay=<game-s>"): WRECK=<s> overrides the scene's value,
# WRECK=0 = stock (wrecks of destroyed bots stay for good); unset = whatever scene.txt says
if [ -n "${WRECK:-}" ]; then
  case "$WRECK" in ''|*[!0-9.]*) echo "WRECK must be a number of game-s (0 = off)" >&2; exit 1;; esac
  sed -i '/^WreckDecay /d' "$LV/scene.txt"
  sed -i "/^Level /a WreckDecay delay=$WRECK" "$LV/scene.txt"
fi
echo "installed $VARIANT into $SAVEDIR (LOF=$LOF, IPF=${IPF:-default}, AIM=${AIM:-default}, BTLOG=$BTLOG, FODELAY=${FODELAY:-default}, SLOPE=${SLOPE:-default}, $(grep -m1 '^WreckDecay ' "$LV/scene.txt" || echo 'no WreckDecay'))"
