import { CONFIG } from '../config';
import { DigMap } from '../sim/dig';
import type { EntityId } from '../core/ids';
import type { Intent } from '../core/intents';
import type { PlayerPose, WorldState } from '../sim/world';
import type { HostMessage } from './protocol';
import type { ClientTransport } from './transport';
import { WorkReceiver } from './workSync';
import { SoftReceiver } from './softSync';
import { PlanReceiver } from './planSync';
import { netNote } from './netLog';

interface Snapshot {
  world: WorldState;
  /** Local receive time (s). */
  recv: number;
}

/**
 * The joining player's side: says hello, receives its player id and the host's snapshots,
 * and keeps a short buffer of them to draw ~CONFIG.net.interpDelay in the past, interpolated.
 */
export class ClientSession {
  status: 'connecting' | 'connected' | 'closed' = 'connecting';
  closeReason = '';
  playerId: EntityId | null = null;
  private readonly snapshots: Snapshot[] = [];
  private offset: number | null = null;
  onWelcome: (playerId: EntityId, world: WorldState) => void = () => {};
  /** The place the host's game is on (its name), to check it is the one this player has made. */
  hostPlace: string | null = null;
  /** This player's copy of the ground's memory of the wheels (sim/dig.ts), kept in step with the host's. */
  readonly dig = new DigMap();
  /** This player's copy of the restoration work (net/workSync.ts), put back into each snapshot. */
  private readonly work = new WorkReceiver();
  /** This player's copy of the soft bodies' shapes (net/softSync.ts), put back into each snapshot. */
  private readonly soft = new SoftReceiver();
  /** This player's copy of the plan boards' lines (net/planSync.ts), put back into each snapshot. */
  private readonly plan = new PlanReceiver();
  onClosed: (reason: string) => void = () => {};

  constructor(
    private readonly transport: ClientTransport,
    name: string,
    look: number,
    private readonly now: () => number = () => performance.now() / 1000,
    build?: string,
  ) {
    transport.onOpen = () => transport.send({ t: 'hello', name, look, ...(build ? { build } : {}) });
    transport.onMessage = (m) => this.receive(m as HostMessage);
    transport.onClose = (reason) => {
      if (this.status === 'closed') return;
      this.status = 'closed';
      this.closeReason = reason;
      this.onClosed(reason);
    };
  }

  private receive(msg: HostMessage): void {
    if (msg.t === 'welcome') {
      this.playerId = msg.playerId;
      this.status = 'connected';
      this.work.load(msg.world);
      this.soft.load(msg.world);
      this.plan.load(msg.world);
      this.push(msg.world);
      this.hostPlace = msg.place ?? null;
      this.dig.load(msg.dig ?? [], msg.digEpoch ?? 0);
      this.onWelcome(msg.playerId, msg.world);
    } else if (msg.t === 'snapshot') {
      this.work.apply(msg.work);
      this.work.graft(msg.world);
      this.soft.apply(msg.soft);
      this.soft.graft(msg.world);
      this.plan.apply(msg.plan);
      this.plan.graft(msg.world);
      this.push(msg.world);
      // A new game on the host: the ground as surveyed again.
      if (msg.digEpoch !== undefined && msg.digEpoch !== this.dig.epoch) this.dig.load([], msg.digEpoch);
      const d = msg.dig ?? [];
      for (let k = 0; k + 2 < d.length; k += 3) this.dig.apply(d[k], d[k + 1], d[k + 2]);
      // (After the presses: a tile that weathered away on the host is its oldest, pressed long before these.)
      for (const key of msg.digForgot ?? []) this.dig.forget(key);
    }
  }

  /** What the last snapshot held, and when it came: to say in words what went from one to the next (net/netLog.ts). */
  private lastTrucks: Set<string> | null = null;
  private lastPlayers = new Map<string, string>();
  private lastRecv: number | null = null;

  /**
   * What changed between the host's last world and this one that should not change unasked: a
   * truck or a player gone (or back), the host silent for a while, or its world arriving late.
   * Said in words (net/netLog.ts), so a vanishing can be told about (owner, 27 Nov 2026).
   */
  private notice(world: WorldState, recv: number): void {
    const trucks = new Set(Object.keys(world.trucks ?? {}));
    if (this.lastTrucks) {
      const gone = [...this.lastTrucks].filter((id) => !trucks.has(id));
      const back = [...trucks].filter((id) => !this.lastTrucks!.has(id));
      // (A whole new game, or a truck bought or sent away, changes a few at once and is said once.)
      if (gone.length) netNote(`${gone.join(', ')} gone from the host's world`);
      if (back.length) netNote(`${back.join(', ')} new in the host's world`);
    }
    this.lastTrucks = trucks;
    const players = new Map(Object.values(world.players ?? {}).map((p) => [p.id, p.name] as [string, string]));
    for (const [id, name] of this.lastPlayers) if (!players.has(id)) netNote(`${name} (${id}) left the host's world`);
    for (const [id, name] of players) if (!this.lastPlayers.has(id) && this.lastPlayers.size) netNote(`${name} (${id}) joined`);
    this.lastPlayers = players;
    if (this.lastRecv !== null && recv - this.lastRecv > CONFIG.net.quiet) netNote(`nothing from the host for ${(recv - this.lastRecv).toFixed(1)} s`, 'quiet');
    this.lastRecv = recv;
    // (Later than the fastest a world has come: the link is behind, and what you see is that old.)
    const late = this.offset === null ? 0 : this.offset - (world.time - recv);
    if (late > CONFIG.net.late) netNote(`the host's world is arriving ${late.toFixed(1)} s late`, 'late');
  }

  private push(world: WorldState): void {
    const recv = this.now();
    this.notice(world, recv);
    this.snapshots.push({ world, recv });
    if (this.snapshots.length > 8) this.snapshots.shift();
    const sample = world.time - recv;
    // Host clock estimate: jumps down to faster samples at once, drifts up slowly.
    this.offset = this.offset === null ? sample : sample < this.offset ? sample : this.offset + (sample - this.offset) * 0.05;
  }

  get latest(): WorldState | null {
    return this.snapshots.length ? this.snapshots[this.snapshots.length - 1].world : null;
  }

  /** Host sim time to draw now (`at`: the frame's own steady time, on the same clock as `now`; App.frameTime). */
  renderTime(at: number = this.now()): number {
    if (this.offset === null) return 0;
    return at + this.offset - CONFIG.net.interpDelay;
  }

  /** The two snapshots around time `t` and the blend between them. */
  bracket(t: number): { a: WorldState; b: WorldState; alpha: number } | null {
    const s = this.snapshots;
    if (s.length === 0) return null;
    if (t <= s[0].world.time) return { a: s[0].world, b: s[0].world, alpha: 0 };
    for (let i = 0; i + 1 < s.length; i++) {
      const a = s[i].world;
      const b = s[i + 1].world;
      if (t <= b.time) return { a, b, alpha: (t - a.time) / Math.max(1e-6, b.time - a.time) };
    }
    const last = s[s.length - 1].world;
    return { a: last, b: last, alpha: 0 };
  }

  sendIntents(intents: Intent[]): void {
    if (intents.length && this.status === 'connected') this.transport.send({ t: 'intents', intents });
  }

  sendPose(pose: PlayerPose): void {
    if (this.status === 'connected') this.transport.send({ t: 'pose', pose });
  }

  close(): void {
    this.status = 'closed';
    this.transport.close();
  }
}
