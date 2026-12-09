#!/usr/bin/env bash
# Install the code battle into its OWN save dir (PhysFS search order: --savedir first, then mods, then the
# datadir), so nothing in the shared datadir or in ~/.local/share/colobot (the volcano save) changes:
#   $CB_SAVEDIR/savegame/thiago/saveTropica3/data.sav      <- saves/<variant>/data.sav
#   $CB_SAVEDIR/ai/cb_*.txt                                 <- ai/cb_*.txt   (script1= and factory() programs)
#                                                              + ai/shared/cb_lof.txt appended to the ground shooters
#   $CB_SAVEDIR/levels/battles/chapter001/level004/...      <- level/...     (the scene the save selects)
#
#   [LOF=0|1] install_cb.sh <stock-A1|stock-B1|quick-A1|quick-B1>     (LOF: line-of-fire mode, default 1)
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
done
cp -r "$HERE/level/levels/battles/chapter001/level004/." "$LV/"
echo "installed $VARIANT into $SAVEDIR"
