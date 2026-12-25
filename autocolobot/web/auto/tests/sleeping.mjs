#!/usr/bin/env node
// sleeping.mjs: Auto leaves a unit alone that still sleeps (proxyActivate), and starts its program when it wakes.
//   node sleeping.mjs --engine <build>/engine/colobot-node.js --data <build>/stage-play/data [--out <dir>]
// Mission 7.5 has a winged orga shooter that sleeps 71 m east of the ship until the unit the player looks at comes
// within 12 m. Two games, the shooter's program replaced by one line that says when it starts:
//   wakes: 7.5's own program otherwise (the astronaut is selected and walks to the shooter): the line comes, and
//          not before the astronaut is there;
//   sleeps: nobody goes there: the line never comes and Auto never binds the shooter.
import { readFileSync, writeFileSync, mkdirSync, readdirSync, statSync } from 'node:fs';
import { spawnSync } from 'node:child_process';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { tmpdir } from 'node:os';

const here = dirname(fileURLToPath(import.meta.url));
const args = process.argv.slice(2);
const opt = { out: join(tmpdir(), 'ac-sleeping-' + process.pid) };
for (let i = 0; i < args.length; i++) {
  if (args[i] === '--engine') opt.engine = resolve(args[++i]);
  else if (args[i] === '--data') opt.data = resolve(args[++i]);
  else if (args[i] === '--out') opt.out = resolve(args[++i]);
}
if (!opt.engine || !opt.data) { console.error('usage: sleeping.mjs --engine <colobot-node.js> --data <data dir> [--out <dir>]'); process.exit(2); }
mkdirSync(opt.out, { recursive: true });

const src = readFileSync(join(here, '../levels/missions705.txt'), 'utf8');
const cut = src.indexOf('@unit WingedOrgaShooter 1');
const says = '@unit WingedOrgaShooter 1\nextern void object::Auto()\n{\n\tmessage("TEST the shooter\'s program starts.");\n\twhile (true) wait(1);\n}\n';
const idle = '@unit Me 1\nextern void object::Auto()\n{\n\twhile (true) wait(1);\n}\n';
const specs = {
  wakes: src.slice(0, cut) + says,
  sleeps: '# limit=120\n' + idle + says,
};

function log(dir) {   // the game log solve.mjs kept under dir
  const found = [];
  const walk = d => { for (const f of readdirSync(d)) { const p = join(d, f); if (statSync(p).isDirectory()) walk(p); else if (f === 'game.log') found.push(p); } };
  walk(dir);
  return readFileSync(found[0], 'utf8');
}
function play(name, limit) {
  const spec = join(opt.out, name + '.txt');
  writeFileSync(spec, specs[name]);
  const out = join(opt.out, name);
  spawnSync(process.execPath, [join(here, '../solve.mjs'), '--engine', opt.engine, '--data', opt.data, '--out', out,
    '--spec', spec, '--limit', String(limit), '--keep-log', 'missions705'], { env: { ...process.env, COLOBOT_UNITTRACE: '1' }, stdio: 'ignore' });
  return log(out);
}
const SHOOTER = /ACAUTO bind type=(\d+) n=1 id=(\d+) t=([\d.]+)/g;
function facts(text) {
  const binds = [...text.matchAll(SHOOTER)].map(m => ({ type: +m[1], id: +m[2], t: +m[3] }));
  const late = binds.filter(b => b.t > 1);                       // (thumper and astronaut are bound at the start)
  const said = /time: ([\d.]+), msg: TEST the shooter's program starts/.exec(text);
  return { binds: binds.length, late, said: said ? +said[1] : null };
}

let ok = true;
const check = (what, pass, detail) => { console.log((pass ? 'ok   ' : 'FAIL ') + what + (detail ? ': ' + detail : '')); if (!pass) ok = false; };

const w = facts(play('wakes', 200));
check('wakes: the shooter is bound late, once', w.late.length === 1, JSON.stringify(w.late));
check('wakes: its program starts then, not before', w.said !== null && w.late.length === 1 && w.said >= w.late[0].t && w.said - w.late[0].t < 1, 'said at ' + w.said);
if (w.late.length === 1) {
  // where the astronaut (type 300, id 1) was at that time: within the wake-up distance (12 m) of the shooter at (71, 11)
  const wake = play('wakes', 200).split('\n').filter(l => / ACTR /.test(l) && /type=300 /.test(l))
    .map(l => ({ t: +/t=([\d.]+)/.exec(l)[1], x: +/x=(-?[\d.]+)/.exec(l)[1], y: +/y=(-?[\d.]+)/.exec(l)[1] }))
    .filter(p => p.t <= w.late[0].t).pop();
  const d = wake ? Math.hypot(wake.x - 71, wake.y - 11) : NaN;
  check('wakes: the astronaut is within 12.5 m of it then', d < 12.5, 'astronaut ' + d.toFixed(1) + ' m from the shooter at ' + w.late[0].t + ' game-s');
}
const s = facts(play('sleeps', 120));
check('sleeps: Auto never binds the shooter in 120 game-s', s.late.length === 0 && s.binds >= 1, 'binds ' + s.binds);
check('sleeps: its program never starts', s.said === null);
console.log(ok ? 'sleeping: pass' : 'sleeping: FAIL');
process.exit(ok ? 0 : 1);
