// super_test.cpp
// Offline checks for the TB Carlsbro Stingray Super DSP. Builds on Linux or macOS:
//   make -C Tests run      (writes demo WAVs to Tests/renders)
//
// 1. Preamp against the IM&RW test (April 1975): tone control swings and
//    input sensitivities as measured; Volumes and Master; Bright inputs
// 2. Suzz: fuzz, compression, Sustain and Gain knobs
// 3. Tremolo: rate and depth range as measured; off with the Tre/Rev f/switch
// 4. Reverb: a tail with Tre/Rev on, none off; bass cut on the reverb
// 5. Channel switches
// 6. Power amp and supply: clipping as measured, sag, ripple, re-entrant limiting
// 7. Stability sweep: control settings x 10 mV-4 V x 41 Hz-15 kHz, plus loud noise
// 8. Automation of every control while playing
// 9. CPU per second of audio
// 10. Demo renders (32-bit float WAV)

#include "../Source/DSP/SuperAmp.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <ctime>
#include <string>
#include <vector>

using namespace cbss;

static const double kPiT = 3.14159265358979323846;
static const int kSr = 44100;
static int failures = 0;

static void check (bool ok, const char* what)
{
    std::printf ("  %s  %s\n", ok ? "ok  " : "FAIL", what);
    if (! ok) ++failures;
}

static bool allFinite (const std::vector<float>& x, double limit)
{
    for (size_t i = 0; i < x.size(); ++i)
        if (! (x[i] == x[i]) || std::fabs (x[i]) > limit) return false;
    return true;
}

static double peakFrom (const std::vector<float>& x, size_t from)
{
    double p = 0.0;
    for (size_t i = from; i < x.size(); ++i) p = std::max (p, (double) std::fabs (x[i]));
    return p;
}

static double rmsFrom (const std::vector<float>& x, size_t from)
{
    double s = 0.0;
    for (size_t i = from; i < x.size(); ++i) s += (double) x[i] * x[i];
    return std::sqrt (s / (double) (x.size() - from));
}

static std::vector<float> sine (double f, double amp, double sec)
{
    std::vector<float> v ((size_t) (sec * kSr));
    for (size_t i = 0; i < v.size(); ++i) v[i] = (float) (amp * std::sin (2.0 * kPiT * f * i / kSr));
    return v;
}

static std::vector<float> run (SuperAmp& a, const std::vector<float>& in)
{
    std::vector<float> out (in.size());
    const int block = 256;
    for (size_t pos = 0; pos < in.size(); pos += block)
    {
        const int n = (int) ((in.size() - pos) < (size_t) block ? (in.size() - pos) : block);
        a.process (&in[pos], &out[pos], n);
    }
    return out;
}

// Preamp small-signal gains (dB) at f, run at the oversampled rate:
// Ch 1 output, Ch 2 output, mixer output.
struct PreGains { double ch1, ch2, mix; };

static PreGains pre (SuperAmp& a, double f, double amp = 0.01)
{
    a.resetPreamp();
    const double fs = a.oversampledRate();
    const int n = (int) (fs * 0.5);
    double p1 = 0.0, p2 = 0.0, pm = 0.0;
    for (int i = 0; i < n; ++i)
    {
        double c1, c2, m;
        a.probePreamp (amp * std::sin (2.0 * kPiT * f * i / fs), c1, c2, m);
        if (i > n / 2)
        {
            p1 = std::max (p1, std::fabs (c1));
            p2 = std::max (p2, std::fabs (c2));
            pm = std::max (pm, std::fabs (m));
        }
    }
    PreGains g;
    g.ch1 = 20.0 * std::log10 (p1 / amp + 1e-30);
    g.ch2 = 20.0 * std::log10 (p2 / amp + 1e-30);
    g.mix = 20.0 * std::log10 (pm / amp + 1e-30);
    return g;
}

static void writeWav (const std::string& path, const std::vector<float>& x, int sr)
{
    FILE* f = std::fopen (path.c_str(), "wb");
    if (! f) { std::printf ("  could not write %s\n", path.c_str()); return; }
    const unsigned int dataBytes = (unsigned int) (x.size() * 4);
    const unsigned int riff = 36 + dataBytes;
    const unsigned short fmt = 3, ch = 1, bits = 32, align = 4;
    const unsigned int rate = (unsigned int) sr, bps = rate * 4, fmtLen = 16;
    std::fwrite ("RIFF", 1, 4, f); std::fwrite (&riff, 4, 1, f);
    std::fwrite ("WAVEfmt ", 1, 8, f); std::fwrite (&fmtLen, 4, 1, f);
    std::fwrite (&fmt, 2, 1, f); std::fwrite (&ch, 2, 1, f);
    std::fwrite (&rate, 4, 1, f); std::fwrite (&bps, 4, 1, f);
    std::fwrite (&align, 2, 1, f); std::fwrite (&bits, 2, 1, f);
    std::fwrite ("data", 1, 4, f); std::fwrite (&dataBytes, 4, 1, f);
    std::fwrite (&x[0], 4, x.size(), f);
    std::fclose (f);
}

// Karplus-Strong plucked string as a stand-in for a DI guitar track.
static void pluck (std::vector<float>& buf, size_t start, double freq, double amp, double dur)
{
    const int period = (int) (kSr / freq + 0.5);
    std::vector<double> line (period);
    unsigned int seed = (unsigned int) (freq * 1000.0);
    for (int i = 0; i < period; ++i)
    {
        seed = seed * 1664525u + 1013904223u;
        line[i] = ((seed >> 8) / 16777216.0 * 2.0 - 1.0) * amp;
    }
    const size_t n = (size_t) (dur * kSr);
    int pos = 0;
    for (size_t i = 0; i < n && start + i < buf.size(); ++i)
    {
        const int nx = (pos + 1) % period;
        const double v = line[pos];
        line[pos] = 0.4985 * (line[pos] + line[nx]);
        pos = nx;
        buf[start + i] += (float) v;
    }
}

static std::vector<float> riff (double amp)
{
    std::vector<float> g ((size_t) (6.0 * kSr), 0.0f);
    const double notes[] = { 82.4, 110.0, 146.8, 110.0, 82.4, 123.5, 164.8, 98.0 };
    for (int k = 0; k < 8; ++k)
    {
        pluck (g, (size_t) (k * 0.5 * kSr), notes[k], amp, 0.9);
        pluck (g, (size_t) (k * 0.5 * kSr), notes[k] * 1.5, amp * 0.6, 0.9);
    }
    pluck (g, (size_t) (4.2 * kSr), 196.0, amp, 1.8);
    pluck (g, (size_t) (4.2 * kSr), 246.9, amp * 0.8, 1.8);
    pluck (g, (size_t) (4.2 * kSr), 293.7, amp * 0.7, 1.8);
    return g;
}

//==============================================================================
static double toneAt (int which, double v, double f)
{
    SuperAmp a;
    a.setCh2On (true);
    switch (which)
    {
        case 0: a.setCh1Bass (v); break;
        case 1: a.setMiddle (v); break;
        case 2: a.setCh1Treble (v); break;
        case 3: a.setPresence (v); break;
        case 4: a.setCh2Bass (v); break;
        default: a.setCh2Treble (v); break;
    }
    a.prepare (kSr);
    const PreGains g = pre (a, f);
    return which < 4 ? g.ch1 : g.ch2;
}

static void testPreamp()
{
    std::printf ("1. Preamp: the 1975 test's measurements\n");
    {
        SuperAmp a;
        a.prepare (kSr);
        check (a.circuitsBuilt(), "every netlist built with all its nodes");
    }

    // Tone control swings, cut to boost, as measured by IM&RW (April 1975)
    struct T { int which; const char* name; double f; double swing; };
    const T ts[] = {
        { 0, "Ch 1 Bass",     50.0,    15.0 },
        { 1, "Ch 1 Middle",   450.0,   13.0 },
        { 2, "Ch 1 Treble",   10000.0, 30.0 },
        { 3, "Ch 1 Presence", 10000.0, 9.5 },
        { 4, "Ch 2 Bass",     50.0,    14.3 },
        { 5, "Ch 2 Treble",   10000.0, 31.0 },
    };
    for (size_t i = 0; i < sizeof (ts) / sizeof (ts[0]); ++i)
    {
        const double c = toneAt (ts[i].which, 0.0, ts[i].f), m = toneAt (ts[i].which, 0.5, ts[i].f),
                     b = toneAt (ts[i].which, 1.0, ts[i].f);
        std::printf ("    %-13s -/0/+ @%.0f Hz: %.1f %.1f %.1f dB, swing %.1f dB (measured %.1f)\n",
                     ts[i].name, ts[i].f, c, m, b, b - c, ts[i].swing);
        char msg[160];
        std::snprintf (msg, sizeof (msg), "%s swing within 1.5 dB of the measured %.1f dB, cuts and boosts",
                       ts[i].name, ts[i].swing);
        check (std::fabs ((b - c) - ts[i].swing) < 1.5 && b > m && m > c, msg);
    }

    // Sensitivity for full power (40 V peak = 100 W into 8 ohms): Volume and
    // Master full, tone controls at 0, 1 kHz
    {
        struct S { int ch; bool bright; double mV; const char* name; };
        const S ss[] = { { 1, true, 38.0, "Ch 1 Bright" }, { 1, false, 48.0, "Ch 1 Normal" },
                         { 2, true, 54.0, "Ch 2 Bright" }, { 2, false, 68.0, "Ch 2 Normal" } };
        for (int i = 0; i < 4; ++i)
        {
            SuperAmp a;
            a.setCh1On (ss[i].ch == 1); a.setCh2On (ss[i].ch == 2);
            a.setCh1Volume (1.0); a.setCh2Volume (1.0); a.setMaster (1.0);
            if (ss[i].ch == 1) a.setCh1Bright (ss[i].bright); else a.setCh2Bright (ss[i].bright);
            a.prepare (kSr);
            const PreGains g = pre (a, 1000.0, 0.005);
            const double gain = std::pow (10.0, (ss[i].ch == 1 ? g.ch1 : g.ch2) / 20.0) * SuperAmp::powerAmpGain();
            const double mV = 40.0 / gain / std::sqrt (2.0) * 1000.0;
            std::printf ("    %-11s full power from %.1f mV rms (measured %.0f mV)\n", ss[i].name, mV, ss[i].mV);
            char msg[120];
            std::snprintf (msg, sizeof (msg), "%s sensitivity within 1 dB of the measured %.0f mV", ss[i].name, ss[i].mV);
            check (std::fabs (20.0 * std::log10 (mV / ss[i].mV)) < 1.0, msg);
        }
    }

    // Volumes and Master
    for (int w = 0; w < 3; ++w)
    {
        double prev = -1e9, g0 = 0.0, g10 = 0.0;
        bool mono = true;
        for (int s = 0; s <= 10; ++s)
        {
            SuperAmp a;
            if (w == 0) a.setCh1Volume (s / 10.0);
            else if (w == 1) { a.setCh1On (false); a.setCh2On (true); a.setCh2Volume (s / 10.0); }
            else a.setMaster (s / 10.0);
            a.prepare (kSr);
            const PreGains g = pre (a, 1000.0);
            const double v = w == 0 ? g.ch1 : (w == 1 ? g.ch2 : g.mix);
            if (v <= prev) mono = false;
            prev = v;
            if (s == 0) g0 = v;
            if (s == 10) g10 = v;
        }
        const char* nm = w == 0 ? "Ch 1 Volume" : (w == 1 ? "Ch 2 Volume" : "Master Volume");
        std::printf ("    %-13s 0 -> 10 @1 kHz: %.1f -> %.1f dB\n", nm, g0, g10);
        char msg[96];
        std::snprintf (msg, sizeof (msg), "%s monotonic over 0..10, range > 50 dB", nm);
        check (mono && g10 - g0 > 50.0, msg);
    }

    // Bright inputs: more top, the same lows
    for (int ch = 0; ch < 2; ++ch)
    {
        SuperAmp n, b;
        n.setCh2On (true); b.setCh2On (true);
        if (ch == 0) b.setCh1Bright (true); else b.setCh2Bright (true);
        n.prepare (kSr); b.prepare (kSr);
        const PreGains n200 = pre (n, 200.0), b200 = pre (b, 200.0), n6k = pre (n, 6000.0), b6k = pre (b, 6000.0);
        const double d200 = ch == 0 ? b200.ch1 - n200.ch1 : b200.ch2 - n200.ch2;
        const double d6k = ch == 0 ? b6k.ch1 - n6k.ch1 : b6k.ch2 - n6k.ch2;
        std::printf ("    Ch %d Bright vs Normal: 200 Hz %+.1f dB, 6 kHz %+.1f dB\n", ch + 1, d200, d6k);
        char msg[96];
        std::snprintf (msg, sizeof (msg), "Ch %d Bright input lifts 6 kHz by > 3 dB, 200 Hz within 1 dB", ch + 1);
        check (d6k > 3.0 && std::fabs (d200) < 1.0, msg);
    }
}

static double ch1Level (SuperAmp& a, double amp, double f = 200.0)
{
    return std::pow (10.0, pre (a, f, amp).ch1 / 20.0) * amp;
}

static double distortion (SuperAmp& a, double amp, double f)
{
    a.resetPreamp();
    const double fs = a.oversampledRate();
    const int n = (int) (fs * 0.4);
    double sc = 0.0, ss = 0.0, tot = 0.0;
    int cnt = 0;
    for (int i = 0; i < n; ++i)
    {
        double c1, c2, m;
        a.probePreamp (amp * std::sin (2.0 * kPiT * f * i / fs), c1, c2, m);
        if (i >= n / 2)
        {
            const double ph = 2.0 * kPiT * f * i / fs;
            sc += c1 * std::cos (ph); ss += c1 * std::sin (ph); tot += c1 * c1; ++cnt;
        }
    }
    const double fund = 2.0 * (sc * sc + ss * ss) / ((double) cnt * cnt);
    const double all = tot / cnt;
    return all > 0.0 ? std::sqrt (std::max (0.0, all - fund) / all) : 0.0;
}

static void testSuzz()
{
    std::printf ("2. Suzz\n");
    SuperAmp clean, fz;
    fz.setSuzzOn (true);
    clean.prepare (kSr); fz.prepare (kSr);
    const double dc = distortion (clean, 0.1, 200.0), df = distortion (fz, 0.1, 200.0);
    std::printf ("    100 mV at 200 Hz: distortion clean %.3f, Suzz %.3f\n", dc, df);
    check (dc < 0.02 && df > 0.25, "Suzz on: heavy fuzz where the clean channel is clean");

    const double lo = ch1Level (fz, 0.01), hi = ch1Level (fz, 1.0), cl = ch1Level (clean, 0.1);
    std::printf ("    Ch 1 out: Suzz 10 mV -> %.3f V, 1 V -> %.3f V; clean 100 mV -> %.3f V\n", lo, hi, cl);
    check (20.0 * std::log10 (hi / lo) < 8.0, "Suzz compresses: 40 dB more input, < 8 dB more output");
    check (hi > cl * 0.3 && hi < cl * 4.0, "Suzz at Gain 8.5 sits near the clean channel's level");

    double s[3], g[3];
    for (int k = 0; k < 3; ++k)
    {
        SuperAmp a, b;
        a.setSuzzOn (true); a.setSuzzSustain (k * 0.5);
        b.setSuzzOn (true); b.setSuzzGain (k * 0.5);
        a.prepare (kSr); b.prepare (kSr);
        s[k] = ch1Level (a, 0.002);
        g[k] = ch1Level (b, 0.3);
    }
    std::printf ("    2 mV in, Sustain 0/5/10: %.3f %.3f %.3f V\n", s[0], s[1], s[2]);
    check (s[2] > s[1] && s[1] > s[0], "Sustain raises the drive");
    std::printf ("    300 mV in, Gain 0/5/10: %.4f %.3f %.3f V\n", g[0], g[1], g[2]);
    check (g[2] > g[1] && g[1] > g[0] && g[0] < g[2] * 0.01, "Gain sets the Suzz level, from silent to full");
}

// Output envelope (per 2 ms) of a steady 1 kHz tone, from 1 s on
static void envelope (SuperAmp& a, std::vector<double>& env, double sec)
{
    const std::vector<float> o = run (a, sine (1000.0, 0.02, sec));
    const int win = kSr / 500;
    env.clear();
    for (size_t i = (size_t) kSr; i + win <= o.size(); i += win)
    {
        double p = 0.0;
        for (int k = 0; k < win; ++k) p = std::max (p, (double) std::fabs (o[i + k]));
        env.push_back (p);
    }
}

static void testTremolo()
{
    std::printf ("3. Tremolo (measured: 3.3 to 7.0 Hz; depth to 93%% at 3.3 Hz, 80%% at 7 Hz)\n");
    const double speeds[2] = { 0.0, 1.0 }, hz[2] = { 3.3, 7.0 }, depth[2] = { 0.93, 0.80 };
    for (int s = 0; s < 2; ++s)
    {
        SuperAmp a;
        a.setTreRevOn (true); a.setReverb (0.0); a.setTremDepth (1.0); a.setTremSpeed (speeds[s]);
        a.setSpeaker (false);
        a.prepare (kSr);
        std::vector<double> env;
        envelope (a, env, 4.0);
        double mx = 0.0, mn = 1e9;
        int crossings = 0;
        double mean = 0.0;
        for (size_t i = 0; i < env.size(); ++i) { mx = std::max (mx, env[i]); mn = std::min (mn, env[i]); mean += env[i]; }
        mean /= env.size();
        for (size_t i = 1; i < env.size(); ++i) if (env[i - 1] < mean && env[i] >= mean) ++crossings;
        const double rate = crossings / (env.size() * 0.002);
        const double d = (mx - mn) / mx;
        std::printf ("    Speed %s: %.2f Hz, depth %.0f%%\n", s ? "max" : "min", rate, d * 100.0);
        char msg[120];
        std::snprintf (msg, sizeof (msg), "Speed %s: %.1f Hz within 0.3 Hz, depth %.0f%% within 5%%",
                       s ? "max" : "min", hz[s], depth[s] * 100.0);
        check (std::fabs (rate - hz[s]) < 0.3 && std::fabs (d - depth[s]) < 0.05, msg);
    }
    {
        SuperAmp a;
        a.setTreRevOn (false); a.setTremDepth (1.0); a.setSpeaker (false);
        a.prepare (kSr);
        std::vector<double> env;
        envelope (a, env, 2.5);
        double mx = 0.0, mn = 1e9;
        for (size_t i = 0; i < env.size(); ++i) { mx = std::max (mx, env[i]); mn = std::min (mn, env[i]); }
        check ((mx - mn) / mx < 0.02, "Tre/Rev f/switch off: no tremolo");
    }
}

static void testReverb()
{
    std::printf ("4. Reverb\n");
    double tail[2], noteRms = 1.0;
    for (int on = 0; on < 2; ++on)
    {
        SuperAmp a;
        a.setTreRevOn (on == 1); a.setTremDepth (0.0); a.setReverb (0.8); a.setSpeaker (false);
        a.prepare (kSr);
        std::vector<float> in = sine (440.0, 0.1, 0.3);
        in.resize ((size_t) (2.0 * kSr), 0.0f);
        const std::vector<float> o = run (a, in);
        tail[on] = rmsFrom (std::vector<float> (o.begin() + (size_t) (0.5 * kSr), o.begin() + (size_t) (1.0 * kSr)), 0);
        noteRms = rmsFrom (std::vector<float> (o.begin() + (size_t) (0.1 * kSr), o.begin() + (size_t) (0.3 * kSr)), 0);
    }
    const double tailDb = 20.0 * std::log10 (tail[1] / noteRms + 1e-30);
    std::printf ("    rms 0.2-0.7 s after the note: Tre/Rev off %.5f, on %.5f (%.1f dB below the note)\n", tail[0], tail[1], -tailDb);
    check (tailDb > -26.0 && tailDb < -6.0 && tail[0] < tail[1] * 0.01,
           "reverb tail 6-26 dB below the note with Tre/Rev on (Reverb 8), none with it off");

    double lo, hi;
    {
        // Bass cut on the reverb: a low note's tail is much weaker than a mid note's
        double t[2];
        const double f[2] = { 82.0, 660.0 };
        for (int k = 0; k < 2; ++k)
        {
            SuperAmp a;
            a.setTreRevOn (true); a.setTremDepth (0.0); a.setReverb (0.8); a.setSpeaker (false);
            a.prepare (kSr);
            std::vector<float> in = sine (f[k], 0.1, 0.3);
            in.resize ((size_t) (1.5 * kSr), 0.0f);
            const std::vector<float> o = run (a, in);
            t[k] = rmsFrom (std::vector<float> (o.begin() + (size_t) (0.4 * kSr), o.begin() + (size_t) (0.9 * kSr)), 0);
        }
        lo = t[0]; hi = t[1];
    }
    std::printf ("    tail after 82 Hz %.5f, after 660 Hz %.5f\n", lo, hi);
    check (lo < hi * 0.35, "bass cut on the reverb (low notes send much less)");
}

static void testSwitches()
{
    std::printf ("5. Channel switches\n");
    {
        SuperAmp a, b;
        b.setCh2Volume (1.0); b.setCh2Treble (1.0);
        a.prepare (kSr); b.prepare (kSr);
        const std::vector<float> in = sine (330.0, 0.1, 0.5);
        const std::vector<float> oa = run (a, in), ob = run (b, in);
        double d = 0.0;
        for (size_t i = 0; i < oa.size(); ++i) d = std::max (d, (double) std::fabs (oa[i] - ob[i]));
        check (d < 1.0e-6, "Ch 2 switched off: its controls have no effect");

        SuperAmp c;
        c.setCh1On (false);
        c.prepare (kSr);
        const std::vector<float> oc = run (c, in);
        check (peakFrom (oc, oc.size() / 2) < 1.0e-6, "both channels off: silence");

        SuperAmp e;
        e.setCh1On (false); e.setCh2On (true);
        e.prepare (kSr);
        const std::vector<float> oe = run (e, in);
        check (peakFrom (oe, oe.size() / 2) > 0.005, "Ch 2 alone plays");
    }
    {
        SuperAmp a;
        a.prepare (kSr);
        const std::vector<float> in = sine (196.0, 0.3, 3.0);
        std::vector<float> out (in.size());
        const int block = 128;
        for (size_t pos = 0, k = 0; pos < in.size(); pos += block, ++k)
        {
            if (k % 37 == 0) a.setSuzzOn ((k / 37) % 2 == 1);
            if (k % 41 == 0) a.setTreRevOn ((k / 41) % 2 == 1);
            if (k % 53 == 0) a.setCh2On ((k / 53) % 2 == 1);
            if (k % 71 == 0) a.setCh1Bright ((k / 71) % 2 == 1);
            if (k % 79 == 0) a.setCh2Bright ((k / 79) % 2 == 1);
            if (k % 89 == 0) a.setCh1On ((k / 89) % 3 != 2);
            if (k % 97 == 0) a.setSpeaker ((k / 97) % 2 == 0);
            const int n = (int) std::min ((size_t) block, in.size() - pos);
            a.process (&in[pos], &out[pos], n);
        }
        check (allFinite (out, 4.0), "every switch toggled while playing: finite, bounded");
    }
}

static void testPowerAmp()
{
    std::printf ("6. Power amp and supply\n");
    SuperAmp a;
    a.setCh1Volume (1.0);
    a.setMaster (1.0);
    a.setSpeaker (false);
    a.prepare (kSr);
    const std::vector<float> in = sine (220.0, 0.3, 1.0);
    a.clearPeakAmps();
    const std::vector<float> o = run (a, in);
    const double vpk = peakFrom (o, o.size() / 2) * 40.0;
    std::printf ("    flat out: %.1f V peak at the speaker (%.0f W), %.2f A peak, rails %.1f / %.1f V\n",
                 vpk, vpk * vpk / 16.0, a.peakSpeakerAmps(), a.railPositive(), a.railNegative());
    check (vpk > 39.0 && vpk < 44.0, "clips at 39-44 V peak into 8 ohms (measured 107 W at 10% THD)");
    check (a.railPositive() < 45.5, "rails sag under full load");
    std::vector<float> quiet (kSr, 0.0f);
    run (a, quiet);
    check (a.railPositive() > 46.0 && a.railPositive() < 47.1, "rails recover to about 46.5 V (one diode drop)");

    check (SuperAmp::currentLimitAt (0.0) < SuperAmp::currentLimitAt (40.0) * 0.5
           && SuperAmp::currentLimitAt (40.0) > 9.0,
           "re-entrant limiting: about 10 A at full output, under half that into a short");

    // Ripple: at full power the rails wobble at 100 Hz
    {
        SuperAmp r;
        r.setCh1Volume (1.0); r.setMaster (1.0); r.setSpeaker (false);
        r.prepare (kSr);
        const std::vector<float> loud = sine (60.0, 0.5, 1.0);
        std::vector<float> out (loud.size());
        double mn = 1e9, mx = 0.0;
        for (size_t pos = 0; pos < loud.size(); pos += 32)
        {
            r.process (&loud[pos], &out[pos], (int) std::min ((size_t) 32, loud.size() - pos));
            if (pos > loud.size() / 2) { mn = std::min (mn, r.railPositive()); mx = std::max (mx, r.railPositive()); }
        }
        std::printf ("    + rail at full power: %.1f to %.1f V\n", mn, mx);
        check (mx - mn > 0.5, "100 Hz ripple on the rails under load");
    }

    SuperAmp b;
    b.setSpeaker (false);
    b.prepare (kSr);
    const std::vector<float> ob = run (b, sine (220.0, 0.05, 0.5));
    const double vb = peakFrom (ob, ob.size() / 2) * 40.0;
    std::printf ("    50 mV guitar, Volume 5, Master 5: %.2f V peak\n", vb);
    check (vb > 0.05 && vb < 30.0, "moderate settings play cleanly below clipping");
}

static void testBoost()
{
    std::printf ("11. BOOST (plugin strip)\n");
    check (SuperAmp::boostStage (0.7, 1.0) == 0.7 && SuperAmp::boostStage (-1.3, 1.0) == -1.3,
           "BOOST at 0 dB is a straight wire");
    {
        SuperAmp a, b;
        b.setBoostDb (0.0);
        a.prepare (kSr); b.prepare (kSr);
        const std::vector<float> in = riff (0.3);
        const std::vector<float> oa = run (a, in), ob = run (b, in);
        double d = 0.0;
        for (size_t i = 0; i < oa.size(); ++i) d = std::max (d, (double) std::fabs (oa[i] - ob[i]));
        check (d == 0.0, "BOOST at 0 leaves the sound exactly as before");
    }
    {
        // Clean channel (Suzz off), a quiet note: +12 dB of BOOST is +12 dB into the amp
        double lv[2];
        for (int k = 0; k < 2; ++k)
        {
            SuperAmp a;
            a.setSpeaker (false); a.setBoostDb (k ? 12.0 : 0.0);
            a.prepare (kSr);
            const std::vector<float> o = run (a, sine (400.0, 0.005, 0.5));
            lv[k] = rmsFrom (o, o.size() / 2);
        }
        const double g = 20.0 * std::log10 (lv[1] / lv[0]);
        std::printf ("    5 mV note: +12 dB BOOST raises the output %.2f dB\n", g);
        check (std::fabs (g - 12.0) < 0.3, "BOOST is clean gain at playing levels");
    }
    {
        double cap = 0.0;
        for (int i = -400; i <= 400; ++i) cap = std::max (cap, std::fabs (SuperAmp::boostStage (i * 0.05, 15.85)));
        std::printf ("    +24 dB on up to 20 V in: output never above %.2f V\n", cap);
        check (cap <= 1.5 + 1e-9, "BOOST rounds off smoothly at its ceiling (1.5 V)");
        bool mono = true;
        for (int i = 0; i < 400; ++i) if (SuperAmp::boostStage ((i + 1) * 0.05, 15.85) < SuperAmp::boostStage (i * 0.05, 15.85) - 1e-12) mono = false;   // allow rounding at the flat top
        check (mono, "and never folds back (no harsh clipping edge)");
    }
    {
        // Crunch: the Suzz gets denser with BOOST, as with the owner's preamp input
        SuperAmp a, b;
        a.setSuzzOn (true); b.setSuzzOn (true); b.setBoostDb (12.0);
        a.prepare (kSr); b.prepare (kSr);
        const std::vector<float> in = sine (196.0, 0.05, 1.0);
        const std::vector<float> oa = run (a, in), ob = run (b, in);
        // Brightness of the distortion: energy in the slope (high harmonics) relative to the level
        double ca, cb;
        {
            double d2 = 0.0, x2 = 0.0;
            for (size_t i = oa.size() / 2; i < oa.size(); ++i) { const double d = oa[i] - oa[i - 1]; d2 += d * d; x2 += (double) oa[i] * oa[i]; }
            ca = 10.0 * std::log10 (d2 / x2);
            d2 = 0.0; x2 = 0.0;
            for (size_t i = ob.size() / 2; i < ob.size(); ++i) { const double d = ob[i] - ob[i - 1]; d2 += d * d; x2 += (double) ob[i] * ob[i]; }
            cb = 10.0 * std::log10 (d2 / x2);
        }
        std::printf ("    Suzz on, 50 mV note: upper harmonics %.2f dB -> %.2f dB with +12 dB BOOST\n", ca, cb);
        check (cb > ca + 0.5 && allFinite (ob, 3.0), "BOOST drives the Suzz harder (more upper harmonics, more crunch)");
    }
}

static void setAll (SuperAmp& a, const double* v)
{
    a.setCh1Volume (v[0]); a.setPresence (v[1]); a.setCh1Treble (v[2]); a.setMiddle (v[3]);
    a.setCh1Bass (v[4]); a.setSuzzGain (v[5]); a.setSuzzSustain (v[6]); a.setReverb (v[7]);
    a.setTremSpeed (v[8]); a.setTremDepth (v[9]); a.setCh2Volume (v[10]);
    a.setCh2Treble (v[11]); a.setCh2Bass (v[12]); a.setMaster (v[13]);
}

static void testStability()
{
    std::printf ("7. Stability sweep\n");
    unsigned int seed = 12345u;
    bool ok = true;
    const double amps[] = { 0.01, 0.3, 1.5, 4.0 };
    const double freqs[] = { 41.0, 330.0, 2500.0, 15000.0 };
    int runs = 0;
    for (int k = 0; k < 24; ++k)
    {
        SuperAmp* a = new SuperAmp;
        double v[14];
        for (int i = 0; i < 14; ++i)
        {
            seed = seed * 1664525u + 1013904223u;
            v[i] = (k < 2) ? (double) k : (seed >> 8) / 16777216.0;
        }
        setAll (*a, v);
        a->setBoostDb (24.0 * v[k % 14]);
        a->setSuzzOn (k % 2 == 0); a->setTreRevOn (k % 4 < 2); a->setCh2On (k % 3 != 0);
        a->setCh1Bright (k % 5 == 0); a->setCh2Bright (k % 7 == 0); a->setSpeaker (k % 2 == 1);
        a->prepare (k % 3 == 0 ? 96000.0 : kSr);
        for (int ai = 0; ai < 4; ++ai)
            for (int fi = 0; fi < 4; ++fi)
            {
                const std::vector<float> o = run (*a, sine (freqs[fi], amps[ai], 0.15));
                if (! allFinite (o, 3.0)) ok = false;
                ++runs;
            }
        std::vector<float> noise ((size_t) (0.3 * kSr));
        for (size_t i = 0; i < noise.size(); ++i)
        {
            seed = seed * 1664525u + 1013904223u;
            noise[i] = (float) (((seed >> 8) / 16777216.0 * 2.0 - 1.0) * 4.0);
        }
        if (! allFinite (run (*a, noise), 3.0)) ok = false;
        delete a;
    }
    {
        const double rates[] = { 1000.0, 8000.0, 11025.0, 22050.0, 192000.0, 384000.0, 768000.0 };
        for (int k = 0; k < 7; ++k)
        {
            SuperAmp* a = new SuperAmp;
            a->setCh2On (true); a->setSuzzOn (k % 2 == 0); a->setTreRevOn (true); a->setReverb (1.0);
            a->setCh1Volume (1.0); a->setMaster (1.0);
            a->prepare (rates[k]);
            std::vector<float> noise ((size_t) (rates[k] * 0.05) + 64);
            for (size_t i = 0; i < noise.size(); ++i)
            {
                seed = seed * 1664525u + 1013904223u;
                noise[i] = (float) (((seed >> 8) / 16777216.0 * 2.0 - 1.0) * 0.5);
            }
            if (! allFinite (run (*a, noise), 3.0)) { ok = false; std::printf ("    unstable at %.0f Hz\n", rates[k]); }
            delete a;
        }
    }
    std::printf ("    %d sine runs + 24 loud noise runs + 7 sample rates from 1 kHz to 768 kHz\n", runs);
    check (ok, "no NaN, no runaway, output under +10 dBFS for every setting");
}

static void testAutomation()
{
    std::printf ("8. Automation\n");
    SuperAmp a;
    a.setCh2On (true);
    a.setSuzzOn (true);
    a.setTreRevOn (true);
    a.prepare (kSr);
    const std::vector<float> in = riff (0.3);
    std::vector<float> out (in.size());
    const int block = 64;
    for (size_t pos = 0; pos < in.size(); pos += block)
    {
        const double t = (double) pos / kSr;
        const double s = 0.5 + 0.5 * std::sin (t * 7.0);
        double v[14];
        for (int i = 0; i < 14; ++i) v[i] = (i % 2) ? s : 1.0 - s;
        setAll (a, v);
        a.setInputGainDb (-12.0 + 24.0 * s); a.setOutputGainDb (-6.0 * s); a.setBoostDb (24.0 * (1.0 - s));
        const int n = (int) std::min ((size_t) block, in.size() - pos);
        a.process (&in[pos], &out[pos], n);
    }
    check (allFinite (out, 3.0), "every knob swept while playing: finite, bounded");
}

static void testCpu()
{
    std::printf ("9. CPU\n");
    SuperAmp a;
    a.setCh2On (true);
    a.setSuzzOn (true);
    a.setTreRevOn (true);
    a.prepare (kSr);
    const std::vector<float> in = riff (0.3);
    const std::clock_t t0 = std::clock();
    run (a, in);
    const double sec = (double) (std::clock() - t0) / CLOCKS_PER_SEC;
    const double perSec = sec / ((double) in.size() / kSr);
    std::printf ("    %.1f ms per second of audio (both channels, Suzz, reverb and tremolo on, one side)\n", perSec * 1000.0);
#if defined(__SANITIZE_ADDRESS__)
    std::printf ("    (sanitizer build: timing not checked)\n");
#else
    check (perSec < 0.5, "runs well within real time");
#endif
}

static void renders (const char* dir)
{
    std::printf ("10. Demo renders\n");
    const std::vector<float> g = riff (0.25);
    struct R { const char* name; double vol1; bool suzz; bool treRev; double rev; bool ch2; double vol2; bool bright; double master; };
    const R rs[] = {
        { "ch1_clean",          0.4, false, false, 0.0, false, 0.0, false, 0.6 },
        { "ch1_reverb_tremolo", 0.4, false, true,  0.5, false, 0.0, false, 0.6 },
        { "ch1_bright_reverb",  0.4, false, true,  0.4, false, 0.0, true,  0.6 },
        { "ch1_cranked",        1.0, false, false, 0.0, false, 0.0, false, 0.5 },
        { "ch1_suzz",           0.5, true,  false, 0.0, false, 0.0, false, 0.6 },
        { "ch1_suzz_reverb",    0.5, true,  true,  0.4, false, 0.0, false, 0.6 },
        { "ch2_clean",          0.0, false, false, 0.0, true,  0.5, false, 0.6 },
    };
    for (size_t i = 0; i < sizeof (rs) / sizeof (rs[0]); ++i)
    {
        SuperAmp* a = new SuperAmp;
        a->setCh1Volume (rs[i].vol1); a->setCh1On (rs[i].vol1 > 0.0); a->setSuzzOn (rs[i].suzz);
        a->setTreRevOn (rs[i].treRev); a->setReverb (rs[i].rev);
        a->setTremDepth (std::strstr (rs[i].name, "tremolo") ? 0.5 : 0.0);
        a->setCh2On (rs[i].ch2); a->setCh2Volume (rs[i].vol2); a->setCh1Bright (rs[i].bright);
        a->setMaster (rs[i].master);
        a->prepare (kSr);
        const std::vector<float> o = run (*a, g);
        const std::string path = std::string (dir) + "/" + rs[i].name + ".wav";
        writeWav (path, o, kSr);
        std::printf ("    %-20s peak %.3f  rms %.3f\n", rs[i].name, peakFrom (o, 0), rmsFrom (o, 0));
        delete a;
    }
    writeWav (std::string (dir) + "/dry_guitar.wav", g, kSr);
}

int main (int argc, char** argv)
{
    const char* dir = argc > 1 ? argv[1] : "renders";
    testPreamp();
    testSuzz();
    testTremolo();
    testReverb();
    testSwitches();
    testPowerAmp();
    testStability();
    testAutomation();
    testCpu();
    renders (dir);
    testBoost();
    std::printf ("\n%s (%d failure%s)\n", failures ? "FAILED" : "ALL PASSED", failures, failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}
