# Recording Dead Iron's recovery

`record_recovery.rec.ts` runs Dead Iron's own TypeScript sim and writes:

- `Data/Sim/Recovery/kit.json`: the recovery kit's tuning (Dead Iron `CONFIG.kit` and the anchors' heights);
- `SimTest/Recovery/data/proving_anchors.json`: the proving ground's posts and trees;
- `SimTest/Recovery/data/traces/*.json`: the recovery traces `recovery_test` replays.

It needs a checkout of Dead Iron at the pinned commit with its packages installed (a copy of
`reference/dead-iron-64766a9` works: it is that commit). Dead Iron's repository is read-only to us.

```
cp -r reference/dead-iron-64766a9 /tmp/dead-iron && cd /tmp/dead-iron && npm install --legacy-peer-deps
ln -s /tmp/dead-iron/node_modules /path/to/dead-iron-ue/Tools/recovery_sim/node_modules   # (ignored by git)
DEAD_IRON=/tmp/dead-iron DI_UE=/path/to/dead-iron-ue npx vitest run --config /path/to/dead-iron-ue/Tools/recovery_sim/vitest.config.ts
```

The loop is Dead Iron `Simulation.step`'s truck part only (ropes, each truck's four small steps with
the planks and the other trucks, then the kit); what a player does by hand is an action at a tick,
done as Dead Iron's `simulation.ts` does it (its private hook methods are copied in the recorder).
A new scene is one more `record({...})` call; add its name to `Traces` in
`SimTest/Recovery/recovery_test.cpp`.
