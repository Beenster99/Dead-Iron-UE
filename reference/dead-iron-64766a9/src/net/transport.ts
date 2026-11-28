/**
 * The pipe between players. HostTransport accepts connections; ClientTransport makes one.
 * PeerTransport* use PeerJS (WebRTC data channels; the public PeerJS server only
 * introduces the peers). Loopback* connect host and clients in memory, for tests.
 */
import Peer, { type DataConnection, util } from 'peerjs';

/**
 * A message as the real wire carries it: packed and unpacked by PeerJS's own BinaryPack, as a
 * `binary` connection does. The test links (loopback and local) use it, so whatever the real game
 * would choke on fails there too. (Before change set 267 they went through JSON, which quietly turns
 * an infinity into null, so a guest's "Invalid integer" never showed in a test; and BinaryPack sends
 * an undefined field as null, which a guest's code must read as it reads a missing one.)
 */
export const packed = (m: unknown): ArrayBuffer => util.pack(m as Parameters<typeof util.pack>[0]) as ArrayBuffer;
export const unpacked = (b: ArrayBuffer): unknown => util.unpack(b);

export interface Link {
  readonly id: string;
  send(msg: unknown): void;
  close(): void;
}

export interface HostTransport {
  onConnect: (link: Link) => void;
  onMessage: (link: Link, msg: unknown) => void;
  /** `why`: the link's own words, when it gave any (an error's). */
  onDisconnect: (link: Link, why?: string) => void;
  close(): void;
}

export interface ClientTransport {
  onOpen: () => void;
  onMessage: (msg: unknown) => void;
  onClose: (reason: string) => void;
  send(msg: unknown): void;
  close(): void;
}

/**
 * Whether BinaryPack can carry this number. It sends a whole number as an integer of at most 64
 * bits and throws "Invalid integer" on any other, which an infinity (or a number past 1.8e19) is to it,
 * though JSON and the game's own state take them. NaN goes as a float and is carried.
 */
const unpackable = (v: number): boolean => Math.floor(v) === v && !(v >= -0x8000000000000000 && v <= 0xffffffffffffffff);

/** A copy of `m` with every number the wire cannot carry made null, and the paths of those numbers. */
function wireable(m: unknown, path: string, bad: string[]): unknown {
  if (typeof m === 'number') {
    if (!unpackable(m)) return m;
    bad.push(path);
    return null;
  }
  if (!m || typeof m !== 'object' || ArrayBuffer.isView(m) || m instanceof ArrayBuffer) return m;
  if (Array.isArray(m)) return m.map((v, i) => wireable(v, `${path}[${i}]`, bad));
  const out: Record<string, unknown> = {};
  for (const [k, v] of Object.entries(m)) out[k] = wireable(v, path ? `${path}.${k}` : k, bad);
  return out;
}

const toldOfWire = new Set<string>();
/**
 * Sends `msg` by `send`; if the wire refuses a number in it (an infinity: "Invalid integer",
 * the owner's "frame error" when a guest used equipment, 26 Nov 2026), sends it again with each such number
 * made null, and says once in the console which ones they were, to find their cause by. A null
 * value or argument makes the host drop that intent (`wellFormed`), as it drops an infinity from
 * its own player, so the guest's game does what the host's does. Costs nothing while all is well:
 * the message is looked through only when the wire has refused it.
 */
export function sendSafely(send: (m: unknown) => unknown, msg: unknown): void {
  try {
    send(msg);
    return;
  } catch (e) {
    const bad: string[] = [];
    const mended = wireable(msg, '', bad);
    if (!bad.length) throw e;
    const kind = (msg as { t?: string })?.t ?? '?';
    const controls = (msg as { intents?: { control?: string }[] })?.intents?.map((i) => i.control).join(', ');
    const key = `${kind}|${bad.slice(0, 4).join()}`;
    if (!toldOfWire.has(key)) {
      toldOfWire.add(key);
      console.warn(`Dead Iron: a '${kind}' message had numbers the network cannot carry, sent as null: ${bad.slice(0, 8).join(', ')}${controls ? ` (intents: ${controls})` : ''}`);
    }
    send(mended);
  }
}

/** Room codes are short numbers (easy to type); the peer id adds a prefix of this game's own, so its rooms never meet Workboat World's or Big Timber's. */
export const peerIdForRoom = (code: string) => `deadiron-room-${code}`;

export function randomRoomCode(): string {
  return String(Math.floor(10000 + Math.random() * 90000));
}

/** Host side over PeerJS. `ready` resolves once the room code is registered. */
export class PeerHostTransport implements HostTransport {
  onConnect: (link: Link) => void = () => {};
  onMessage: (link: Link, msg: unknown) => void = () => {};
  onDisconnect: (link: Link, why?: string) => void = () => {};
  readonly ready: Promise<void>;
  readonly peer: Peer;

  /** `peerId`: the id to register (default: the game's room id for `code`). */
  constructor(code: string, peerId = peerIdForRoom(code)) {
    this.peer = new Peer(peerId);
    this.ready = new Promise((resolve, reject) => {
      this.peer.on('open', () => resolve());
      this.peer.on('error', (e) => reject(e));
    });
    this.peer.on('connection', (conn: DataConnection) => {
      const link: Link = { id: conn.peer, send: (m) => conn.open && sendSafely((x) => conn.send(x), m), close: () => conn.close() };
      conn.on('open', () => this.onConnect(link));
      conn.on('data', (d) => this.onMessage(link, d));
      conn.on('close', () => this.onDisconnect(link, 'the link closed'));
      conn.on('error', (e) => this.onDisconnect(link, `the link failed: ${String((e as { type?: string })?.type ?? e)}`));
    });
  }

  close(): void {
    this.peer.destroy();
  }
}

/** Client side over PeerJS. */
export class PeerClientTransport implements ClientTransport {
  onOpen: () => void = () => {};
  onMessage: (msg: unknown) => void = () => {};
  onClose: (reason: string) => void = () => {};
  readonly peer: Peer;
  private conn: DataConnection | null = null;

  constructor(code: string, peerId = peerIdForRoom(code)) {
    this.peer = new Peer();
    this.peer.on('open', () => {
      // Binary (the default, binarypack): it cuts a message into 16 KB pieces and joins them
      // again. The 'json' channel sends each message whole and throws it away past 16 KB
      // (found in Workboat World: a big welcome went missing and nobody could join).
      const conn = this.peer.connect(peerId, { reliable: true, serialization: 'binary' });
      this.conn = conn;
      conn.on('open', () => this.onOpen());
      conn.on('data', (d) => this.onMessage(d));
      conn.on('close', () => this.onClose('The host left'));
      conn.on('error', (e) => this.onClose(String(e)));
    });
    this.peer.on('error', (e) => this.onClose(e.type === 'peer-unavailable' ? 'No game with that code' : String(e.type ?? e)));
  }

  send(msg: unknown): void {
    if (this.conn?.open) sendSafely((x) => this.conn!.send(x), msg);
  }

  close(): void {
    this.peer.destroy();
  }
}

/** In-memory host for tests: clients made with `client()` are connected immediately. */
export class LoopbackHost implements HostTransport {
  onConnect: (link: Link) => void = () => {};
  onMessage: (link: Link, msg: unknown) => void = () => {};
  onDisconnect: (link: Link, why?: string) => void = () => {};
  private n = 0;
  private readonly clients: ClientTransport[] = [];

  client(): ClientTransport {
    const id = `loop-${++this.n}`;
    // Round trips through the real wire's packing catch anything that wouldn't survive it.
    const wire = (m: unknown) => unpacked(packed(m));
    const c: ClientTransport & { link?: Link } = {
      onOpen: () => {},
      onMessage: () => {},
      onClose: () => {},
      send: (m) => sendSafely((x) => this.onMessage(link, wire(x)), m),
      close: () => this.onDisconnect(link),
    };
    const link: Link = { id, send: (m) => sendSafely((x) => c.onMessage(wire(x)), m), close: () => c.onClose('closed') };
    this.clients.push(c);
    queueMicrotask(() => {
      this.onConnect(link);
      c.onOpen();
    });
    return c;
  }

  /** Like the host's peer going away: every client hears it. */
  close(): void {
    for (const c of this.clients.splice(0)) c.onClose('The host left');
  }
}

/**
 * A LOCAL LINK FOR TESTING (docs/MP_BUGS_PLAN.md M2; `?net=local`, with `?host=1` on one page and
 * `?join=<code>` on another in the same browser): host and players talk through the browser's own
 * BroadcastChannel instead of PeerJS's server on the internet, which a session's sandbox cannot
 * reach. `lag` ms is added to every message each way (`?lag=300`), to stand in for the internet.
 * Messages are packed as the real wire packs them (`packed`), as LoopbackHost's are, to catch anything that would not survive it.
 * For testing only: a real game never uses it.
 */
type LocalMsg = { room: string; to: string; from: string; kind: 'hello' | 'open' | 'msg' | 'close'; data?: ArrayBuffer };
const localChannel = (room: string) => new BroadcastChannel(`deadiron-local-${room}`);
const later = (lag: number, f: () => void) => (lag > 0 ? setTimeout(f, lag) : queueMicrotask(f));

export class LocalHostTransport implements HostTransport {
  onConnect: (link: Link) => void = () => {};
  onMessage: (link: Link, msg: unknown) => void = () => {};
  onDisconnect: (link: Link, why?: string) => void = () => {};
  private readonly bc: BroadcastChannel;
  private readonly links = new Map<string, Link>();

  constructor(
    private readonly room: string,
    private readonly lag = 0,
  ) {
    this.bc = localChannel(room);
    this.bc.onmessage = (e: MessageEvent<LocalMsg>) => {
      const m = e.data;
      if (m.to !== 'host') return;
      later(this.lag, () => {
        if (m.kind === 'hello') {
          const link: Link = { id: m.from, send: (msg) => sendSafely((x) => this.post(m.from, 'msg', packed(x)), msg), close: () => this.post(m.from, 'close') };
          this.links.set(m.from, link);
          this.post(m.from, 'open');
          this.onConnect(link);
        } else if (m.kind === 'msg') {
          const link = this.links.get(m.from);
          if (link) this.onMessage(link, unpacked(m.data!));
        } else if (m.kind === 'close') {
          const link = this.links.get(m.from);
          if (link) (this.links.delete(m.from), this.onDisconnect(link));
        }
      });
    };
  }

  private post(to: string, kind: LocalMsg['kind'], data?: ArrayBuffer): void {
    this.bc.postMessage({ room: this.room, to, from: 'host', kind, data } satisfies LocalMsg);
  }

  close(): void {
    for (const id of this.links.keys()) this.post(id, 'close');
    this.bc.close();
  }
}

export class LocalClientTransport implements ClientTransport {
  onOpen: () => void = () => {};
  onMessage: (msg: unknown) => void = () => {};
  onClose: (reason: string) => void = () => {};
  private readonly bc: BroadcastChannel;
  private readonly id = `local-${Math.random().toString(36).slice(2, 8)}`;

  constructor(
    private readonly room: string,
    private readonly lag = 0,
  ) {
    this.bc = localChannel(room);
    this.bc.onmessage = (e: MessageEvent<LocalMsg>) => {
      const m = e.data;
      if (m.to !== this.id) return;
      later(this.lag, () => {
        if (m.kind === 'open') this.onOpen();
        else if (m.kind === 'msg') this.onMessage(unpacked(m.data!));
        else if (m.kind === 'close') this.onClose('The host left');
      });
    };
    this.post('hello');
  }

  private post(kind: LocalMsg['kind'], data?: ArrayBuffer): void {
    this.bc.postMessage({ room: this.room, to: 'host', from: this.id, kind, data } satisfies LocalMsg);
  }

  send(msg: unknown): void {
    sendSafely((x) => this.post('msg', packed(x)), msg);
  }

  close(): void {
    this.post('close');
    this.bc.close();
  }
}
