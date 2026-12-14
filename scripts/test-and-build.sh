#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
python3 -m unittest discover -s tests -v
bash scripts/build-gh.sh
test -s dist/moremem.mod
readelf -h dist/moremem.mod
