#!/usr/bin/env python3
"""Regresjonstest: standardinnstillinger (decay 2.5 s, bassmult 1.2, highmult 0.5) skal gi riktig RT60."""
import sys
from analyze import analyze

ok = True
for f in sys.argv[1:]:
    r = analyze(f, quiet=True)
    b = r["bands"]
    checks = {
        "T30 1 kHz ≈ 2.5 s": 2.25 <= b[1000]["T30"] <= 2.75,
        "T30 125 Hz > 1 kHz (bass mult)": b[125]["T30"] > b[1000]["T30"],
        "T30 8 kHz < 1 kHz (high mult)": b[8000]["T30"] < 0.75 * b[1000]["T30"],
        "L/R ukorrelert (|iacc| < 0.2)": abs(r["iacc_tail"]) < 0.2,
    }
    for name, passed in checks.items():
        print(f"{'OK ' if passed else 'FEIL'} {f}: {name}")
        ok &= passed
sys.exit(0 if ok else 1)
