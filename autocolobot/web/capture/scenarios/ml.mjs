// A real phone, the ladder's memory of a rung that proved too heavy (round 9): a quiet level is left alone for
// `secs` seconds (hash #secs=, default 150) and the rung, the bars and the ladder's steps are read every 5 s; the
// stored bars (localStorage acweb.ladder) at the start and at the end. One visit: at most one climb to a rung and one
// fall from it. The next visit: the bar is there from the start and the rung is not tried.
export default async function (h) {
  const out = { samples: [] };
  const read = () => h.ev("JSON.stringify({ t: Math.round(performance.now() / 1000), rung: acweb.rung, size: acweb.size, barred: acweb.ladderBarred.map(Number).join(''), steps: acweb.autoQuality.length })");
  const secs = Number(await h.ev("(/secs=(\\d+)/.exec(location.hash) || [0, 150])[1]"));
  out.storeBefore = await h.ev("localStorage.getItem('acweb.ladder')");
  out.preset = await h.ev('acweb.preset');
  await h.sleep(3000);
  const fsb = await h.ev('(function () { const r = document.getElementById("turnFs").getBoundingClientRect(); return { x: r.left + r.width / 2, y: r.top + r.height / 2, w: r.width }; })()');
  if (fsb.w > 0) { await h.tapAt(fsb.x, fsb.y); await h.sleep(3000); }
  let last = '';
  for (let i = 0; i * 5 < secs; i++) {
    const s = await read();
    if (s.replace(/"t":\d+,/, '') !== last) { out.samples.push(s); h.log('ladder', s); last = s.replace(/"t":\d+,/, ''); }
    await h.sleep(5000);
  }
  out.steps = await h.ev("JSON.stringify(acweb.autoQuality.map(function (q) { return q.t + ' s ' + q.step.slice(0, 60) + ' (' + q.frameMs + ' ms' + (q.why ? ', ' + String(q.why).slice(0, 40) : '') + ')'; }))");
  out.storeAfter = await h.ev("localStorage.getItem('acweb.ladder')");
  out.barred = await h.ev("acweb.ladderBarred.map(Number).join('')");
  h.log('steps', out.steps); h.log('store', out.storeBefore, '->', out.storeAfter);
  await h.shot('end');
  return out;
}
