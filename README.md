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

## Nordhall Rack

Frittstående effektrack for Windows (`Nordhall Rack.exe`):
- **Lydkort:** ASIO, Windows Audio (WASAPI) og DirectSound. Fungerer med USB-lydkort og Dante Virtual Soundcard (velg ASIO for lavest latens).
- **10 kanaler inn og ut.** Hver plugin-slot har eget inngangsvalg (stereopar eller mono) og utgangspar, og kan *erstatte* eller *legge til* på utgangen.
- **Tredjeparts VST3:** skannes via «Plugins...». Slotene kjøres i rekkefølge, med bypass, plugin-vindu og flytting opp/ned.
- **Nivåmålere** for alle 10 inn og ut, og visning av CPU og latens.
- **Husker** lydkort, plugins og hele racket (også plugin-innstillinger). Kan starte automatisk med Windows.
- **Ukoblede kanaler** er stille som standard («Slipp gjennom urørte kanaler» sender dem rett igjennom).

Innstillingene lagres i `%APPDATA%\NordhallRack\`.

## Installere på Windows

1. Gå til **Actions → build → siste kjøring → Artifacts → Nordhall-Windows** og last ned. Ved tagget versjon ligger den under **Releases**.
2. **VST3:** kopier mappen `Nordhall.vst3` til `C:\Program Files\Common Files\VST3\` og skann på nytt i verten (VST Rack, Nordhall Rack …).
3. **Frittstående:** `Nordhall.exe` er reverben alene med eget lydkortvalg. `Nordhall Rack.exe` er racket. Begge kjører uten installasjon.

## Utvikling

```
dsp/NordhallReverb.h        reverb-motoren (ren C++17, ingen avhengigheter)
plugin/                     JUCE-wrapper (VST3 + Standalone)
rack/                       Nordhall Rack (VST3-vert, 10 kanaler)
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
JUCE hentes automatisk (8.0.4). ASIO: legg til `-DNORDHALL_ASIO_SDK=<sti>` (CI henter SDK-en fra Steinberg).
JUCE og ASIO SDK brukes under GPLv3.
