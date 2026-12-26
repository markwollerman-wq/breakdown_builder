// Minimal WAV reader/writer for the engine tests (PCM 16/24/32-bit and float).
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

struct WavData { double sr = 0; int channels = 0; std::vector<float> mono; std::vector<float> left, right; };

inline bool readWav (const std::string& path, WavData& out)
{
    FILE* f = std::fopen (path.c_str(), "rb");
    if (! f) return false;
    std::vector<unsigned char> d;
    unsigned char buf[65536];
    size_t n;
    while ((n = std::fread (buf, 1, sizeof buf, f)) > 0) d.insert (d.end(), buf, buf + n);
    std::fclose (f);
    if (d.size() < 44 || std::memcmp (d.data(), "RIFF", 4) || std::memcmp (d.data() + 8, "WAVE", 4)) return false;
    size_t p = 12;
    int fmt = 0, ch = 0, bits = 0;
    uint32_t sr = 0;
    while (p + 8 <= d.size())
    {
        uint32_t sz; std::memcpy (&sz, d.data() + p + 4, 4);
        if (! std::memcmp (d.data() + p, "fmt ", 4))
        {
            uint16_t f16, c16, b16; std::memcpy (&f16, d.data() + p + 8, 2); std::memcpy (&c16, d.data() + p + 10, 2);
            std::memcpy (&sr, d.data() + p + 12, 4); std::memcpy (&b16, d.data() + p + 22, 2);
            fmt = f16; ch = c16; bits = b16;
            if (fmt == 0xFFFE && sz >= 26) { uint16_t sub; std::memcpy (&sub, d.data() + p + 32, 2); fmt = sub; }
        }
        else if (! std::memcmp (d.data() + p, "data", 4))
        {
            const int bps = bits / 8;
            const size_t frames = std::min<size_t> (sz, d.size() - p - 8) / (size_t) (bps * ch);
            out.sr = sr; out.channels = ch;
            out.mono.resize (frames); out.left.resize (frames); out.right.resize (frames);
            const unsigned char* q = d.data() + p + 8;
            for (size_t i = 0; i < frames; ++i)
            {
                float s[2] = { 0, 0 };
                for (int c = 0; c < ch; ++c)
                {
                    const unsigned char* x = q + (i * (size_t) ch + (size_t) c) * (size_t) bps;
                    float v = 0;
                    if (fmt == 3 && bits == 32) std::memcpy (&v, x, 4);
                    else if (bits == 16) v = (int16_t) (x[0] | x[1] << 8) / 32768.0f;
                    else if (bits == 24) v = (int32_t) ((uint32_t) x[0] << 8 | (uint32_t) x[1] << 16 | (uint32_t) x[2] << 24) / 2147483648.0f;
                    else if (bits == 32) { int32_t iv; std::memcpy (&iv, x, 4); v = iv / 2147483648.0f; }
                    if (c < 2) s[c] = v;
                }
                if (ch == 1) s[1] = s[0];
                out.left[i] = s[0]; out.right[i] = s[1]; out.mono[i] = 0.5f * (s[0] + s[1]);
            }
            return true;
        }
        p += 8 + sz + (sz & 1);
    }
    return false;
}

inline bool writeWav (const std::string& path, const std::vector<float>& l, const std::vector<float>& r, int sr)
{
    FILE* f = std::fopen (path.c_str(), "wb");
    if (! f) return false;
    const uint32_t frames = (uint32_t) l.size(), dataBytes = frames * 4, riff = 36 + dataBytes;
    auto w32 = [&] (uint32_t v) { std::fwrite (&v, 4, 1, f); };
    auto w16 = [&] (uint16_t v) { std::fwrite (&v, 2, 1, f); };
    std::fwrite ("RIFF", 1, 4, f); w32 (riff); std::fwrite ("WAVEfmt ", 1, 8, f); w32 (16); w16 (1); w16 (2); w32 ((uint32_t) sr);
    w32 ((uint32_t) sr * 4); w16 (4); w16 (16); std::fwrite ("data", 1, 4, f); w32 (dataBytes);
    for (uint32_t i = 0; i < frames; ++i)
        for (float v : { l[i], r[i] }) { const int16_t s = (int16_t) std::max (-32767.0f, std::min (32767.0f, v * 32767.0f)); w16 ((uint16_t) s); }
    std::fclose (f);
    return true;
}
