#!/bin/bash
# Switch to Volcano Arena
SCENE=/tmp/colobot-install/share/games/colobot/levels/missions/chapter003/level003
SAVE=/home/thiago/.local/share/colobot/savegame/thiago/saveTropica3

# Backup current scene if it's the original
if grep -q "Tropica" "$SCENE/scene.txt" 2>/dev/null; then
  cp "$SCENE/scene.txt" "$SCENE/scene_original.txt"
fi

# Install volcano scene
cp "$SCENE/scene_volcano.txt" "$SCENE/scene.txt"

# Minimal save (no objects — scene provides them)
cat > "$SAVE/data.sav" << SAV
Title text="Volcano Arena"
Version maj=0 min=1
Created date=1710000000
Mission base="missions" chap=3 gametime=0 rank=3
Map zoom=2
DoneResearch bits=7
SAV
echo "Switched to VOLCANO ARENA"
