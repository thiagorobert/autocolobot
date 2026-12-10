#!/usr/bin/env bash
# Install the code battle into its OWN save dir (PhysFS search order: --savedir first, then mods, then the
# datadir), so nothing in the shared datadir or in ~/.local/share/colobot (the volcano save) changes:
#   $CB_SAVEDIR/savegame/thiago/saveTropica3/data.sav      <- saves/<variant>/data.sav
#   $CB_SAVEDIR/ai/cb_*.txt                                 <- ai/cb_*.txt   (script1= and factory() programs)
#                                                              + ai/shared/cb_lof.txt + cb_range.txt appended to the ground shooters
#                                                              + ai/shared/cb_flee.txt appended to both bases
#   $CB_SAVEDIR/levels/battles/chapter001/level004/...      <- level/...     (the scene the save selects)
#
#   [LOF=0|1] [WRECK=<s>] install_cb.sh <stock-A1|stock-B1|quick-A1|quick-B1>
#   (LOF: line-of-fire mode, default 1; WRECK: wreck decay delay in game-s, 0 = off, unset = the scene's)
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
# shared line-of-fire block (12-09): appended to the ground shooters' programs; LOF=0 = log only ("before")
LOF=${LOF:-1}
case "$LOF" in 0|1) ;; *) echo "LOF must be 0 or 1" >&2; exit 1;; esac
for f in cb_a_shooter.txt cb_b_guard.txt; do
  sed "s/^int LofMode() { return [01]; }/int LofMode() { return $LOF; }/" "$HERE/ai/shared/cb_lof.txt" >> "$SAVEDIR/ai/$f"
  # shared opening range (12-10, brief-07): the guard's 45-m rule, used by both ground shooters (needs cb_lof.txt)
  cat "$HERE/ai/shared/cb_range.txt" >> "$SAVEDIR/ai/$f"
done
# shared grabber flee rule (12-10, brief-06): appended to both base programs (each has its own on/off switch)
for f in cb_a_base.txt cb_b_base.txt; do
  cat "$HERE/ai/shared/cb_flee.txt" >> "$SAVEDIR/ai/$f"
done
cp -r "$HERE/level/levels/battles/chapter001/level004/." "$LV/"
# wreck decay (12-09, engine scene line "WreckDecay delay=<game-s>"): WRECK=<s> overrides the scene's value,
# WRECK=0 = stock (wrecks of destroyed bots stay for good); unset = whatever scene.txt says
if [ -n "${WRECK:-}" ]; then
  case "$WRECK" in ''|*[!0-9.]*) echo "WRECK must be a number of game-s (0 = off)" >&2; exit 1;; esac
  sed -i '/^WreckDecay /d' "$LV/scene.txt"
  sed -i "/^Level /a WreckDecay delay=$WRECK" "$LV/scene.txt"
fi
echo "installed $VARIANT into $SAVEDIR (LOF=$LOF, $(grep -m1 '^WreckDecay ' "$LV/scene.txt" || echo 'no WreckDecay'))"
