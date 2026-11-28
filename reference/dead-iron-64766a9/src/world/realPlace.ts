import { barnBench } from './barnPlan';
import type { Region } from './region';

/**
 * A real place baked ahead by tools/terrain/ (build.py, then fine.py): the file's packing, unpacked
 * into a Region. Shared by every real place (Saddell, the Alpine Loop...): each place's own module
 * only imports its file and hands it here.
 */
export interface PlaceFile {
  id: string;
  name: string;
  sizeX: number;
  sizeZ: number;
  cell: number;
  nx: number;
  nz: number;
  quantum: number;
  heightSteps: string;
  ground: string;
  seaLevel: number | null;
  baseHeight?: number;
  anchors: unknown[];
  gates: Region['gates'];
  trees: unknown[];
  start: Region['start'];
  barn: NonNullable<Region['barn']>;
  fine: { cell: number; tile: number; across: number; squares: number[]; steps: string };
  finish: Region['finish'];
  credits: string;
}

function bytes(b64: string): Uint8Array {
  const s = atob(b64);
  const out = new Uint8Array(s.length);
  for (let i = 0; i < s.length; i++) out[i] = s.charCodeAt(i);
  return out;
}

export function unpackPlace(data: PlaceFile): Region {
  // Heights: steps of `quantum` m above the field's lowest point. Each is stored as how far it
  // is from a guess made from the three points already known beside it (west + north -
  // north-west: the ground carried on as a plane), which leaves small numbers that pack small.
  // Two bytes each, signed: all the low bytes first, then all the high bytes.
  const raw = bytes(data.heightSteps);
  const { nx, nz } = data;
  const count = nx * nz;
  const steps = new Int32Array(count);
  const heights = new Float32Array(count);
  for (let row = 0, i = 0; row < nz; row++) {
    for (let col = 0; col < nx; col++, i++) {
      const word = raw[i] | (raw[count + i] << 8);
      const guess = row && col ? steps[i - 1] + steps[i - nx] - steps[i - nx - 1] : col ? steps[i - 1] : row ? steps[i - nx] : 0;
      steps[i] = guess + (word > 32767 ? word - 65536 : word);
      heights[i] = steps[i] * data.quantum;
    }
  }
  // The ground: one byte a point, softness in the low six bits and the surface in the top two,
  // each stored as its step from the point to its west.
  const ground = bytes(data.ground);
  const softness = new Uint8Array(count);
  const surface = new Uint8Array(count);
  for (let row = 0, i = 0; row < nz; row++) {
    let v = 0;
    for (let col = 0; col < nx; col++, i++) {
      v = (v + ground[i]) & 255;
      softness[i] = Math.round(((v & 63) / 63) * 255);
      surface[i] = v >> 6;
    }
  }
  // FINE GROUND where the real ground is rough (tools/terrain/fine.py, change set 268): some
  // squares of the grid held on the survey's own 0.5 m points. Packed as the grid's heights are,
  // each square by itself: the step from the guess, all the low bytes and then all the high.
  const F = data.fine;
  const side = (F.tile * data.cell) / F.cell + 1;
  const per = side * side;
  const fineRaw = bytes(F.steps);
  const total = F.squares.length * per;
  const tiles: (Float32Array | null)[] = new Array(F.across * Math.floor((nz - 1) / F.tile)).fill(null);
  const fs = new Int32Array(per);
  F.squares.forEach((square, k) => {
    const out = new Float32Array(per);
    for (let row = 0, i = 0; row < side; row++) {
      for (let col = 0; col < side; col++, i++) {
        const j = k * per + i;
        const word = fineRaw[j] | (fineRaw[total + j] << 8);
        const guess = row && col ? fs[i - 1] + fs[i - side] - fs[i - side - 1] : col ? fs[i - 1] : row ? fs[i - side] : 0;
        fs[i] = guess + (word > 32767 ? word - 65536 : word);
        out[i] = fs[i] * data.quantum;
      }
    }
    tiles[square] = out;
  });
  return {
    id: data.id,
    name: data.name,
    sizeX: data.sizeX,
    sizeZ: data.sizeZ,
    cell: data.cell,
    nx,
    nz,
    heights,
    softCell: data.cell,
    softNx: nx,
    softNz: nz,
    softness,
    surface,
    bareSoft: false,
    lost: null,
    jobs: [],
    rocks: [],
    places: [],
    buildings: [],
    streams: [],
    tarns: [],
    bushes: [],
    seaLevel: data.seaLevel,
    datum: data.baseHeight,
    anchors: data.anchors as Region['anchors'],
    signs: [],
    gates: data.gates,
    trees: data.trees as [number, number, number][],
    start: data.start,
    // (The home base is a barn now, change set 268: the bench is in it, and there is no shed.)
    bench: barnBench(data.barn),
    shed: null,
    barn: data.barn,
    fine: { cell: F.cell, tile: F.tile, across: F.across, tiles },
    finish: data.finish,
    lanes: [],
    credits: data.credits,
    // (Its wrecks are dealt each game and heard of on the radio: sim/rumours.ts.)
    rumours: true,
  };
}
