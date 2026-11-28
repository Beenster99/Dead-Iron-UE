#!/bin/sh
# Remakes SimTest/Weather/data/dead_iron_weather_gold.json by running Dead Iron's own weather.ts (from
# the untouched snapshot in reference/) in Node 22 (its built-in TypeScript type stripping, no packages).
# The snapshot's files are copied to a scratch folder with the imports given their .ts endings; the map
# (REGION, softnessAt, surfaceAt) is stubbed, since the weather's spells, wetness and spate don't read it.
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
REPO=$(cd "$HERE/../.." && pwd)
REF="$REPO/reference/dead-iron-64766a9/src"
WORK=$(mktemp -d)
mkdir -p "$WORK/src/sim" "$WORK/src/core" "$WORK/src/world"
cp "$REF/sim/weather.ts" "$WORK/src/sim/"
cp "$REF/config.ts" "$WORK/src/"
cp "$REF/core/math.ts" "$WORK/src/core/"
sed -i "s#from '../config'#from '../config.ts'#; s#from '../core/math'#from '../core/math.ts'#; s#from '../world/region'#from '../world/region.ts'#; s#from './terrain'#from './terrain.ts'#" "$WORK/src/sim/weather.ts"
echo "export const REGION = { sizeX: 3000, sizeZ: 3000, trees: [] as number[][] };" > "$WORK/src/world/region.ts"
echo "export const softnessAt = (x: number, z: number) => 0.3; export const surfaceAt = (x: number, z: number) => 0;" > "$WORK/src/sim/terrain.ts"
echo '{"type":"module"}' > "$WORK/package.json"
cp "$HERE/weather_gold.ts" "$WORK/gold.ts"
(cd "$WORK" && node --experimental-strip-types --no-warnings gold.ts) > "$REPO/SimTest/Weather/data/dead_iron_weather_gold.json"
rm -rf "$WORK"
echo "wrote SimTest/Weather/data/dead_iron_weather_gold.json"
