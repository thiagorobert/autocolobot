#!/usr/bin/env bash
# Deploy the web build to thiago.pub/autocolobot (S3 static-website bucket behind CloudFront).
#
#   autocolobot/web/deploy-thiago-pub.sh [--site <build>/site] [--play <build>/play] [--duel <build>/duel]
#                                        [--live <build>/live] [options]
#
# DRY RUN BY DEFAULT: it stages the exact bytes it would upload (in --stage, default <site>/../upload) and
# prints every object with its headers, the exact `aws s3 cp` commands and the CloudFront invalidation. It
# makes no AWS call at all unless --check-remote (read-only `aws s3 ls`) or --apply (uploads + invalidation).
#
# Options:
#   --site DIR          the battle site (build.sh site): goes to s3://<bucket>/<prefix>/
#   --play DIR          the full game (build.sh play): goes to s3://<bucket>/<prefix>/play/
#   --duel DIR          the duel (build.sh duel): goes to s3://<bucket>/<prefix>/duel/
#   --live DIR          the live page (build.sh live): goes to s3://<bucket>/<prefix>/live/. Its second page
#                       (stage.html: the duel page the channel plays its matches in) goes up as a page; the
#                       share image (share.<hash>.jpg) as it is, immutable; stage.json is build metadata.
#                       (at least one of the four; each is optional, and only the given ones are uploaded
#                       and invalidated)
#   --pages-only        upload only the pages (index.html, public-resume.html): for a page-only change whose
#                       hashed files are already published. The hashed files are still staged and listed; with
#                       --check-remote, and always with --apply, each one must already be in the bucket with
#                       the same size, or nothing is uploaded.
#   --bucket NAME       default thiago.pub
#   --prefix PATH       default autocolobot
#   --distribution ID   CloudFront distribution, default EJLT6FMDLT5 (thiago.pub, www.thiago.pub)
#   --stage DIR         where to stage the upload (default: next to --site, "upload")
#   --check-remote      also list what is already under the prefix (read-only: aws s3 ls)
#   --apply             upload and invalidate (only after the human approved the publication)
#
# What gets uploaded (thiago.pub serves an S3 website endpoint; its index document is public-resume.html):
#   - hashed files (colobot.<hash>.wasm/.js/.data, colobot-data.<hash>.js, variants/<v>.<hash>.json; not .jpg, not .mp4:
#     pictures and the trailer go up as they are, immutable too):
#     brotli-compressed (quality 11) with Content-Encoding: br, Cache-Control: public, max-age=31536000,
#     immutable. CloudFront compresses on the fly only some types and only objects of 1-10 MB, so the data
#     pack (application/octet-stream) must be pre-compressed; the rest is too, for the best ratio.
#   - the page twice, as <prefix>/public-resume.html (the bucket's index document, so /<prefix>/ serves it
#     with no CloudFront change; S3 redirects /<prefix> to /<prefix>/) and as <prefix>/index.html (a direct
#     link), text/html, Cache-Control: no-cache, uncompressed (CloudFront compresses HTML itself).
#   The invalidation names only the given sites' pages and redirects: /<prefix>, /<prefix>/ and its two page
#   keys for --site; the same under /<prefix>/play for --play; one wildcard path /<prefix>/duel* for --duel
#   and /<prefix>/live* for --live.
#   Hashed files go first and the pages last, so a page never names a file that isn't there yet. Older
#   hashed files are left in place (a cached old page may still ask for them).
# Content types: .wasm application/wasm, .js text/javascript, .json application/json, .data
# application/octet-stream, .html text/html; charset=utf-8. No COOP/COEP headers are needed (no threads).
#
# Needs: node (brotli), and for --apply/--check-remote the aws CLI with write access to the bucket.
set -euo pipefail

SITE= PLAY= DUEL= LIVE= BUCKET=thiago.pub PREFIX=autocolobot DIST=EJLT6FMDLT5 STAGE= APPLY=0 CHECK=0 PAGES_ONLY=0
while [ $# -gt 0 ]; do
  case $1 in
    --site) SITE=$2; shift 2 ;;
    --play) PLAY=$2; shift 2 ;;
    --duel) DUEL=$2; shift 2 ;;
    --live) LIVE=$2; shift 2 ;;
    --bucket) BUCKET=$2; shift 2 ;;
    --prefix) PREFIX=${2%/}; PREFIX=${PREFIX#/}; shift 2 ;;
    --distribution) DIST=$2; shift 2 ;;
    --stage) STAGE=$2; shift 2 ;;
    --check-remote) CHECK=1; shift ;;
    --pages-only) PAGES_ONLY=1; shift ;;
    --apply) APPLY=1; shift ;;
    --dryrun|--dry-run) APPLY=0; shift ;;
    -h|--help) sed -n '2,48p' "$0"; exit 0 ;;
    *) echo "unknown option $1 (see --help)" >&2; exit 2 ;;
  esac
done
[ -n "$SITE$PLAY$DUEL$LIVE" ] || { echo "at least one of --site, --play, --duel, --live <dir> is required (see --help)" >&2; exit 2; }
for d in ${SITE:+"$SITE"} ${PLAY:+"$PLAY"} ${DUEL:+"$DUEL"} ${LIVE:+"$LIVE"}; do
  [ -f "$d/index.html" ] && [ -f "$d/site.json" ] || { echo "$d is not a build.sh site (no index.html + site.json)" >&2; exit 2; }
done
NODE=${NODE:-$(command -v node || true)}
[ -n "$NODE" ] || { echo "node not found (set NODE=)" >&2; exit 2; }
STAGE=${STAGE:-$(cd "${SITE:-${PLAY:-${DUEL:-$LIVE}}}/.." && pwd)/upload}

echo "== stage: $STAGE"
rm -rf "$STAGE"
mkdir -p "$STAGE"
# Stage <site dir> under <key prefix>: brotli for hashed files, the page as public-resume.html + index.html.
# Writes $STAGE/<key> and appends {key, file, raw, sent, type, encoding, cache} lines to $STAGE/_plan.jsonl.
"$NODE" - "$STAGE" "$PREFIX" "$PAGES_ONLY" "$SITE" "$PLAY" "$DUEL" "$LIVE" <<'JS'
const fs = require('fs'), path = require('path'), zlib = require('zlib');
const [stage, prefix, pagesOnly, site, play, duel, live] = process.argv.slice(2);
const TYPES = { '.wasm': 'application/wasm', '.js': 'text/javascript', '.json': 'application/json',
                '.data': 'application/octet-stream', '.html': 'text/html; charset=utf-8',
                '.ogg': 'audio/ogg', '.bin': 'application/octet-stream', '.jpg': 'image/jpeg', '.mp4': 'video/mp4' };   // the sound pack and the music (build.sh sound)
const IMMUTABLE = 'public, max-age=31536000, immutable';
const plan = [];
function walk(dir, rel = '') {
  let out = [];
  for (const e of fs.readdirSync(path.join(dir, rel), { withFileTypes: true })) {
    const r = rel ? rel + '/' + e.name : e.name;
    if (e.isDirectory()) out = out.concat(walk(dir, r)); else out.push(r);
  }
  return out;
}
function put(key, buf, raw, type, encoding, cache) {
  const file = path.join(stage, key);
  fs.mkdirSync(path.dirname(file), { recursive: true });
  fs.writeFileSync(file, buf);
  const page = type.startsWith('text/html');
  plan.push({ key, file, raw, sent: buf.length, type, encoding, cache, page, skip: pagesOnly === '1' && !page,
              last: page && !key.endsWith('/stage.html') });   // the live page's stage goes up before the page that names it
}
function stageSite(dir, keyPrefix) {
  for (const rel of walk(dir).sort()) {
    if (rel === 'site.json' || rel === 'stage.json') continue;   // build metadata, not served
    const buf = fs.readFileSync(path.join(dir, rel));
    const ext = path.extname(rel);
    const type = TYPES[ext] || 'application/octet-stream';
    if (rel === 'index.html') {
      put(keyPrefix + 'public-resume.html', buf, buf.length, type, '', 'no-cache');
      put(keyPrefix + 'index.html', buf, buf.length, type, '', 'no-cache');
    } else if (rel === 'stage.html') {                         // the live page's stage: a page, under its own name
      put(keyPrefix + rel, buf, buf.length, type, '', 'no-cache');
    } else if (/\.[0-9a-f]{12}\.(jpg|mp4)$/.test(rel)) {       // the share image, the trailer and its pictures: already compressed.
      // (the trailer must go up as it is: a player asks for byte ranges, and a range of a brotli object is not a range of the video)
      put(keyPrefix + rel, buf, buf.length, type, '', IMMUTABLE);
    } else if (/\.[0-9a-f]{12}\.[a-z]+$/.test(rel)) {
      const br = zlib.brotliCompressSync(buf, { params: { [zlib.constants.BROTLI_PARAM_QUALITY]: 11,
                                                          [zlib.constants.BROTLI_PARAM_SIZE_HINT]: buf.length } });
      put(keyPrefix + rel, br, buf.length, type, 'br', IMMUTABLE);
    } else {
      throw new Error('unexpected file (not hashed, not the page): ' + path.join(dir, rel));
    }
  }
}
if (site) stageSite(site, prefix + '/');
if (play) stageSite(play, prefix + '/play/');
if (duel) stageSite(duel, prefix + '/duel/');
if (live) stageSite(live, prefix + '/live/');
plan.sort((a, b) => (a.page - b.page) || (a.last - b.last) || a.key.localeCompare(b.key));   // hashed files first, pages last
fs.writeFileSync(path.join(stage, '_plan.jsonl'), plan.map((p) => JSON.stringify(p)).join('\n') + '\n');
const headers = {};
for (const p of plan) headers[p.key] = Object.assign({ 'Content-Type': p.type, 'Cache-Control': p.cache },
                                                      p.encoding ? { 'Content-Encoding': p.encoding } : {});
fs.writeFileSync(path.join(stage, '_headers.json'), JSON.stringify(headers, null, 1));
JS

echo
echo "== objects (s3://$BUCKET/), in upload order"
"$NODE" -e '
const plan = require("fs").readFileSync(process.argv[1], "utf8").trim().split("\n").map(JSON.parse);
let raw = 0, sent = 0;
let n = 0, skipped = 0;
console.log("%s  %s  %s  %s  %s", "key".padEnd(46), "raw B".padStart(9), "sent B".padStart(9), "Content-Type / Content-Encoding".padEnd(42), "Cache-Control");
for (const p of plan) {
  if (p.skip) skipped++; else { n++; raw += p.raw; sent += p.sent; }
  console.log("%s  %s  %s  %s  %s", p.key.padEnd(46), String(p.raw).padStart(9), p.skip ? "(skip)".padStart(9) : String(p.sent).padStart(9),
              (p.type + (p.encoding ? " / " + p.encoding : "")).padEnd(42), p.cache);
}
console.log("%d objects, %s MB raw, %s MB uploaded", n, (raw / 1e6).toFixed(2), (sent / 1e6).toFixed(2));
if (skipped) console.log("--pages-only: %d hashed objects not uploaded (they must already be in the bucket, same size)", skipped);
' "$STAGE/_plan.jsonl"

# The commands, exactly as --apply runs them.
CMDS=()
while IFS=$'\x1f' read -r file key type enc cache; do   # \x1f: empty fields (no encoding) survive
  c=(aws s3 cp "$file" "s3://$BUCKET/$key" --content-type "$type" --cache-control "$cache" --only-show-errors)
  [ -n "$enc" ] && c+=(--content-encoding "$enc")
  CMDS+=("$(printf '%q ' "${c[@]}")")
done < <("$NODE" -e '
for (const l of require("fs").readFileSync(process.argv[1], "utf8").trim().split("\n")) {
  const p = JSON.parse(l); if (!p.skip) console.log([p.file, p.key, p.type, p.encoding, p.cache].join("\x1f"));
}' "$STAGE/_plan.jsonl")
INVAL=()
[ -n "$SITE" ] && INVAL+=("/$PREFIX" "/$PREFIX/" "/$PREFIX/index.html" "/$PREFIX/public-resume.html")
[ -n "$PLAY" ] && INVAL+=("/$PREFIX/play" "/$PREFIX/play/" "/$PREFIX/play/index.html" "/$PREFIX/play/public-resume.html")
[ -n "$DUEL" ] && INVAL+=("/$PREFIX/duel*")   # one path: /duel, /duel/, its two pages (hashed files are new names)
[ -n "$LIVE" ] && INVAL+=("/$PREFIX/live*")   # /live, /live/, its two pages and stage.html
INV_CMD=(aws cloudfront create-invalidation --distribution-id "$DIST" --paths "${INVAL[@]}")

echo
echo "== upload commands (${#CMDS[@]})"
printf '%s\n' "${CMDS[@]}"
echo
echo "== invalidation (the pages and the redirects only; hashed files are new names)"
printf '%q ' "${INV_CMD[@]}"; echo
echo
echo "== then:${SITE:+ https://thiago.pub/$PREFIX/}${PLAY:+ https://thiago.pub/$PREFIX/play/}${DUEL:+ https://thiago.pub/$PREFIX/duel/}${LIVE:+ https://thiago.pub/$PREFIX/live/}"

# --pages-only: every hashed object the pages name must already be in the bucket, with the staged size.
check_published() {
  local listing
  listing=$(aws s3 ls "s3://$BUCKET/$PREFIX/" --recursive) || { echo "aws s3 ls failed" >&2; return 1; }
  "$NODE" -e '
const fs = require("fs");
const plan = fs.readFileSync(process.argv[1], "utf8").trim().split("\n").map(JSON.parse);
const remote = {};
for (const l of fs.readFileSync(0, "utf8").split("\n")) {
  const m = /^\S+\s+\S+\s+(\d+)\s+(.+)$/.exec(l.trim());
  if (m) remote[m[2]] = Number(m[1]);
}
let bad = 0;
for (const p of plan.filter((p) => p.skip)) {
  const ok = remote[p.key] === p.sent;
  if (!ok) bad++;
  console.log("%s %s (staged %d B, bucket %s)", ok ? "ok     " : "MISSING", p.key, p.sent, p.key in remote ? remote[p.key] + " B" : "none");
}
process.exit(bad ? 1 : 0);
' "$STAGE/_plan.jsonl" <<< "$listing"
}

if [ "$CHECK" = 1 ]; then
  echo
  echo "== already under s3://$BUCKET/$PREFIX/ (read-only listing)"
  aws s3 ls "s3://$BUCKET/$PREFIX/" --recursive || true
  if [ "$PAGES_ONLY" = 1 ]; then
    echo
    echo "== --pages-only: the skipped hashed objects in the bucket"
    check_published || echo "NOT READY: --apply would refuse (hashed objects missing or of another size)"
  fi
fi

if [ "$APPLY" != 1 ]; then
  echo
  echo "DRY RUN: nothing was uploaded or invalidated. Re-run with --apply to publish (needs the human's approval)."
  exit 0
fi

if [ "$PAGES_ONLY" = 1 ]; then
  echo
  echo "== --pages-only: checking that the skipped hashed objects are in the bucket"
  check_published || { echo "refusing to upload the pages: hashed objects missing or of another size" >&2; exit 1; }
fi
echo
echo "== APPLY: uploading ${#CMDS[@]} objects to s3://$BUCKET/ and invalidating $DIST"
for c in "${CMDS[@]}"; do echo "+ $c"; eval "$c"; done
"${INV_CMD[@]}"
echo "done:${SITE:+ https://thiago.pub/$PREFIX/}${PLAY:+ https://thiago.pub/$PREFIX/play/}${DUEL:+ https://thiago.pub/$PREFIX/duel/}${LIVE:+ https://thiago.pub/$PREFIX/live/}"
