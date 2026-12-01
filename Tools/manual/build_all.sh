#!/usr/bin/env bash
# Makes every vehicle's workshop manual, start to finish, into Data/Manuals/<kind>/ (pages + pages.json) for the
# game's shelf of books. Needs Blender as a Python module (pip install bpy), Pillow, g++, node and Playwright.
# Usage: Tools/manual/build_all.sh [kind ...]   (no kinds: every kind in Data/Vehicles/index.json)
set -euo pipefail
cd "$(dirname "$0")/../.."
KINDS=("$@")
if [ ${#KINDS[@]} -eq 0 ]; then
  mapfile -t KINDS < <(python3 -c "import json;print('\n'.join(json.load(open('Data/Vehicles/index.json'))['kinds']))")
fi
for k in "${KINDS[@]}"; do
  echo "== $k"
  python3 Tools/manual/manual_data.py "$k" "build/manual/$k/data.json"
  mkdir -p "build/manual/$k/img"
  # The tools are the same in every book: drawn once (scout), copied to the rest.
  if [ "$k" != scout ] && ls build/manual/scout/img/tool_*.png >/dev/null 2>&1; then
    cp build/manual/scout/img/tool_*.png "build/manual/$k/img/"
  else
    python3 Tools/manual/render_manual.py "build/manual/$k/data.json" "build/manual/$k/img" tool_
  fi
  for what in hero cover side ch_ ex_ job_ upg_; do
    python3 Tools/manual/render_manual.py "build/manual/$k/data.json" "build/manual/$k/img" "$what" > "build/manual/$k/render_$what.log" 2>&1 \
      || { echo "render $what failed for $k (build/manual/$k/render_$what.log)"; exit 1; }
  done
  rm -rf "build/manual/$k/book/img"
  python3 Tools/manual/make_preview.py "build/manual/$k"
  NODE_PATH="${NODE_PATH:-$(npm root -g)}" node Tools/manual/export_pages.js "build/manual/$k/book" "Data/Manuals/$k" 1.5
done
python3 Tools/manual/shelf_list.py
