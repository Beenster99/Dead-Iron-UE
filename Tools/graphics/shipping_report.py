"""Summarise completed ShippingKTM rides. Usage: python Tools/graphics/shipping_report.py"""
import csv
import statistics as stats
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2] / "Saved" / "Phase2"
BUDGET = 1000 / 60


def rows(path):
    with path.open(encoding="utf-8-sig") as stream:
        return [list(map(float, r)) for r in csv.reader(stream) if r]


def report(folder):
    saved = folder / "Saved"
    if not (saved / "BikeSettings.txt").is_file() or not (saved / "BikeRide.csv").is_file():
        return "incomplete"
    settings = dict(r.split("=", 1) for r in (saved / "BikeSettings.txt").read_text().splitlines() if "=" in r)
    expected = {
        "Shipping": "1", "Passed": "1", "ThirdPerson": "1", "Viewport": "3840x2160",
        "Quality": "3", "UpscaleMode": "1", "r.ScreenPercentage": "66.7",
        "r.DynamicRes.OperationMode": "0", "r.NGX.DLSS.Enable": "1",
        "r.NGX.DLSS.DenoiserMode": "1", "r.Lumen.HardwareRayTracing.LightingMode": "2",
        "r.Lumen.HardwareRayTracing": "1", "r.Shadow.Virtual.Enable": "1", "r.ViewDistanceScale": "2",
    }
    expected.update({"sg." + group + "Quality": "3" for group in (
        "Shadow", "GlobalIllumination", "Reflection", "Foliage", "Texture", "Effects", "PostProcess")})
    if (saved / "DarkPatches").exists() or list(saved.glob("KTM_*.png")):
        return "diagnostic captures, excluded"
    if (folder / "gpu.csv").exists():
        with (folder / "gpu.csv").open(encoding="utf-8-sig") as stream:
            initial = [float(r[1]) for r in list(csv.reader(stream))[:3]]
        if initial and min(initial) > 40:
            return "high GPU utilisation at launch, review separately"
    changes = []
    if "r.Nanite.MaterialVisibility" in settings:
        expected.update({"r.Nanite.MaterialVisibility": "0", "r.D3D12.PreferredBarrierImplementation": "1",
                         "r.Nanite.AsyncRasterization.ShadowDepths": "1", "r.Nanite.BinningTechnique": "0"})
    if "r.Nanite.MinPixelsPerEdgeHW" in settings:
        expected.update({"r.Nanite.MinPixelsPerEdgeHW": "32", "r.Nanite.MaxPatchesPerGroup": "5",
                         "r.Nanite.FastVisBufferClear": "1", "r.Nanite.DepthBucketing": "1",
                         "r.Nanite.DicingRate": "4", "r.RayTracing.ResidentGeometryMemoryPoolSizeInMB": "2048"})
    if "di.SunRayStep" in settings:
        expected.update({"di.SunRayStep": "1", "di.SunStepDeg": "0.1",
                         "r.Shadow.Virtual.UseReceiverMaskDirectional": "true",
                         "r.Shadow.Virtual.ResolutionLodBiasDirectional": "1",
                         "r.Shadow.Virtual.SMRT.RayCountDirectional": "8",
                         "r.Shadow.Virtual.SMRT.SamplesPerRayDirectional": "4",
                         "r.Shadow.Virtual.MaxPhysicalPages": "4096"})
    if "r.Nanite.StaticGeometryInstanceCull" in settings:
        expected.update({"di.SunRayStep": "0", "r.Nanite.StaticGeometryInstanceCull": "false",
                         "r.LumenScene.SurfaceCache.Nanite.AsyncRasterization": "0",
                         "r.Lumen.RadianceCache.SortTraceTiles": "0"})
    if "r.GPUScene.InstanceDataTileSizeLog2" in settings:
        expected.update({"r.GPUScene.InstanceDataTileSizeLog2": "12",
                         "r.GPUScene.UseReservedResources": "true",
                         "r.Nanite.Streaming.ReservedResources": "1"})
    if "r.RHICmd.ParallelTranslate.BatchSubmissions" in settings:
        expected.update({"r.RHICmd.ParallelTranslate.BatchSubmissions": "false",
                         "r.RHICmd.ParallelTranslate.MaxCommandsPerTranslate": "256",
                         "r.Nanite.MeshShaderRasterization": "1"})
    if "r.Nanite.DepthBucketsMinZ" in settings:
        expected.update({"r.Nanite.DepthBucketsMinZ": "1000", "r.Nanite.DepthBucketsMaxZ": "100000",
                         "r.Nanite.DepthBucketPixelProgrammable": "1", "di.FoliageDensity": "1",
                         "di.FoliageCull": "2", "di.ScannedPlants": "1"})
    if (folder / "experiment.txt").exists():
        for line in (folder / "experiment.txt").read_text().splitlines():
            k, v = line.split("=", 1)
            if k in ("r.Shadow.Virtual.UseReceiverMaskDirectional", "r.Nanite.StaticGeometryInstanceCull", "r.GPUScene.UseReservedResources",
                     "r.RHICmd.ParallelTranslate.BatchSubmissions"):
                v = {"0": "false", "1": "true"}[v]
            expected[k] = v
            changes.append(line)
    mismatch = [k for k, v in expected.items() if settings.get(k) != v]
    if mismatch:
        return "unverified: " + ", ".join(mismatch)
    data = rows(saved / "BikeRide.csv")
    if any(len(r) < 7 for r in data):
        return "incomplete timing"
    data = [r for r in data if r[0] >= 5]
    if len(data) < 2 or data[-1][0] < 70 or any(r[1] <= 0 for r in data):
        return "incomplete timing"
    frame = sorted(r[1] for r in data)
    slow = frame[-max(1, len(frame) // 100):]
    peak = max(data, key=lambda r: r[1])
    engines = folder / "engines.csv"
    other = "unmonitored"
    if engines.exists():
        samples = [r[2] for r in rows(engines) if r[1] > 50]
        if samples:
            other = f"{stats.median(samples):.0f}% median other 3D (max {max(samples):.0f}%, {len(samples)} samples)"
    label = ", ".join(changes) or "standard"
    if "r.Streaming.PoolSize" in settings and "r.Streaming.PoolSize" not in expected:
        label += f" (pool {settings['r.Streaming.PoolSize']} MiB)"
    manifest = folder / "package.txt"
    if manifest.exists() and manifest.read_text().splitlines()[0].endswith("/Terrain/Stage"):
        label = "terrain " + label
    if manifest.exists() and manifest.read_text().splitlines()[0].endswith("/Peaks/Stage"):
        label = "peaks " + label
    if manifest.exists() and manifest.read_text().splitlines()[0].endswith("/Visibility/Stage"):
        label = "visibility trial " + label
    if manifest.exists() and manifest.read_text().splitlines()[0].endswith("/Shadows/Stage"):
        label = "shadow trial " + label
    if manifest.exists() and manifest.read_text().splitlines()[0].endswith("/Render/Stage"):
        label = "render trial " + label
    if (folder / "no_polling.txt").exists():
        label += " (no polling)"
    windows = [[] for _ in range(65)]
    for row in data:
        if row[0] < 70:
            windows[int(row[0]) - 5].append(row[1])
    on_target = sum(bool(w) and stats.mean(w) <= BUDGET for w in windows)
    p99 = stats.quantiles(frame, n=100, method="inclusive")[-1]
    return (f"{label} | {1000/stats.mean(frame):.2f} fps, {1000/stats.mean(slow):.2f} 1% low, "
            f"{stats.mean(r[5] for r in data):.2f} ms GPU, "
            f"{p99:.2f} ms p99, "
            f"{peak[1]:.2f} ms max at {peak[0]:.2f}s, "
            f"{100*sum(t > BUDGET for t in frame)/len(frame):.1f}% over budget, {on_target}/65 seconds at 60+, {other}")


if __name__ == "__main__":
    for run in sorted(ROOT.glob("Shipping_*")):
        print(run.name, report(run))
