"""The preview panel's layout (Docs/Surfaces.md): a door skin, 100 x 60 cm, flanges folded back 3 cm on every
side, a pressed swage line across it, a dent low on its right. Its wear inputs (edge, cavity, low, dent) are
worked out from that layout here, as B1's bake will work them out from each part's model."""
import numpy as np

from field import spectral, smoothstep

W, H, F = 100.0, 60.0, 3.0          # face (cm) and flange depth
SWAGE_Y = F + H * 0.38               # the pressed line, from the top
DENT = (F + 72.0, F + 41.0, 7.5)     # centre x, y (cm) and radius


def layout(ppcm):
    """Texel grid over the unfolded sheet ((W + 2F) x (H + 2F) cm, y down from the top edge), and the wear
    inputs: X, Y (cm), edge, cavity, low, dent, swage profile (mm, for the shape)."""
    nx, ny = int((W + 2 * F) * ppcm), int((H + 2 * F) * ppcm)
    X, Y = np.meshgrid((np.arange(nx) + 0.5) / ppcm, (np.arange(ny) + 0.5) / ppcm)
    def band(d, w):
        return np.exp(-np.square(d / w))
    # Convex edges: the four folds and the flanges' cut edges; the swage's crown.
    fold = np.minimum.reduce([np.abs(X - F), np.abs(X - (W + F)), np.abs(Y - F), np.abs(Y - (H + F))])
    cut = np.minimum.reduce([X, (W + 2 * F) - X, Y, (H + 2 * F) - Y])
    sw = Y - SWAGE_Y
    edge = np.clip(band(fold, 0.9) + 0.8 * band(cut, 0.5) + 0.6 * band(sw + 0.4, 0.35), 0, 1)
    # Cavities: the swage's lower valley, the inside corners of the folds where the flange meets the frame.
    cavity = np.clip(0.8 * band(sw - 0.9, 0.5) + 0.5 * band(fold - 1.2, 0.6) * (fold > 0.2), 0, 1)
    # Low: the bottom fifth of the face and its bottom flange, where water lies.
    face_y = np.clip((Y - F) / H, 0, 1)
    low = np.clip(smoothstep(0.72, 1.0, face_y) + (Y > H + F) * 1.0, 0, 1)
    wob = spectral(5, 256, 1.6, lo=2)
    low = np.clip(low + 0.15 * (np.interp(X / (W + 2 * F), np.linspace(0, 1, 256), wob[0]) - 0.5), 0, 1)
    r = np.sqrt((X - DENT[0]) ** 2 + (Y - DENT[1]) ** 2) / DENT[2]
    dent = np.clip(1.0 - r, 0, 1) ** 0.7
    # The swage's shape: a 4 mm step, rounded.
    swage = 4.0 * smoothstep(-0.6, 0.6, -sw) * ((X > F) & (X < W + F) & (Y > F) & (Y < H + F))
    return X, Y, edge, cavity, low, dent, swage
