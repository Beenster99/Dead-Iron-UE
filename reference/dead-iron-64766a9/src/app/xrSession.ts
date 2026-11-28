import * as THREE from 'three';
import { VRButton } from 'three/addons/webxr/VRButton.js';
import { CONFIG } from '../config';

/**
 * The headset picture's size and foveation for trying settings on the Quest (owner, 24 Nov 2026):
 * `?scale=0.8` (the picture's size against the headset's recommended one) and `?fov=1` (foveation,
 * 0 to 1) in the address override the tier's, and are kept (`deadiron.xr`) so the next visit
 * keeps them; `?scale=default` (or `?fov=default`) goes back to the tier's.
 */
export function xrOverrides(): { scale: number | null; fov: number | null } {
  const KEY = 'deadiron.xr';
  const q = typeof location === 'undefined' ? new URLSearchParams() : new URLSearchParams(location.search);
  let kept: { scale?: number; fov?: number } = {};
  try {
    kept = JSON.parse(localStorage.getItem(KEY) ?? '{}') ?? {};
  } catch {
    /* (nothing kept) */
  }
  const read = (name: 'scale' | 'fov', lo: number, hi: number): void => {
    const v = q.get(name);
    if (v === null) return;
    const n = Number(v);
    if (v === 'default' || !Number.isFinite(n)) delete kept[name];
    else kept[name] = Math.min(hi, Math.max(lo, n));
  };
  read('scale', 0.5, 1.5);
  read('fov', 0, 1);
  try {
    if (q.has('scale') || q.has('fov')) localStorage.setItem(KEY, JSON.stringify(kept));
  } catch {
    /* (not kept) */
  }
  return { scale: kept.scale ?? null, fov: kept.fov ?? null };
}

/** The foveation this session starts with (and the governor eases back to). */
export let xrScaleNow: number = CONFIG.xr.framebufferScale;
export let xrBaseFoveation: number = CONFIG.xr.foveation;
/** The foveation now (the governor changes it while the session runs). */
export let xrFoveationNow: number = CONFIG.xr.foveation;
export function setXrFoveation(xr: THREE.WebXRManager, level: number): void {
  xrFoveationNow = level;
  xr.setFoveation(level);
}

/**
 * WebXR setup: 'local-floor' space, framebuffer scale, the Enter VR button, and on session
 * start foveation plus the preferred refresh rate (Quest 3: 72 / 90 / 120 Hz).
 */
export function setupXR(renderer: THREE.WebGLRenderer, camera: THREE.Camera): void {
  const xr = renderer.xr;
  xr.enabled = true;
  xr.setReferenceSpaceType('local-floor');
  // Must be set before the session starts; it can't change mid-session.
  const own = xrOverrides();
  xrScaleNow = own.scale ?? CONFIG.xr.framebufferScale;
  xr.setFramebufferScaleFactor(xrScaleNow);
  xrBaseFoveation = own.fov ?? CONFIG.xr.foveation;
  document.body.appendChild(VRButton.createButton(renderer));

  xr.addEventListener('sessionstart', () => {
    setXrFoveation(xr, xrBaseFoveation);
    const session = xr.getSession() as (XRSession & {
      supportedFrameRates?: Float32Array;
      updateTargetFrameRate?: (rate: number) => Promise<void>;
    }) | null;
    // The refresh rate asked for (change set 257: the owner saw 75 frames a second, more than
    // 72 can give, so the headset was running faster than asked and dropping frames). Asked for
    // again a second later if the headset has not taken it, and what it runs at is on the
    // readout's first line (`xrHz`).
    const want = CONFIG.xr.targetFrameRate;
    const ask = (again: boolean): void => {
      const rates = session?.supportedFrameRates;
      if (!session?.updateTargetFrameRate) return;
      const list = rates ? Array.from(rates) : [];
      // (The nearest rate the headset offers, if it does not offer exactly ours.)
      const rate = list.length ? list.reduce((a, b) => (Math.abs(b - want) < Math.abs(a - want) ? b : a)) : want;
      session
        .updateTargetFrameRate(rate)
        .catch((e) => console.warn('[xr] refresh rate not set', rate, e))
        .finally(() => {
          const now = (session as { frameRate?: number }).frameRate;
          console.info('[xr] refresh rate', now, 'asked', rate);
          if (again && now !== undefined && Math.abs(now - rate) > 0.5) setTimeout(() => ask(false), 1000);
        });
    };
    ask(true);
    // The headset now owns the camera pose relative to the rig.
    camera.position.set(0, 0, 0);
    camera.quaternion.identity();
  });
}

/** The headset's refresh rate now (Hz), or null when there is no session or it does not say. */
export function xrHz(renderer: THREE.WebGLRenderer): number | null {
  const session = renderer.xr.getSession() as (XRSession & { frameRate?: number }) | null;
  return session?.frameRate ? Math.round(session.frameRate) : null;
}

/** One-line description of the running XR session for the debug overlay. */
export function xrSessionInfo(renderer: THREE.WebGLRenderer): string {
  const xr = renderer.xr;
  const session = xr.getSession() as (XRSession & { frameRate?: number }) | null;
  if (!session) return 'presenting';
  // three.js uses a projection layer where WebXR Layers exist (Quest), else an XRWebGLLayer.
  const layer = xr.getBaseLayer() as unknown as { textureWidth?: number; textureHeight?: number; framebufferWidth?: number; framebufferHeight?: number } | null;
  const w = layer?.textureWidth ?? layer?.framebufferWidth;
  const h = layer?.textureHeight ?? layer?.framebufferHeight;
  const res = w && h ? `${w}x${h}` : '?';
  const hz = session.frameRate ? ` ${Math.round(session.frameRate)} Hz` : '';
  return `presenting ${res}${hz}  fov ${xrFoveationNow.toFixed(2)}  scale ${xrScaleNow}`;
}
