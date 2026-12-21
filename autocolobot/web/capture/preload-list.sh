#!/bin/bash
# preload-list.sh <built duel site> <work dir> [variants...]: play each variant of the duel to its end (seed 1001,
# fast) and print what the engine loaded from a file after the level had loaded (its ACPRELOAD-MISS log lines), as
# lines for web/preload-duel.txt. With the list in the pack a second run prints nothing.
#   NODE=<node 22+> (default: node)
set -euo pipefail
site=$1; work=$2; shift 2
here=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$work"
for v in "${@:-quick-A1 quick-B1 quick-CA quick-BC stock-A1}"; do
  for vv in $v; do
    "${NODE:-node}" "$here/capture.mjs" --site "$site" --out "$work/$vv" --no-shots --fps off --seek 8 --to-end --timeout 900 \
      --query "quality=high&variant=$vv" > "$work/$vv.log" 2>&1 || { tail -3 "$work/$vv.log" >&2; exit 1; }
    grep -o "ACPRELOAD-MISS .*" "$work/$vv/console.log" | sed 's/^ACPRELOAD-MISS //' || true
  done
done | sort -u
