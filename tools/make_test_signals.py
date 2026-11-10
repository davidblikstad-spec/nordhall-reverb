#!/usr/bin/env python3
"""Lager testsignaler som spilles gjennom ekte reverb (Lexicon 960 / Bricasti M7).

Alle filer: 48 kHz, 24-bit, stereo WAV. Starter med 1 s stillhet.
Kjør: .venv/bin/python tools/make_test_signals.py
"""
import json
from pathlib import Path

import numpy as np
import soundfile as sf

FS = 48000
OUT = Path(__file__).resolve().parent.parent / "test-signals"
TAIL = 20.0           # stillhet etter hvert stimulus (lange haler)
LEAD = 1.0            # stillhet i starten
rng = np.random.default_rng(960)


def db(x):
    return 10 ** (x / 20)


def silence(sec):
    return np.zeros((int(sec * FS), 2))


def fade(x, ms=5):
    n = int(ms * FS / 1000)
    w = 0.5 - 0.5 * np.cos(np.linspace(0, np.pi, n))
    x = x.copy()
    x[:n] *= w
    x[-n:] *= w[::-1]
    return x


def stereo(mono, ch):
    """ch: 'L', 'R' eller 'LR'."""
    out = np.zeros((len(mono), 2))
    if "L" in ch:
        out[:, 0] = mono
    if "R" in ch:
        out[:, 1] = mono
    return out


def ess(f1=20.0, f2=22000.0, dur=15.0, level_db=-6.0):
    """Eksponentiell sinus-sweep (Farina). Returnerer (sweep, invers-filter)."""
    t = np.arange(int(dur * FS)) / FS
    L = dur / np.log(f2 / f1)
    s = np.sin(2 * np.pi * f1 * L * (np.exp(t / L) - 1))
    s = fade(s, 50) * db(level_db)
    inv = s[::-1] * np.exp(-t / L)          # amplitude-kompensert invers
    return s, inv


def pink(n):
    """Rosa støy via 1/f-filter i frekvensdomenet, normalisert til RMS=1."""
    X = np.fft.rfft(rng.standard_normal(n))
    f = np.fft.rfftfreq(n, 1 / FS)
    f[0] = f[1]
    X /= np.sqrt(f)
    X[f < 20] = 0
    x = np.fft.irfft(X, n)
    return x / np.sqrt(np.mean(x ** 2))


def write(name, blocks, meta, manifest):
    x = np.concatenate([silence(LEAD)] + blocks + [silence(0)])
    peak = np.max(np.abs(x))
    assert peak < db(-3), f"{name}: peak {20*np.log10(peak):.1f} dBFS"
    sf.write(OUT / name, x, FS, subtype="PCM_24")
    manifest[name] = dict(meta, seconds=round(len(x) / FS, 2),
                          peak_dbfs=round(20 * np.log10(max(peak, 1e-12)), 1))
    print(f"{name:32s} {len(x)/FS:6.1f} s  peak {20*np.log10(max(peak, 1e-12)):5.1f} dBFS")


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    manifest = {}

    # 01 – sweep L, så R: gir ekte stereo-IR (LL, LR, RL, RR)
    s, inv = ess()
    np.save(OUT / "_sweep_inverse.npy", inv)
    write("01_sweep_true_stereo.wav",
          [stereo(s, "L"), silence(TAIL), stereo(s, "R"), silence(TAIL)],
          dict(desc="ESS 20Hz-22kHz 15s -6dBFS, først kun L, så kun R",
               sweep_starts_s=[LEAD, LEAD + 15 + TAIL]), manifest)

    # 02 – samme sweep i begge kanaler (mono-inn)
    write("02_sweep_mono.wav", [stereo(s, "LR"), silence(TAIL)],
          dict(desc="ESS i L+R samtidig", sweep_starts_s=[LEAD]), manifest)

    # 03 – impulser: L, R, begge
    imp = np.zeros(int(0.01 * FS))
    imp[0] = db(-6)
    write("03_impulses.wav",
          [stereo(imp, "L"), silence(TAIL), stereo(imp, "R"), silence(TAIL),
           stereo(imp, "LR"), silence(TAIL)],
          dict(desc="Enkelt-sample klikk -6dBFS: L, R, L+R"), manifest)

    # 04 – rosa støy: kort burst + lang (stasjonær hale + avklang)
    short = fade(pink(int(0.3 * FS)), 2) * db(-18)
    long_ = fade(pink(int(4.0 * FS)), 10) * db(-18)
    write("04_pink_bursts.wav",
          [stereo(short, "LR"), silence(TAIL), stereo(long_, "LR"), silence(TAIL)],
          dict(desc="Rosa støy -18dBFS RMS: 0.3s burst, så 4s burst"), manifest)

    # 05 – sinustoner: avslører modulasjon/chorus i halen
    blocks, freqs = [], [125, 500, 1000, 4000]
    for f in freqs:
        t = np.arange(int(4.0 * FS)) / FS
        blocks += [stereo(fade(np.sin(2 * np.pi * f * t), 10) * db(-12), "LR"),
                   silence(15)]
    write("05_sine_tones.wav", blocks,
          dict(desc="4s sinus -12dBFS, 15s pause", freqs_hz=freqs), manifest)

    # 06 – syntetiske transienter (skarptromme/klapp-aktig)
    def hit(decay_ms, hp_tone=None):
        n = int(0.4 * FS)
        t = np.arange(n) / FS
        x = rng.standard_normal(n) * np.exp(-t / (decay_ms / 1000))
        if hp_tone:
            x += 2 * np.sin(2 * np.pi * hp_tone * t) * np.exp(-t / 0.05)
        return fade(x / np.max(np.abs(x)), 1) * db(-8)
    write("06_transients.wav",
          [stereo(hit(60, 190), "LR"), silence(TAIL),
           stereo(hit(25), "LR"), silence(TAIL)],
          dict(desc="Syntetisk skarp (støy+190Hz) og klapp, -8dBFS peak"), manifest)

    # 07 – stillhet: støygulv i kjeden
    write("07_silence.wav", [silence(10)], dict(desc="10s stillhet – støygulv"),
          manifest)

    (OUT / "manifest.json").write_text(json.dumps(manifest, indent=2, ensure_ascii=False))


if __name__ == "__main__":
    main()
