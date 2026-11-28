/**
 * Multiplayer messages (peer-to-peer, one player hosts; Workboat World's pattern, by way of
 * Big Timber).
 *
 *   client -> host   hello     { name, look, build }  on connect
 *   host -> client   welcome   { playerId, world }    your id + the whole world
 *   client -> host   intents   { intents }            everything you do to a truck or a tool
 *   client -> host   pose      { pose }               ~20 Hz: head and hands, for your figure
 *   host -> client   snapshot  { world }              ~20 Hz: the authoritative world
 *
 * The ground's memory of the wheels (sim/dig.ts) is too big to send whole each time: `welcome`
 * carries all of it once (`dig`), and each `snapshot` only the presses made since the last
 * (`dig`: x and z in centimetres and a depth, three numbers each) and the map's `digEpoch`,
 * which changes when the host starts a new game and the ground is as surveyed again.
 * `digForgot`: the tiles of old ruts that have weathered away since the last snapshot.
 * Restoration work (run 3) the same way: whole in `welcome`'s world, and in each `snapshot`
 * the world without it and `work`, the cells changed since the last (net/workSync.ts).
 * A soft body's shape (`TruckState.soft`) likewise: `soft`, the trucks' shapes changed since the
 * last snapshot (net/softSync.ts). The plan boards' lines likewise: `plan`, the lines new or gone
 * since the last (net/planSync.ts).
 *
 * The host runs the simulation exactly as in single player. Clients don't simulate: they
 * draw the host's snapshots a little in the past, blended between the two either side of
 * that moment, and send intents and poses. All payloads are plain JSON.
 */
import type { EntityId } from '../core/ids';
import type { Intent } from '../core/intents';
import type { PlayerPose, WorldState } from '../sim/world';
import type { WorkDelta } from './workSync';
import type { SoftDelta } from './softSync';
import type { PlanDelta } from './planSync';

export type ClientMessage = { t: 'hello'; name: string; look?: number; build?: string } | { t: 'intents'; intents: Intent[] } | { t: 'pose'; pose: PlayerPose };
export type HostMessage = { t: 'welcome'; playerId: EntityId; world: WorldState; place?: string; dig: [number, number[]][]; digEpoch: number } | { t: 'snapshot'; world: WorldState; dig: number[]; digEpoch: number; digForgot?: number[]; work?: WorkDelta; soft?: SoftDelta; plan?: PlanDelta };
