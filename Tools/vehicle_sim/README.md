# Recording Dead Iron's truck

`record_traces.rec.ts` runs Dead Iron's own TypeScript sim and writes:

- `Data/Sim/Vehicles/<kind>.json` and `_world.json`: the tuning the C++ sim loads;
- `SimTest/Vehicle/data/proving.json`, `proving.bin`, `proving_probes.json`: the proving ground;
- `SimTest/Vehicle/data/traces/*.json`: the driving traces `vehicle_test` replays.

It needs a checkout of Dead Iron at the pinned commit with its packages installed. Dead Iron's repository
is read-only to us: clone it somewhere of your own, never push to it.

```
git clone https://github.com/tartanski-cpu/Dead-Iron dead-iron && cd dead-iron && git checkout 64766a9
npm install --legacy-peer-deps
ln -s "$PWD/node_modules" /path/to/dead-iron-ue/Tools/vehicle_sim/node_modules   # (ignored by git)
DEAD_IRON=$PWD DI_UE=/path/to/dead-iron-ue npx vitest run --config /path/to/dead-iron-ue/Tools/vehicle_sim/vitest.config.ts
```

Then rebuild and run `vehicle_test`. A new drive is one more `record(...)` call: a name, the kind, where
she starts, how long, and a small driver that reads her state each tick and sets her controls; add its
name to `Traces` in `SimTest/Vehicle/vehicle_test.cpp`.

`record_wading.rec.ts` (run by the same command) lays a ford and a pond on the proving ground and records
the wading traces (`SimTest/Vehicle/data/traces/wade_*.json`) and the water itself
(`SimTest/Vehicle/data/wading_water.json`, with probes of Dead Iron's `waterAt`). Docs/VehicleSim.md, "Water".
