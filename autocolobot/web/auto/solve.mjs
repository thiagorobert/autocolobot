#!/usr/bin/env node
// The headless solve-and-check runner of "Auto" (round 33): plays a level on the Node build of the engine with the
// level's ready-made programs (auto/levels/<level>.txt) and prints won / time. Fixed step and seed: the same result
// on every run (--runs N plays it N times and says whether they agree).
// A level is not won when Auto did what the player could not (round 35): the engine reports a program that asked
// for lift before the winged research (`ACAUTO refused=fly`, held down) and a unit off the ground without it
// (`ACAUTO foul=airborne`); either one makes the level a FOUL here, whatever the end of the game.
//   node solve.mjs --engine <build>/engine/colobot-node.js --data <build>/stage-play/data [--out <dir>]
//                  [--runs 2] [--seed 1] [--seeds 12] [--limit <game-s>] [--spec <file>] [--keep-log] <level>... | --all
// --seeds N plays the level once on each of the seeds 1..N and prints won / tried: a level whose units or enemies
// move at random can win three identical runs on one seed and lose on the next (round 34).
import { spawnSync } from 'node:child_process';
import { readFileSync, readdirSync, mkdirSync, rmSync, writeFileSync } from 'node:fs';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { tmpdir } from 'node:os';

const here = dirname(fileURLToPath(import.meta.url));
const args = process.argv.slice(2);
const opt = { runs: 1, seed: 1, levels: [], out: join(tmpdir(), 'acauto-' + process.pid) };
for (let i = 0; i < args.length; i++) {
  const a = args[i];
  if (a === '--engine') opt.engine = resolve(args[++i]);
  else if (a === '--data') opt.data = resolve(args[++i]);
  else if (a === '--out') opt.out = resolve(args[++i]);
  else if (a === '--runs') opt.runs = +args[++i];
  else if (a === '--seed') opt.seed = +args[++i];
  else if (a === '--seeds') opt.seeds = +args[++i];
  else if (a === '--limit') opt.limit = +args[++i];
  else if (a === '--spec') opt.spec = resolve(args[++i]);
  else if (a === '--keep-log') opt.keep = true;
  else if (a === '--all') opt.levels = readdirSync(join(here, 'levels')).filter(f => f.endsWith('.txt')).map(f => f.slice(0, -4)).sort();
  else opt.levels.push(a);
}
if (!opt.engine || !opt.data || !opt.levels.length) {
  console.error('usage: solve.mjs --engine <colobot-node.js> --data <data dir> [--runs N] [--seed n] [--limit s] <level>... | --all');
  process.exit(2);
}
let bad = 0;
for (const level of opt.levels) {
  const spec = opt.spec || join(here, 'levels', level + '.txt');
  const text = readFileSync(spec, 'utf8');
  const limit = opt.limit || +(/^#\s*limit=(\d+)/m.exec(text) || [0, 600])[1];
  const results = [];
  const plays = opt.seeds || opt.runs;
  for (let run = 1; run <= plays; run++) {
    const seed = opt.seeds ? run : opt.seed;
    const dir = join(opt.out, level, (opt.seeds ? 'seed' : 'run') + run);
    rmSync(dir, { recursive: true, force: true });
    mkdirSync(join(dir, 'save'), { recursive: true });
    const t0 = Date.now();
    const r = spawnSync(process.execPath, [opt.engine, '--runscene', level, '-headless', '--datadir', opt.data,
      '--savedir', 'save', '--loglevel', 'info'], {
      cwd: dir, encoding: 'utf8', maxBuffer: 1 << 28, timeout: 30 * 60 * 1000,
      env: { ...process.env, COLOBOT_FIXED_FRAME: '1/60', COLOBOT_FIXED_STEP: '0.0048828125', COLOBOT_SEED: String(seed),
             COLOBOT_AUTO: spec, COLOBOT_AUTO_LIMIT: String(limit) } });
    const log = (r.stdout || '') + (r.stderr || '');
    writeFileSync(join(dir, 'game.log'), log);
    const m = /ACAUTO result=(\w+) t=([\d.]+)/.exec(log);
    const errors = log.split('\n').filter(l => /script error|ACAUTO error|ACAUTO foul|ACAUTO refused/.test(l));
    const foul = /ACAUTO (foul|refused)=/.test(log);
    results.push({ result: foul ? 'foul' : m ? m[1] : 'crash', t: m ? +m[2] : -1, errors: errors.length, wall: (Date.now() - t0) / 1000,
                   binds: (log.match(/ACAUTO bind/g) || []).length, first: errors[0] });
  }
  if (opt.seeds) {
    const wins = results.filter(r => r.result === 'win');
    const times = [...new Set(wins.map(r => r.t.toFixed(2)))];
    if (wins.length < results.length) bad++;
    console.log(`${level}: seeds ${wins.length}/${results.length} won` +
      (wins.length ? `, t=${times.length === 1 ? times[0] + ' game-s on every seed' : Math.min(...wins.map(r => r.t)).toFixed(2) + '..' + Math.max(...wins.map(r => r.t)).toFixed(2) + ' game-s'}` : '') +
      (wins.length < results.length ? '; not won: ' + results.map((r, i) => r.result === 'win' ? '' : `seed ${i + 1} ${r.result} ${r.t.toFixed(1)}`).filter(Boolean).join(', ') : ''));
    continue;
  }
  const a = results[0];
  const same = results.every(r => r.result === a.result && r.t === a.t);
  const won = a.result === 'win' && same;
  if (!won) bad++;
  console.log(`${level}: ${a.result === 'win' ? 'WON' : a.result.toUpperCase()} t=${a.t.toFixed(2)} game-s` +
    ` (limit ${limit}, units ${a.binds}, script errors ${a.errors}, ${a.wall.toFixed(0)} s real)` +
    (opt.runs > 1 ? `; ${opt.runs} runs ${same ? 'identical' : 'DIFFER: ' + results.map(r => r.result + ' ' + r.t).join(', ')}` : '') +
    (a.first ? `\n   ${a.first.slice(0, 300)}` : ''));
}
if (!opt.keep) { /* logs stay under --out for a look; the default --out is a temp dir */ }
process.exit(bad ? 1 : 0);
