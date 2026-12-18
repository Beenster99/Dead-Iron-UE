#!/usr/bin/env python3
"""Real weather records for a map's place (lighting plan L5, Docs/Weather.md "Real weather records").

    python -I Tools/mapbaker/fetch_records.py --lat 55.53 --lon -5.55 --out Data/Maps/Estate/Weather/records.bin
        [--from 1975] [--years 15] [--cache <folder>]

Hourly ERA5 reanalysis (ECMWF / Copernicus Climate Change Service, 0.25 degree, from 1940) for the place, read
from Open-Meteo's open data copy on AWS (s3://openmeteo, CC BY 4.0, no account: only the bytes for the four
grid points round the place are fetched), bilinear between them. The default years are 1975 to 1989, the
game's own era. Written as records.bin (format below), which Sim/Weather/WeatherRecords reads; the game plays
the records along its calendar, so a map's weather is that place's real weather, hour by hour: its runs of
blue sky, cloud, rain and storm, its real temperatures and winds.

The map baker (Tools/mapbaker/bake.py) runs this for every baked map, so a baked map carries its own place's
records. Needs numpy, omfiles and fsspec (+ s3fs), and the internet. Prints "RECORDS <percent> <what>" and ends
"RECORDS DONE <file>" or "RECORDS FAILED <why>".

records.bin (little-endian):
    magic    4 bytes "DIWR"
    version  u16 = 1
    vars     u16 = number of variables (13), in VARS' order
    lat, lon f64, f64   the place
    first    u16        the first year (records start 1 January 00:00 UTC)
    years    u16
    hours    u32        hours of records
    then hours x vars int16, hour by hour, each the value / its scale (SCALES), -32768 = missing.
"""
import argparse
import math
import os
import struct
import sys
import time
from concurrent.futures import ThreadPoolExecutor

import numpy as np

BUCKET = "openmeteo/data/copernicus_era5"
# (name in the bucket, scale: stored int16 = round(value / scale), offset subtracted first)
VARS = [
    ("cloud_cover_low", 0.01, 0.0),            # %
    ("cloud_cover_mid", 0.01, 0.0),
    ("cloud_cover_high", 0.01, 0.0),
    ("precipitation", 0.01, 0.0),               # mm in the hour (rain and snow's water)
    ("snowfall_water_equivalent", 0.01, 0.0),   # mm in the hour
    ("temperature_2m", 0.01, 0.0),              # C
    ("dew_point_2m", 0.01, 0.0),                # C
    ("wind_u_component_10m", 0.01, 0.0),        # m/s toward east
    ("wind_v_component_10m", 0.01, 0.0),        # m/s toward north
    ("wind_u_component_100m", 0.01, 0.0),
    ("wind_v_component_100m", 0.01, 0.0),
    ("wind_gusts_10m", 0.01, 0.0),              # m/s
    ("pressure_msl", 0.01, 1000.0),             # hPa - 1000
]
MISSING = -32768
CREDIT = ("Weather: ERA5 hourly reanalysis (Hersbach et al. 2020), Copernicus Climate Change Service, ECMWF; "
          "modified (bilinear to the place, int16); via Open-Meteo open data (CC BY 4.0)")


def say(pct, what):
    print("RECORDS %d %s" % (pct, what), flush=True)


def read_year(fs, omfiles, var, year, y0, x0):
    path = "%s/%s/year_%d.om" % (BUCKET, var, year)
    for attempt in range(4):
        try:
            r = omfiles.OmFileReader.from_fsspec(fs, path)
            a = np.asarray(r[y0:y0 + 2, x0:x0 + 2, :], dtype=np.float32)
            r.close()
            return a
        except Exception as e:   # (S3 hiccups: try again)
            if attempt == 3:
                raise
            time.sleep(2.0 * (attempt + 1))


def fetch(lat, lon, first, years, cache=None):
    import fsspec
    import omfiles
    fs = fsspec.filesystem("s3", anon=True, default_block_size=65536)
    # ERA5 on Open-Meteo: latitude -90..90 (721 rows), longitude -180..179.75 (1440 columns), 0.25 degree.
    fy = (lat + 90.0) / 0.25
    fx = (lon + 180.0) / 0.25
    y0, x0 = int(math.floor(fy)), int(math.floor(fx))
    ty, tx = fy - y0, fx - x0
    w = np.array([[(1 - ty) * (1 - tx), (1 - ty) * tx], [ty * (1 - tx), ty * tx]], dtype=np.float32)
    jobs = [(v, y) for v in range(len(VARS)) for y in range(first, first + years)]
    out = {}
    done = [0]

    def one(job):
        v, y = job
        key = "%s_%d_%d_%d" % (VARS[v][0], y, y0, x0)
        f = os.path.join(cache, key + ".npy") if cache else None
        if f and os.path.exists(f):
            a = np.load(f)
        else:
            a = read_year(fs, omfiles, VARS[v][0], y, y0, x0)
            if f:
                os.makedirs(cache, exist_ok=True)
                np.save(f, a)
        series = (a * w[:, :, None]).sum(axis=(0, 1))
        out[job] = series
        done[0] += 1
        say(int(100 * done[0] / len(jobs)), "%s %d" % (VARS[v][0], y))

    with ThreadPoolExecutor(max_workers=8) as ex:
        list(ex.map(one, jobs))
    hours = sum(len(out[(0, y)]) for y in range(first, first + years))
    data = np.full((hours, len(VARS)), MISSING, dtype=np.int16)
    for v, (name, scale, offset) in enumerate(VARS):
        col = np.concatenate([out[(v, y)] for y in range(first, first + years)])
        q = np.round((col - offset) / scale)
        q = np.where(np.isfinite(q), np.clip(q, -32767, 32767), MISSING)
        data[:, v] = q.astype(np.int16)
    return data


def write(path, lat, lon, first, years, data):
    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    with open(path, "wb") as f:
        f.write(b"DIWR")
        f.write(struct.pack("<HHddHHI", 1, len(VARS), lat, lon, first, years, data.shape[0]))
        f.write(data.astype("<i2").tobytes())


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--lat", type=float, required=True)
    ap.add_argument("--lon", type=float, required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--from", dest="first", type=int, default=1975)
    ap.add_argument("--years", type=int, default=15)
    ap.add_argument("--cache", default=None)
    a = ap.parse_args()
    if not (1940 <= a.first and a.first + a.years - 1 <= 2021):
        print("RECORDS FAILED the years must lie within 1940 to 2021 (the yearly files)", flush=True)
        return 1
    try:
        data = fetch(a.lat, a.lon, a.first, a.years, a.cache)
    except Exception as e:
        print("RECORDS FAILED %s" % e, flush=True)
        return 1
    write(a.out, a.lat, a.lon, a.first, a.years, data)
    wet = float((data[:, 3] >= 10).mean()) * 100.0
    print("RECORDS %d hours, %.0f%% of them with rain of 0.1 mm or more" % (data.shape[0], wet), flush=True)
    print("RECORDS DONE %s" % a.out, flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
