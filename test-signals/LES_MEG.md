# Testsignaler – opptak gjennom Lexicon 960 / Bricasti M7

Alle filene er i 48 kHz, 24-bit og stereo. Spill dem gjennom reverben og ta opp det som kommer tilbake.

| Fil | Lengde | Hva den måler |
|---|---|---|
| 01_sweep_true_stereo.wav | 71 s | **Viktigst.** Full stereo-impulsrespons (L→L/R, R→L/R) |
| 02_sweep_mono.wav | 36 s | IR med samme signal inn i begge kanaler |
| 03_impulses.wav | 61 s | Klikk. Brukes til kontroll og til tidlige refleksjoner |
| 04_pink_bursts.wav | 45 s | Avklang per frekvensbånd og tetthet |
| 05_sine_tones.wav | 77 s | Modulasjon/chorus i halen (avgjørende for Lexicon-lyden) |
| 06_transients.wav | 42 s | Syntetisk skarptromme og klapp, for lytting |
| 07_silence.wav | 11 s | Støygulvet i kjeden |

## Oppsett

VST Rack spiller ikke av filer. Bruk derfor en DAW eller opptaker på PC-en (Reaper, Audacity e.l.) via Dante Virtual Soundcard eller Yamaha-USB:

```
PC (avspilling) → Yamaha → ut til 960/M7 → tilbake inn i Yamaha → PC (opptak)
```

- **Sample rate:** 48 kHz hele veien, uten konvertering. Ta opp i 24-bit WAV, stereo.
- **Reverben:** 100 % wet (Mix 100 / ingen dry). Slå av ekstra effekter som chorus og EQ, med mindre de er en del av programmet du vil fange.
- **Yamaha-kanalene:** helt flate. HPF, EQ og dynamikk av, fader på 0 dB.
- **Nivå:** sweepen er på −6 dBFS. Juster inngangsnivået på 960/M7 slik at det topper rundt −12 til −6 på enhetens meter, uten clipping. **Ikke endre nivået mellom filene.**
- **Opptak:** start opptaket *før* avspillingen og stopp først når halen har dødd helt ut. Ikke normaliser, trim eller fade noe.

## Én gang først: loopback (uten reverb)

Kjør `01_sweep_true_stereo.wav` og `07_silence.wav` gjennom samme kjede, men med reverben bypasset (eller med en kabel i stedet for enheten). Da kan jeg trekke ut forsinkelsen og fargingen fra konverterne, så bare reverben blir igjen.

## Hva du bør ta opp

Begynn med **ett program per enhet**: din favoritt-hall. Kjør alle filene 01–07 gjennom den.
Når det fungerer, legger du gjerne til et rom, en plate og en lang hall.

Skriv ned innstillingene for hvert program i en tekstfil, for eksempel:

```
M7 – Hall 3 – Decay 2.4 s, Predelay 20 ms, Size …, (alle parametere du ser)
```

## Filnavn

```
<enhet>_<program>_<testfil>.wav
f.eks.  M7_Hall3_01_sweep_true_stereo.wav
        960_RandomHall_05_sine_tones.wav
        LOOPBACK_01_sweep_true_stereo.wav
```

Legg opptakene i `~/reverb-vst/recordings/` på Linux-maskinen, eller send dem over på annen måte. Da kjører jeg analysen: RT60 per oktav, ekkotetthet, modulasjonsdybde og -rate, stereobredde og tidlige refleksjoner. Resultatet blir målet vi tuner pluginen mot.

Lytt også selv: kjør gjerne litt tørr vokal og skarptromme fra dine egne opptak gjennom de samme programmene, og send både den tørre og den våte versjonen.
