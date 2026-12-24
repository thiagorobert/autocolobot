# watch: a reviewer that looks at a duel for robots doing something dumb (round 27)

`watch.py` records a duel from a built duel page in headless Chrome (no window), asks a model that can see to list
moments where a robot looks wrong, wasteful or stuck, and checks every claim against the game's own unit trace.

```bash
source <build env>            # NODE = the emsdk's node (>= 22); ffmpeg and puppeteer's Chrome on the host
python3 codebattle/tools/watch/watch.py --site $BUILD_DIR/duel --seed 4242 --out /path/outside/git/watch-4242 \
    --query 'variant=quick-A1' --ask claude --detector codebattle/tools/dumb.py
```

- **Off by default.** Without `--ask` it only records (clip.mp4 at 1280x720, clip-small.mp4 at 768x432 and 2 frames/s,
  the trace, contact sheets). `--ask claude` = fresh `claude -p` runs on the contact sheets (Claude plan).
  `--ask astra --yes --ledger <file>` = OpenAI's video model on the small clip (money).
- **Money cap.** `ask.py` books every reply's usage in the ledger and refuses a call when spent + reserve ($3, the
  worst case of one 5-minute clip) would pass the cap ($15 at most, over the whole ledger: keep one ledger).
  A 5-minute clip cost $0.20-0.28 in the trial.
- **Privacy.** Only the recording of our own game page is uploaded, as `clip.mp4`, with `store: false`; the file is
  deleted and checked gone before `ask.py` exits (and expires within the hour anyway). The key is read from
  `~/.config/openai-video-key` inside the script and sent only to api.openai.com. The trace stays on the host.
- **Camera.** `--camera blue` (default) or `red`: a fixed view of that home base; `director`: the page's own camera.
  The fixed view found both of the trial's known cases, the director's only one: it cuts away every 3.5-7 s.
- **The clock.** One second of video is one game-second whatever the host's load (pictures are placed by game time),
  so a reviewer's times can be looked up in the trace directly.

Pieces: `record.mjs` (the recording and the trace), `stills.py` (contact sheets, the Claude run), `ask.py` (the video
model under the cap), `check.py` (what the trace says about each claim: STUCK / IDLE / LOST / MOVING, a reading and
not a verdict), `prompt.txt` (the one prompt: the game, the teams, the kinds of robot, the task; no hints).

What to expect (trial of 12-23, 6 clips, 2 runs each): a reviewer lists 2-8 moments for every clip, never none.
About half are robots the trace confirms as stuck, idle or dithering; a fifth are the programs working as meant
(a builder that does not flee, a flyer that escorts); a fifth cannot be checked from the trace (where shots land);
contradicted by the trace: 0 of 58 (video model), 3 of 66 (Claude on stills). So read the report as a list of leads
sorted by time, and trust the ones that two runs and the trace agree on.
