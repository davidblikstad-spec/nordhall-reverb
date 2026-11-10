// Offline-render: kjører en WAV-fil gjennom Nordhall-motoren (100 % vått) og skriver float32-WAV.
//   nordhall_render inn.wav ut.wav [param=verdi ...]
//   f.eks. nordhall_render 02_sweep_mono.wav ut.wav algorithm=1 decay=3.2 size=1.2
#include "NordhallReverb.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#if defined(__SSE__) || defined(_M_X64)
#include <xmmintrin.h>
#endif

namespace {

struct Wav {
    int channels = 0, rate = 0;
    std::vector<float> data;   // interleaved
};

uint32_t rd32(const unsigned char* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }
uint16_t rd16(const unsigned char* p) { return (uint16_t)(p[0] | (p[1] << 8)); }

bool readWav(const char* path, Wav& w) {
    FILE* f = std::fopen(path, "rb");
    if (!f) return false;
    std::vector<unsigned char> b;
    unsigned char tmp[65536];
    size_t n;
    while ((n = std::fread(tmp, 1, sizeof tmp, f)) > 0) b.insert(b.end(), tmp, tmp + n);
    std::fclose(f);
    if (b.size() < 12 || std::memcmp(b.data(), "RIFF", 4) || std::memcmp(b.data() + 8, "WAVE", 4)) return false;

    int fmtTag = 0, bits = 0;
    size_t pos = 12;
    const unsigned char* pcm = nullptr;
    size_t pcmBytes = 0;
    while (pos + 8 <= b.size()) {
        const unsigned char* c = b.data() + pos;
        const uint32_t len = rd32(c + 4);
        if (!std::memcmp(c, "fmt ", 4)) {
            fmtTag = rd16(c + 8);
            w.channels = rd16(c + 10);
            w.rate = (int)rd32(c + 12);
            bits = rd16(c + 22);
            if (fmtTag == 0xFFFE && len >= 40) fmtTag = rd16(c + 32);  // WAVE_FORMAT_EXTENSIBLE
        } else if (!std::memcmp(c, "data", 4)) {
            pcm = c + 8;
            pcmBytes = std::min<size_t>(len, b.size() - pos - 8);
        }
        pos += 8 + len + (len & 1);
    }
    if (!pcm || w.channels < 1) return false;

    const int bytes = bits / 8;
    const size_t count = pcmBytes / (size_t)bytes;
    w.data.resize(count);
    for (size_t i = 0; i < count; ++i) {
        const unsigned char* s = pcm + i * (size_t)bytes;
        if (fmtTag == 3 && bits == 32) { float v; std::memcpy(&v, s, 4); w.data[i] = v; }
        else if (fmtTag == 1 && bits == 16) w.data[i] = (int16_t)rd16(s) / 32768.f;
        else if (fmtTag == 1 && bits == 24) {
            int32_t v = s[0] | (s[1] << 8) | (s[2] << 16);
            if (v & 0x800000) v |= ~0xFFFFFF;
            w.data[i] = v / 8388608.f;
        } else if (fmtTag == 1 && bits == 32) w.data[i] = (int32_t)rd32(s) / 2147483648.f;
        else { std::fprintf(stderr, "Ustøttet WAV-format (tag %d, %d bit)\n", fmtTag, bits); return false; }
    }
    return true;
}

void put32(FILE* f, uint32_t v) { unsigned char b[4] = { (unsigned char)v, (unsigned char)(v >> 8), (unsigned char)(v >> 16), (unsigned char)(v >> 24) }; std::fwrite(b, 1, 4, f); }
void put16(FILE* f, uint16_t v) { unsigned char b[2] = { (unsigned char)v, (unsigned char)(v >> 8) }; std::fwrite(b, 1, 2, f); }

bool writeWavFloat(const char* path, const std::vector<float>& d, int ch, int rate) {
    FILE* f = std::fopen(path, "wb");
    if (!f) return false;
    const uint32_t bytes = (uint32_t)(d.size() * 4);
    std::fwrite("RIFF", 1, 4, f); put32(f, 36 + bytes); std::fwrite("WAVE", 1, 4, f);
    std::fwrite("fmt ", 1, 4, f); put32(f, 16); put16(f, 3); put16(f, (uint16_t)ch);
    put32(f, (uint32_t)rate); put32(f, (uint32_t)(rate * ch * 4)); put16(f, (uint16_t)(ch * 4)); put16(f, 32);
    std::fwrite("data", 1, 4, f); put32(f, bytes);
    std::fwrite(d.data(), 4, d.size(), f);
    std::fclose(f);
    return true;
}

} // namespace

int main(int argc, char** argv) {
#if defined(__SSE__) || defined(_M_X64)
    _mm_setcsr(_mm_getcsr() | 0x8040);  // flush-to-zero + denormals-are-zero
#endif
    if (argc < 3) {
        std::fprintf(stderr, "bruk: %s inn.wav ut.wav [algorithm=0|1 predelay= size= decay= bassmult= bassxover=\n"
                             "       highmult= highxover= diffusion= moddepth= modrate= early= late= width= lowcut= highcut=]\n", argv[0]);
        return 2;
    }
    Wav in;
    if (!readWav(argv[1], in)) { std::fprintf(stderr, "Klarte ikke lese %s\n", argv[1]); return 1; }

    nordhall::Params p;
    std::map<std::string, float*> keys = {
        { "predelay", &p.preDelayMs }, { "size", &p.size }, { "decay", &p.decaySec },
        { "bassmult", &p.bassMult }, { "bassxover", &p.bassXoverHz }, { "highmult", &p.highMult },
        { "highxover", &p.highXoverHz }, { "diffusion", &p.diffusion }, { "moddepth", &p.modDepth },
        { "modrate", &p.modRateHz }, { "early", &p.earlyLevelDb }, { "late", &p.lateLevelDb },
        { "width", &p.width }, { "lowcut", &p.lowCutHz }, { "highcut", &p.highCutHz },
        { "echotime", &p.echoTimeMs }, { "echofeedback", &p.echoFeedback }, { "echotone", &p.echoToneHz },
        { "echospread", &p.echoSpread }, { "echosend", &p.echoSendDb }, { "echodirect", &p.echoDirectDb } };
    for (int a = 3; a < argc; ++a) {
        std::string s = argv[a];
        const auto eq = s.find('=');
        if (eq == std::string::npos) { std::fprintf(stderr, "Ugyldig argument: %s\n", argv[a]); return 2; }
        const std::string k = s.substr(0, eq);
        const float v = std::strtof(s.c_str() + eq + 1, nullptr);
        if (k == "algorithm") p.algorithm = (int)v;
        else if (keys.count(k)) *keys[k] = v;
        else { std::fprintf(stderr, "Ukjent parameter: %s\n", k.c_str()); return 2; }
    }

    const size_t frames = in.data.size() / (size_t)in.channels;
    std::vector<float> L(frames), R(frames);
    for (size_t i = 0; i < frames; ++i) {
        L[i] = in.data[i * (size_t)in.channels];
        R[i] = in.data[i * (size_t)in.channels + (in.channels > 1 ? 1 : 0)];
    }

    nordhall::Reverb rv;
    rv.prepare(in.rate);
    rv.setParams(p);
    const int block = 512;
    for (size_t i = 0; i < frames; i += block) {
        const int n = (int)std::min<size_t>(block, frames - i);
        rv.process(&L[i], &R[i], &L[i], &R[i], n);
    }

    std::vector<float> out(frames * 2);
    float peak = 0.f;
    bool bad = false;
    for (size_t i = 0; i < frames; ++i) {
        out[2 * i] = L[i]; out[2 * i + 1] = R[i];
        if (!std::isfinite(L[i]) || !std::isfinite(R[i])) bad = true;
        peak = std::max(peak, std::max(std::fabs(L[i]), std::fabs(R[i])));
    }
    if (!writeWavFloat(argv[2], out, 2, in.rate)) { std::fprintf(stderr, "Klarte ikke skrive %s\n", argv[2]); return 1; }
    std::printf("%s: %zu frames, peak %.1f dBFS%s\n", argv[2], frames, 20.0 * std::log10(std::max(peak, 1e-9f)),
                bad ? "  ** NaN/Inf! **" : "");
    return bad ? 3 : 0;
}
