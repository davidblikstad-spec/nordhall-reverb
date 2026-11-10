# Nordhall

Algoritmisk reverb (VST3) med klangkarakter inspirert av **Lexicon 960** og **Bricasti M7**.
Dette er en egen implementasjon uten kode eller algoritmer fra produsentene. Den tunes mot målinger av ekte maskinvare.

## Algoritmer (v0.1)

| | Vintage Hall | Natural Hall |
|---|---|---|
| Inspirasjon | Lexicon 960 «Random Hall» | Bricasti M7 hall |
| Modulasjon | glattet tilfeldig, tydelig | svak sinus, nesten umerkelig |
| Løkke | allpass i hver FDN-linje (tettere, mykere hale) | ren FDN |
| Tidlige refleksjoner | 8 spredte | 22 tette, realistisk mønster |

Motor: pre-delay → tidlige refleksjoner + 4-trinns inngangsdiffusjon → 16-linjers FDN (Hadamard,
Hermite-interpolerte modulerte linjer, 3-bånds RT60-styrt demping) → bredde → lav-/høykutt.

## Parametere

Algorithm, Mix, Pre-delay, Size, Decay (RT60), Bass Mult/Xover, High Mult/Xover, Diffusion,
Mod Depth/Rate, Early/Late Level, Width, Low/High Cut.

## Installere på Windows

1. Gå til **Actions → build → siste kjøring → Artifacts → Nordhall-VST3-Windows** og last ned. Ved tagget versjon ligger den under **Releases**.
2. Pakk ut og kopier mappen `Nordhall.vst3` til `C:\Program Files\Common Files\VST3\`.
3. Skann plugins på nytt i Yamaha VST Rack.

## Utvikling

```
dsp/NordhallReverb.h        reverb-motoren (ren C++17, ingen avhengigheter)
plugin/                     JUCE-wrapper (VST3)
tools/render.cpp            offline-render av WAV gjennom motoren
tools/make_test_signals.py  testsignaler til opptak gjennom ekte maskinvare
tools/analyze.py            RT60/EDT per oktav, ekkotetthet, L/R-korrelasjon
tools/check_rt.py           regresjonstest (kjøres i CI)
test-signals/LES_MEG.md     opptaksprotokoll for 960/M7
```

```bash
python3 -m venv .venv && .venv/bin/pip install numpy scipy soundfile
.venv/bin/python tools/make_test_signals.py
g++ -std=c++17 -O2 -Idsp tools/render.cpp -o nordhall_render
./nordhall_render test-signals/02_sweep_mono.wav ut.wav algorithm=1 decay=3
.venv/bin/python tools/analyze.py ut.wav
```

Hele pluginen: `cmake -B build && cmake --build build --config Release --target Nordhall_VST3`.
JUCE hentes automatisk (8.0.4). JUCE er GPLv3 eller kommersielt lisensiert.
