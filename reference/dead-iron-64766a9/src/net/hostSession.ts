import { CONFIG } from '../config';
import { REGION } from '../world/region';
import type { EntityId } from '../core/ids';
import type { Intent } from '../core/intents';
import type { Simulation } from '../sim/simulation';
import type { PlayerPose } from '../sim/world';
import type { ClientMessage, HostMessage } from './protocol';
import type { HostTransport, Link } from './transport';
import { WorkSender, withoutWork } from './workSync';
import { SoftSender, withoutSoft } from './softSync';
import { PlanSender, withoutPlans } from './planSync';
import { netNote } from './netLog';

/**
 * The hosting player's side. The host's simulation is the authority: clients' intents are
 * queued into it (stamped with the sender's player id, so nobody acts as someone else),
 * their poses are written into their player state, and the whole world goes to every client
 * CONFIG.net.rate times a second (its restoration work only as it changes: net/workSync.ts).
 */
export class HostSession {
  private readonly peers = new Map<string, { link: Link; playerId: EntityId }>();
  private pending: Intent[] = [];
  private sinceSend = 0;
  private nextPlayer = 2;
  /** What of the restoration work has gone out (net/workSync.ts): each snapshot carries only its changes. */
  private readonly work = new WorkSender();
  /** What of the soft bodies' shapes has gone out (net/softSync.ts): each snapshot carries only those changed. */
  private readonly soft = new SoftSender();
  /** What of the plan boards' lines has gone out (net/planSync.ts). */
  private readonly plan = new PlanSender();

  constructor(
    private readonly sim: Simulation,
    private readonly transport: HostTransport,
    readonly code: string,
  ) {
    transport.onMessage = (link, msg) => this.receive(link, msg as ClientMessage);
    transport.onDisconnect = (link, why) => this.drop(link, why);
  }

  get playerCount(): number {
    return 1 + this.peers.size;
  }

  private receive(link: Link, msg: ClientMessage): void {
    if (msg.t === 'hello') {
      if (this.peers.has(link.id)) return;
      const playerId = `player-${this.nextPlayer++}`;
      this.sim.addPlayer(playerId, (msg.name || `Player ${this.peers.size + 2}`).slice(0, 16), typeof msg.look === 'number' && Number.isFinite(msg.look) ? Math.abs(Math.floor(msg.look)) : undefined);
      this.peers.set(link.id, { link, playerId });
      netNote(`${this.sim.state.players[playerId]?.name ?? 'A player'} (${playerId}) joined`);
      // (Their network id, so the others know whom to call for voice.)
      this.sim.state.players[playerId].peerId = link.id;
      this.send(link, { t: 'welcome', playerId, world: this.sim.state, place: REGION.name, dig: this.sim.dig.all(), digEpoch: this.sim.dig.epoch });
      return;
    }
    const peer = this.peers.get(link.id);
    if (!peer) return;
    if (msg.t === 'intents') {
      for (const i of msg.intents) this.pending.push({ ...i, playerId: peer.playerId });
    } else if (msg.t === 'pose') {
      if (validPose(msg.pose)) this.sim.setPose(peer.playerId, msg.pose);
    }
  }

  private drop(link: Link, why = 'they left'): void {
    const peer = this.peers.get(link.id);
    if (!peer) return;
    // (Said in words: a player gone from a shared game takes their figure and their seat with them. net/netLog.ts.)
    netNote(`${this.sim.state.players[peer.playerId]?.name ?? 'A player'} (${peer.playerId}) left the game: ${why}`);
    this.sim.removePlayer(peer.playerId);
    this.peers.delete(link.id);
  }

  /** Clients' intents received since the last call (for the host's next sim tick). */
  takeIntents(): Intent[] {
    const out = this.pending;
    this.pending = [];
    return out;
  }

  /** Call every frame: broadcasts a snapshot CONFIG.net.rate times a second. */
  tick(dt: number): void {
    this.sinceSend += dt;
    if (this.sinceSend < 1 / CONFIG.net.rate) return;
    this.sinceSend = 0;
    // (The wheels' presses since the last one go with it, once, to everyone.)
    const dig = this.sim.dig.outbox.splice(0);
    const forgot = this.sim.dig.forgot.splice(0);
    // (The restoration work likewise: the world without it, and the cells changed since the last.)
    const work = this.work.diff(this.sim.state);
    // (And the soft bodies' shapes, only as they change: net/softSync.ts.)
    const soft = this.soft.diff(this.sim.state);
    // (And the plan boards' lines, only those new or gone: net/planSync.ts.)
    const plan = this.plan.diff(this.sim.state);
    const world = withoutPlans(withoutSoft(withoutWork(this.sim.state)));
    const changed = { ...(work.set.length || work.drop.length ? { work } : {}), ...(soft ? { soft } : {}), ...(plan ? { plan } : {}) };
    for (const { link } of this.peers.values()) this.send(link, { t: 'snapshot', world, dig, digEpoch: this.sim.dig.epoch, ...(forgot.length ? { digForgot: forgot } : {}), ...changed });
  }

  private send(link: Link, msg: HostMessage): void {
    link.send(msg);
  }

  close(): void {
    for (const { playerId } of this.peers.values()) this.sim.removePlayer(playerId);
    this.peers.clear();
    this.transport.close();
  }
}

const vec = (v: unknown, n: number) => Array.isArray(v) && v.length === n && v.every(Number.isFinite);

/** A pose from the wire is data from someone else's page: only the shape we expect goes in. */
export function validPose(p: unknown): p is PlayerPose {
  if (!p || typeof p !== 'object') return false;
  const o = p as Record<string, unknown>;
  if (!vec(o.position, 3) || !vec(o.head, 7)) return false;
  for (const k of ['left', 'right']) if (o[k] !== null && o[k] !== undefined && !vec(o[k], 3)) return false;
  for (const k of ['leftQ', 'rightQ']) if (o[k] !== null && o[k] !== undefined && !vec(o[k], 4)) return false;
  if (o.poses !== undefined && !vec(o.poses, 2)) return false;
  // (Their drone, and their place in a seat: the same rule, real numbers only.)
  if (o.drone !== undefined && o.drone !== null && !vec(o.drone, 5)) return false;
  if (o.seat !== undefined) {
    const st = o.seat as Record<string, unknown> | null;
    if (!st || typeof st.truck !== 'string' || !vec(st.head, 7)) return false;
    for (const k of ['left', 'right']) if (st[k] !== null && st[k] !== undefined && !vec(st[k], 3)) return false;
    for (const k of ['leftQ', 'rightQ']) if (st[k] !== null && st[k] !== undefined && !vec(st[k], 4)) return false;
  }
  return true;
}
