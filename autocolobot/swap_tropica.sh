#!/bin/bash
# Switch back to Tropica3
SCENE=/tmp/colobot-install/share/games/colobot/levels/missions/chapter003/level003
SAVE=/home/thiago/.local/share/colobot/savegame/thiago/saveTropica3

# Restore original scene
cp "$SCENE/scene_original.txt" "$SCENE/scene.txt"

# Restore original save
cp /workspace/autocolobot/autocolobot/saves/original/saveTropica3/data.sav "$SAVE/data.sav"

# Sync scripts
cp /workspace/autocolobot/autocolobot/savegame/thiago/program/l.txt "$SAVE/../saveTropica3/prog002003.txt"
cp /workspace/autocolobot/autocolobot/savegame/thiago/program/b.txt "$SAVE/../saveTropica3/prog003002.txt"
python3 -c "
import sys; sys.path.insert(0, '/workspace/autocolobot/autocolobot/src')
import hypothesis; s = hypothesis.current()[0]
hypothesis.write_settings(s, '$SAVE/prog002002.txt')
"
echo "Switched to TROPICA3"
