// Breakdown Builder (WOLLER) - built-in sounds and player.
#include "Synth.h"
#include <cmath>

namespace bb
{
namespace
{
constexpr double kPi = 3.14159265358979323846;

struct Bq
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void set (int type, double f, double q, double sr)   // 0 lp, 1 hp, 2 bp
    {
        f = std::clamp (f, 10.0, sr * 0.45);
        const double w = 2 * kPi * f / sr, cw = std::cos (w), al = std::sin (w) / (2 * q), a0 = 1 + al;
        if (type == 0) { b0 = (1 - cw) / 2; b1 = 1 - cw; b2 = (1 - cw) / 2; }
        else if (type == 1) { b0 = (1 + cw) / 2; b1 = -(1 + cw); b2 = (1 + cw) / 2; }
        else { b0 = al; b1 = 0; b2 = -al; }
        b0 /= a0; b1 /= a0; b2 /= a0; a1 = -2 * cw / a0; a2 = (1 - al) / a0;
    }
    float p (float x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return (float) y; }
};

struct Noise
{
    uint32_t s;
    explicit Noise (uint32_t seed) : s (seed) {}
    float next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (float) ((int32_t) s) / 2147483648.0f; }
};

std::shared_ptr<Sample> make (int n) { auto x = std::make_shared<Sample>(); x->l.assign ((size_t) n, 0.0f); x->r.assign ((size_t) n, 0.0f); return x; }

void normalise (Sample& s, float peak = 0.8f)
{
    float pk = 1e-9f;
    for (size_t i = 0; i < s.l.size(); ++i) pk = std::max ({ pk, std::abs (s.l[i]), std::abs (s.r[i]) });
    for (size_t i = 0; i < s.l.size(); ++i) { s.l[i] *= peak / pk; s.r[i] *= peak / pk; }
    // short fades so nothing clicks
    const int fo = std::min ((int) s.l.size() / 4, 64);
    for (int i = 0; i < fo; ++i)
    {
        const float g = (float) i / (float) fo;
        s.l[s.l.size() - 1 - (size_t) i] *= g;
        s.r[s.r.size() - 1 - (size_t) i] *= g;
    }
}

// metallic partials (the classic 808 cymbal set)
float metal (double t, double scale)
{
    static const double f[6] = { 205.3, 304.4, 369.6, 522.7, 540.0, 800.0 };
    float m = 0.0f;
    for (double fr : f) m += std::sin (2 * kPi * fr * scale * t) > 0 ? 1.0f : -1.0f;
    return m / 6.0f;
}

SampleRef kick (double sr, bool thin, double endF = 48.0, double sweep = 150.0, double decay = 6.5, double drive = 1.6, double len = 0.45)
{
    const int n = (int) (sr * len);
    auto s = make (n);
    Noise nz (11);
    double ph = 0.0;
    Bq hp1, hp2;
    hp1.set (1, 190, 0.707, sr);
    hp2.set (1, 190, 0.707, sr);
    for (int i = 0; i < n; ++i)
    {
        const double t = i / sr, f = endF + sweep * std::exp (-t * 35.0);
        ph += 2 * kPi * f / sr;
        float y = (float) (std::sin (ph) * std::exp (-t * decay));
        if (t < 0.004) y += nz.next() * 0.5f * (float) (1.0 - t / 0.004);
        y = std::tanh ((float) drive * y);
        if (thin) y = hp2.p (hp1.p (y));
        s->l[(size_t) i] = s->r[(size_t) i] = y;
    }
    normalise (*s, thin ? 0.6f : 0.9f);
    return s;
}

SampleRef noiseShot (double sr, double len, int type, double f, double q, double decay, double attack, uint32_t seed, double toneF = 0.0, double toneAmt = 0.0, double toneDecay = 20.0)
{
    const int n = (int) (sr * len);
    auto s = make (n);
    Noise nl (seed), nr (seed * 7 + 3);
    Bq fl, fr, fl2, fr2;
    fl.set (type, f, q, sr); fr.set (type, f, q, sr); fl2.set (type, f, q, sr); fr2.set (type, f, q, sr);
    for (int i = 0; i < n; ++i)
    {
        const double t = i / sr;
        const double env = (attack > 0 ? std::min (1.0, t / attack) : 1.0) * std::exp (-t * decay);
        const float tone = toneAmt > 0 ? (float) (std::sin (2 * kPi * toneF * t) * std::exp (-t * toneDecay) * toneAmt) : 0.0f;
        s->l[(size_t) i] = fl2.p (fl.p (nl.next())) * (float) env + tone;
        s->r[(size_t) i] = fr2.p (fr.p (nr.next())) * (float) env + tone;
    }
    normalise (*s);
    return s;
}

SampleRef clap (double sr)
{
    const int n = (int) (sr * 0.35);
    auto s = make (n);
    Noise nz (5), nz2 (9);
    Bq bl, br;
    bl.set (2, 1200, 1.2, sr); br.set (2, 1250, 1.2, sr);
    for (int i = 0; i < n; ++i)
    {
        const double t = i / sr;
        double env = std::exp (-t * 11.0) * 0.6;
        for (double o : { 0.0, 0.010, 0.021 })
            if (t >= o) env += std::exp (-(t - o) * 180.0);
        s->l[(size_t) i] = bl.p (nz.next()) * (float) env;
        s->r[(size_t) i] = br.p (nz2.next()) * (float) env;
    }
    normalise (*s);
    return s;
}

SampleRef tonal (double sr, double len, double f0, double f1, double drop, double decay, double noiseAmt, double fm = 0.0, double fmIndex = 0.0)
{
    const int n = (int) (sr * len);
    auto s = make (n);
    Noise nz (77);
    double ph = 0.0, mph = 0.0;
    for (int i = 0; i < n; ++i)
    {
        const double t = i / sr, f = f1 + (f0 - f1) * std::exp (-t * drop);
        mph += 2 * kPi * fm / sr;
        ph += 2 * kPi * f / sr + (fm > 0 ? fmIndex * std::exp (-t * 8.0) * std::cos (mph) * 2 * kPi * fm / sr : 0.0);
        const float y = (float) (std::sin (ph) * std::exp (-t * decay)) + (t < 0.01 ? nz.next() * (float) noiseAmt : 0.0f);
        s->l[(size_t) i] = s->r[(size_t) i] = y;
    }
    normalise (*s);
    return s;
}

SampleRef cymbal (double sr, double len, double scale, double hpF, double decay, double noiseMix, uint32_t seed)
{
    const int n = (int) (sr * len);
    auto s = make (n);
    Noise nl (seed), nr (seed + 1);
    Bq hl, hr, hl2, hr2;
    hl.set (1, hpF, 0.707, sr); hr.set (1, hpF, 0.707, sr); hl2.set (1, hpF, 0.707, sr); hr2.set (1, hpF, 0.707, sr);
    for (int i = 0; i < n; ++i)
    {
        const double t = i / sr, env = std::exp (-t * decay);
        const float m = metal (t, scale);
        s->l[(size_t) i] = hl2.p (hl.p (m * (1.0f - (float) noiseMix) + nl.next() * (float) noiseMix)) * (float) env;
        s->r[(size_t) i] = hr2.p (hr.p (m * (1.0f - (float) noiseMix) + nr.next() * (float) noiseMix)) * (float) env;
    }
    normalise (*s);
    return s;
}

SampleRef bassNote (double sr, double f, bool mid)
{
    // a bass note, not a kick: soft 12 ms attack, steady pitch, gentle release
    const int n = (int) (sr * 0.17);
    auto s = make (n);
    double ph = 0.0;
    for (int i = 0; i < n; ++i)
    {
        const double t = i / sr;
        ph += 2 * kPi * f / sr;
        const double env = std::min (1.0, t / 0.012) * (t > 0.12 ? std::max (0.0, 1.0 - (t - 0.12) / 0.05) : 1.0);
        double y = std::sin (ph);
        if (mid) y = std::tanh (2.5 * (y + 0.35 * std::sin (2.0 * ph) + 0.2 * std::sin (3.0 * ph)));
        s->l[(size_t) i] = s->r[(size_t) i] = (float) (y * env);
    }
    normalise (*s);
    return s;
}

SampleRef cowbell (double sr)
{
    const int n = (int) (sr * 0.35);
    auto s = make (n);
    Bq bp;
    bp.set (2, 1800, 1.0, sr);
    for (int i = 0; i < n; ++i)
    {
        const double t = i / sr;
        const float sq = (std::sin (2 * kPi * 540 * t) > 0 ? 0.5f : -0.5f) + (std::sin (2 * kPi * 800 * t) > 0 ? 0.5f : -0.5f);
        s->l[(size_t) i] = s->r[(size_t) i] = bp.p (sq) * (float) std::exp (-t * 11.0);
    }
    normalise (*s);
    return s;
}

SampleRef vocal (double sr)
{
    // a stand-in vocal shot: a short "ah" (a buzzy G with two vowel formants)
    const int n = (int) (sr * 0.35);
    auto s = make (n);
    double ph = 0.0, b1 = 0.0, b2 = 0.0, l1 = 0.0, l2 = 0.0;
    for (int i = 0; i < n; ++i)
    {
        const double t = i / sr;
        ph += 196.0 * (1.0 + 0.01 * std::sin (2 * kPi * 5.5 * t)) / sr;
        if (ph >= 1.0) ph -= 1.0;
        const double src = 2.0 * ph - 1.0;
        const double f1 = 2.0 * std::sin (kPi * 750.0 / sr), f2 = 2.0 * std::sin (kPi * 1200.0 / sr);
        l1 += f1 * b1; b1 += f1 * (src - l1 - 0.15 * b1);
        l2 += f2 * b2; b2 += f2 * (src - l2 - 0.15 * b2);
        const double env = std::min (1.0, t / 0.02) * (t > 0.25 ? std::max (0.0, 1.0 - (t - 0.25) / 0.1) : 1.0);
        s->l[(size_t) i] = s->r[(size_t) i] = (float) ((b1 + 0.6 * b2) * env);
    }
    normalise (*s);
    return s;
}

SampleRef acid (double sr)
{
    // a stand-in 303-ish note: a saw on G through a resonant low-pass that closes fast
    const int n = (int) (sr * 0.22);
    auto s = make (n);
    double ph = 0.0, lp = 0.0, bp = 0.0;
    for (int i = 0; i < n; ++i)
    {
        const double t = i / sr;
        ph += 98.0 / sr;
        if (ph >= 1.0) ph -= 1.0;
        const double saw = 2.0 * ph - 1.0;
        const double fc = 300.0 + 2600.0 * std::exp (-t * 18.0), f = 2.0 * std::sin (kPi * fc / sr), q = 0.12;
        lp += f * bp;
        bp += f * (saw - lp - q * bp);
        const double env = std::min (1.0, t / 0.002) * std::exp (-t * 7.0);
        s->l[(size_t) i] = s->r[(size_t) i] = (float) (std::tanh (1.6 * lp) * env);
    }
    normalise (*s);
    return s;
}

SampleRef rumble (double sr)
{
    // a stand-in rumble: a low G thump with a long, dark, slightly distorted tail
    const int n = (int) (sr * 0.6);
    auto s = make (n);
    Noise nz (77);
    double ph = 0.0, lp = 0.0;
    for (int i = 0; i < n; ++i)
    {
        const double t = i / sr;
        ph += 2 * kPi * (49.0 + 30.0 * std::exp (-t * 25.0)) / sr;
        lp += 0.02 * (nz.next() - lp);
        const double env = std::min (1.0, t / 0.01) * std::exp (-t * 3.5);
        const double y = std::tanh (2.2 * (std::sin (ph) + 3.0 * lp)) * env;
        s->l[(size_t) i] = s->r[(size_t) i] = (float) y;
    }
    normalise (*s);
    return s;
}

SampleRef stab (double sr)
{
    // screech: a bent, distorted saw through a sweeping band-pass
    const int n = (int) (sr * 0.38);
    auto s = make (n);
    double ph = 0.0;
    Bq bp;
    for (int i = 0; i < n; ++i)
    {
        const double t = i / sr;
        const double f = 820.0 * (1.0 + 0.5 * std::exp (-t * 30.0)) * (1.0 + 0.03 * std::sin (2 * kPi * 31.0 * t));
        ph += f / sr;
        const double saw = 2.0 * (ph - std::floor (ph)) - 1.0;
        if (i % 32 == 0) bp.set (2, 1500.0 + 4000.0 * std::exp (-t * 9.0), 2.5, sr);
        const float y = std::tanh (4.0f * bp.p ((float) saw)) * (float) std::exp (-t * 6.0);
        s->l[(size_t) i] = y;
        s->r[(size_t) i] = y * 0.9f;
    }
    normalise (*s, 0.7f);
    return s;
}

SampleRef impact (double sr)
{
    const int n = (int) (sr * 2.5);
    auto s = make (n);
    Noise nl (31), nr (37);
    Bq ll, lr;
    ll.set (0, 1800, 0.707, sr); lr.set (0, 1800, 0.707, sr);
    double ph = 0.0;
    for (int i = 0; i < n; ++i)
    {
        const double t = i / sr, f = 34.0 + 30.0 * std::exp (-t * 6.0);
        ph += 2 * kPi * f / sr;
        const float sub = (float) (std::sin (ph) * std::exp (-t * 1.6));
        const float nE = (float) (std::exp (-t * 7.0) * 0.5 + std::exp (-t * 1.2) * 0.08);
        s->l[(size_t) i] = std::tanh (1.3f * (sub + ll.p (nl.next()) * nE));
        s->r[(size_t) i] = std::tanh (1.3f * (sub + lr.p (nr.next()) * nE));
    }
    normalise (*s, 0.85f);
    return s;
}

SampleRef sweepSound (double sr, int n, bool up)
{
    n = std::max (n, (int) (sr * 0.1));
    auto s = make (n);
    Noise nl (41), nr (43);
    Bq bl, br;
    double ph = 0.0;
    for (int i = 0; i < n; ++i)
    {
        const double x = (double) i / n, t = i / sr;
        const double fc = up ? 300.0 * std::pow (8000.0 / 300.0, x) : 7000.0 * std::pow (150.0 / 7000.0, x);
        if (i % 32 == 0) { bl.set (2, fc, 3.0, sr); br.set (2, fc * 1.03, 3.0, sr); }
        const double tf = up ? 180.0 * std::pow (8.0, x) : 400.0 * std::pow (0.1, x);
        ph += tf / sr;
        const float tone = (float) (std::sin (2 * kPi * ph) * 0.25);
        const float env = up ? (float) std::pow (x, 1.6) : (float) std::pow (1.0 - x, 1.4);
        s->l[(size_t) i] = (bl.p (nl.next()) * 2.0f + tone) * env;
        s->r[(size_t) i] = (br.p (nr.next()) * 2.0f + tone) * env;
        (void) t;
    }
    normalise (*s, 0.6f);
    return s;
}
} // namespace

void Sounds::build (double sampleRate, double bpm, double revCrashBeats)
{
    sr = sampleRate;
    auto set = [&] (Role r, SampleRef x) { s[(size_t) r] = std::move (x); };
    set (Role::Kick, kick (sr, false));
    set (Role::KickThin, kick (sr, true));
    set (Role::KickTop, kick (sr, true, 60.0, 220.0, 11.0, 2.4, 0.3));   // click and body, no low end
    set (Role::KickSecondary, kick (sr, false, 54.0, 170.0, 8.0, 2.2, 0.4));    // a different, tighter kick
    set (Role::KickThird, kick (sr, false, 46.0, 210.0, 5.5, 3.0, 0.5));        // harder, more driven
    set (Role::KickRolling, kick (sr, false, 62.0, 120.0, 18.0, 1.8, 0.18));    // short rolling hits
    set (Role::Bass, bassNote (sr, 49.0, false));     // sub: a soft low sine on the off-beat
    set (Role::MidBass, bassNote (sr, 98.0, true));   // mid bass: brighter, a little buzz
    set (Role::BassPunchy, bassNote (sr, 49.0, true));   // bass punchy: low and tight, a little buzz
    set (Role::HardcoreStab, kick (sr, false, 82.0, 300.0, 7.5, 9.0, 0.32));   // a hardcore kick as a stab: short, pitched up, heavily driven
    set (Role::Snare, noiseShot (sr, 0.3, 2, 3200, 0.8, 14.0, 0.0, 3, 190.0, 0.9, 25.0));
    set (Role::GhostSnare, noiseShot (sr, 0.22, 2, 3600, 0.8, 20.0, 0.0, 4, 200.0, 0.6, 30.0));
    set (Role::Clap, clap (sr));
    set (Role::Toms, tonal (sr, 0.45, 160.0, 115.0, 18.0, 8.0, 0.3));
    set (Role::ClosedHat, noiseShot (sr, 0.08, 1, 7500, 0.707, 60.0, 0.0, 21));
    set (Role::OpenHat, noiseShot (sr, 0.55, 1, 7000, 0.707, 6.5, 0.0, 22));
    set (Role::Ride, cymbal (sr, 1.2, 2.2, 4000, 3.2, 0.35, 23));
    set (Role::Rim, tonal (sr, 0.06, 1700.0, 1650.0, 50.0, 80.0, 0.6));
    set (Role::Shaker, noiseShot (sr, 0.09, 2, 6500, 1.2, 40.0, 0.006, 24));
    set (Role::Conga, tonal (sr, 0.3, 300.0, 255.0, 25.0, 12.0, 0.15));
    set (Role::Cowbell, cowbell (sr));
    set (Role::Tambourine, noiseShot (sr, 0.25, 1, 6500, 0.9, 15.0, 0.002, 25, 7200.0, 0.3, 18.0));
    set (Role::MetalHit, tonal (sr, 0.8, 310.0, 300.0, 4.0, 6.0, 0.4, 1147.0, 4.0));
    set (Role::Crash, cymbal (sr, 2.5, 1.6, 3000, 1.8, 0.55, 26));
    set (Role::Impact, impact (sr));
    set (Role::Stab, stab (sr));
    set (Role::ScreechRiser, stab (sr));
    set (Role::Rumble, rumble (sr));
    set (Role::Acid, acid (sr));
    set (Role::Vocal, vocal (sr));
    set (Role::VocalChop, vocal (sr));
    set (Role::Riser, sweepSound (sr, (int) (sr * 4.0), true));
    set (Role::Noise, sweepSound (sr, (int) (sr * 2.0), true));   // the lead-in noise swell
    set (Role::Downlifter, sweepSound (sr, (int) (sr * 2.0), false));
    // reverse crash: a crash played backwards, exactly revCrashBeats long so it ends on the drop
    {
        const int n = std::max (1, (int) (revCrashBeats * 60.0 / std::max (40.0, bpm) * sr));
        auto c = cymbal (sr, n / sr + 0.01, 1.6, 3000, 4.0 / std::max (0.2, n / sr), 0.55, 27);
        auto r = make (n);
        for (int i = 0; i < n; ++i)
        {
            const int j = std::min (c->size() - 1, n - 1 - i);
            r->l[(size_t) i] = c->l[(size_t) j];
            r->r[(size_t) i] = c->r[(size_t) j];
        }
        normalise (*r, 0.7f);
        set (Role::RevCrash, r);
    }
}

SampleRef Sounds::get (Role r) const { return s[(size_t) std::clamp ((int) r, 0, (int) Role::Count - 1)]; }

SampleRef Sounds::sweep (Role r, int n) const { return sweepSound (sr, n, r == Role::Riser); }

// ================================================================ player
void Player::trigger (SampleRef smp, double rate, float gain, int delay, int group, bool chokes)
{
    if (smp == nullptr || smp->size() == 0) return;
    if (chokes && group != 0)
        for (auto& x : v)
            if (x.active && x.group == group && ! x.choking) x.choking = true;
    // free voice, or steal the oldest-sounding one
    Voice* best = nullptr;
    for (auto& x : v) if (! x.active) { best = &x; break; }
    if (best == nullptr)
    {
        double far = -1.0;
        for (auto& x : v) if (x.pos > far) { far = x.pos; best = &x; }
    }
    best->smp = std::move (smp);
    best->pos = 0.0;
    best->rate = rate;
    best->gain = gain;
    best->fade = 1.0f;
    best->delay = std::max (0, delay);
    best->group = chokes ? 0 : group;
    best->active = true;
    best->choking = false;
}

void Player::render (float* l, float* r, int n)
{
    for (auto& x : v)
    {
        if (! x.active) continue;
        const Sample& s = *x.smp;
        const int len = s.size();
        int i = 0;
        if (x.delay > 0)
        {
            const int d = std::min (x.delay, n);
            x.delay -= d;
            i = d;
        }
        for (; i < n; ++i)
        {
            const int k = (int) x.pos;
            if (k + 1 >= len) { x.active = false; break; }
            const float fr = (float) (x.pos - k);
            float g = x.gain;
            if (x.choking) { x.fade -= 1.0f / 256.0f; if (x.fade <= 0.0f) { x.active = false; break; } g *= x.fade; }
            l[i] += (s.l[(size_t) k] + (s.l[(size_t) k + 1] - s.l[(size_t) k]) * fr) * g;
            r[i] += (s.r[(size_t) k] + (s.r[(size_t) k + 1] - s.r[(size_t) k]) * fr) * g;
            x.pos += x.rate;
        }
        if (! x.active) x.smp.reset();
    }
}

void Player::allOff()
{
    for (auto& x : v) { x.active = false; x.smp.reset(); }
}

int Player::activeVoices() const
{
    int c = 0;
    for (auto& x : v) c += x.active;
    return c;
}
} // namespace bb
