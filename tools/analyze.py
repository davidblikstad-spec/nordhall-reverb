#!/usr/bin/env python3
"""Analyserer et sweep-opptak (fra ekte enhet eller fra nordhall_render).

  analyze.py opptak.wav [--sweep 02|01] [--loopback LOOPBACK.wav] [--save-ir ir.wav]

Gir: latens, RT60 (T30) og EDT per oktavbånd, L/R-korrelasjon (stereobredde),
initial forsinkelse til halen og ekkotetthet (normalisert, Abel & Huang).
"""
import argparse
import json
from pathlib import Path

import numpy as np
import soundfile as sf
from scipy.signal import butter, fftconvolve, sosfiltfilt

ROOT = Path(__file__).resolve().parent.parent
SIG = ROOT / "test-signals"
BANDS = [125, 250, 500, 1000, 2000, 4000, 8000]


def load_manifest():
    return json.loads((SIG / "manifest.json").read_text())


def deconvolve(rec, inv, fs, start_s, ir_len_s):
    """Returnerer IR (n, 2) for ett sweep som starter ved start_s i originalfila."""
    out = []
    for ch in range(rec.shape[1]):
        h = fftconvolve(rec[:, ch], inv)
        z = len(inv) - 1 + int(start_s * fs)            # posisjon for 0 latens
        out.append(h[z - int(0.01 * fs): z + int(ir_len_s * fs)])
    return np.stack(out, axis=1), int(0.01 * fs)


def schroeder_db(x):
    e = np.cumsum(x[::-1] ** 2)[::-1]
    return 10 * np.log10(e / e[0] + 1e-30)


def fit_rt(edc, fs, lo, hi):
    """Lineær tilpasning mellom lo og hi dB, ekstrapolert til -60 dB."""
    i0 = np.argmax(edc <= lo)
    i1 = np.argmax(edc <= hi)
    if i1 <= i0 or edc[i1] > hi:
        return float("nan")
    t = np.arange(i0, i1) / fs
    slope = np.polyfit(t, edc[i0:i1], 1)[0]
    return -60.0 / slope if slope < 0 else float("nan")


def noise_trim(x, fs):
    """Kutter IR der den når støygulvet (Lundeby-light): siste 10 % som gulv + 5 dB."""
    env = 10 * np.log10(np.convolve(x ** 2, np.ones(int(0.02 * fs)) / (0.02 * fs), "same") + 1e-30)
    floor = np.median(env[-len(env) // 10:])
    above = np.where(env > floor + 10)[0]
    return x[: above[-1]] if len(above) else x


def band(x, fs, fc):
    sos = butter(3, [fc / np.sqrt(2), min(fc * np.sqrt(2), 0.45 * fs)], btype="band", fs=fs, output="sos")
    return sosfiltfilt(sos, x)


def echo_density(x, fs, win_ms=20):
    """Normalisert ekkotetthet; 1.0 = gaussisk (fullt diffust). Returnerer tid (ms) da den passerer 0.9."""
    n = int(win_ms * fs / 1000)
    w = np.hanning(n); w /= w.sum()
    hop = n // 4
    times, vals = [], []
    for s in range(0, min(len(x), int(0.5 * fs)) - n, hop):
        seg = x[s:s + n]
        sd = np.sqrt(np.sum(w * seg ** 2))
        vals.append(np.sum(w * (np.abs(seg) > sd)) / 0.3173)
        times.append((s + n / 2) / fs * 1000)
    vals = np.array(vals)
    hit = np.where(vals >= 0.9)[0]
    return (times[hit[0]] if len(hit) else float("nan")), times, vals


def analyze(path, which="02", loopback=None, save_ir=None, quiet=False):
    rec, fs = sf.read(path, always_2d=True)
    inv = np.load(SIG / "_sweep_inverse.npy")
    man = load_manifest()
    key = "01_sweep_true_stereo.wav" if which == "01" else "02_sweep_mono.wav"
    starts = man[key]["sweep_starts_s"]

    lat = 0
    if loopback:
        lb, _ = sf.read(loopback, always_2d=True)
        hlb, pre = deconvolve(lb, inv, fs, starts[0], 1.0)
        lat = int(np.argmax(np.abs(hlb[:, 0]))) - pre

    irs = []
    for st in starts:
        h, pre = deconvolve(rec, inv, fs, st, 18.0)
        irs.append(h[pre + lat:])
    ir = irs[0] if len(irs) == 1 else np.concatenate(irs, axis=1)   # 01: LL, LR, RL, RR

    if save_ir:
        sf.write(save_ir, ir / np.max(np.abs(ir)) * 0.9, fs, subtype="FLOAT")

    res = {"file": str(path), "latency_ms": round(lat / fs * 1000, 2), "bands": {}}
    mono = ir[:, 0] + ir[:, 1]
    for fc in BANDS:
        x = noise_trim(band(mono, fs, fc), fs)
        edc = schroeder_db(x)
        res["bands"][fc] = {"T30": round(fit_rt(edc, fs, -5, -35), 2),
                            "EDT": round(fit_rt(edc, fs, 0, -10), 2)}
    bb = noise_trim(mono, fs)
    res["T30_broadband"] = round(fit_rt(schroeder_db(bb), fs, -5, -35), 2)

    # stereo: korrelasjon L/R i halen (80 ms – 1 s etter start)
    a, b = ir[int(0.08 * fs):int(1.0 * fs), 0], ir[int(0.08 * fs):int(1.0 * fs), 1]
    res["iacc_tail"] = round(float(np.dot(a, b) / np.sqrt(np.dot(a, a) * np.dot(b, b) + 1e-30)), 3)

    # første energi og ekkotetthet
    env = np.abs(mono)
    res["first_arrival_ms"] = round(float(np.argmax(env > 0.05 * env.max()) / fs * 1000), 1)
    first = int(np.argmax(env > 0.05 * env.max()))
    t90, _, _ = echo_density(mono[first:], fs)
    res["echo_density_90pct_ms"] = round(t90, 1) if np.isfinite(t90) else None  # etter første ankomst

    if not quiet:
        print(f"\n{Path(path).name}")
        print(f"  latens {res['latency_ms']} ms | første ankomst {res['first_arrival_ms']} ms | "
              f"ekkotetthet ≥0.9 etter {res['echo_density_90pct_ms']} ms | L/R-korrelasjon {res['iacc_tail']}")
        print("  Hz     " + "".join(f"{f:>7}" for f in BANDS) + "   bredbånd")
        print("  T30 s  " + "".join(f"{res['bands'][f]['T30']:>7}" for f in BANDS) + f"   {res['T30_broadband']}")
        print("  EDT s  " + "".join(f"{res['bands'][f]['EDT']:>7}" for f in BANDS))
    return res


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("files", nargs="+")
    ap.add_argument("--sweep", default="02", choices=["01", "02"])
    ap.add_argument("--loopback")
    ap.add_argument("--save-ir")
    ap.add_argument("--json", action="store_true")
    a = ap.parse_args()
    out = [analyze(f, a.sweep, a.loopback, a.save_ir, quiet=a.json) for f in a.files]
    if a.json:
        print(json.dumps(out, indent=2))
