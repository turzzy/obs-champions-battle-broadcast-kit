#!/bin/bash
# Makes the installable Stream Deck plugin file (double-click it to install into the Stream Deck app).
# Usage: tools/streamdeck/pack.sh [out-dir]   (default: build_streamdeck)
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
NAME=com.champions-battle-broadcast-kit.deck
OUT="${1:-$HERE/../../build_streamdeck}"
mkdir -p "$OUT"
OUT="$(cd "$OUT" && pwd)"
PROJECT_ROOT="$(cd "$HERE/../.." && pwd)"
STAGE="$(mktemp -d "${TMPDIR:-/tmp}/pbk-streamdeck.XXXXXX")"
trap 'rm -rf "$STAGE"' EXIT

cp -R "$HERE/$NAME.sdPlugin" "$STAGE/"
cp "$PROJECT_ROOT/LICENSE" "$PROJECT_ROOT/THIRD-PARTY-NOTICES.md" "$STAGE/$NAME.sdPlugin/"
# A .streamDeckPlugin file is a zip with the .sdPlugin folder at its root.
(cd "$STAGE" && zip -qr -X "$NAME.streamDeckPlugin" "$NAME.sdPlugin" -x '*.DS_Store')
mv -f "$STAGE/$NAME.streamDeckPlugin" "$OUT/"
echo "$OUT/$NAME.streamDeckPlugin"
