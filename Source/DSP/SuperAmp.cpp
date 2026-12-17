// SuperAmp.cpp
// No schematic yet: see SuperAmp.h. Constants in the "Measured" block are set
// from the 1975 IM&RW test; those in the "Estimates" block stand in for
// values the drawing would give. The Suzz values are the Carlsbro Suzz
// pedal's own (Gottfried Divos's drawing, as in TB Suzz).

#include "SuperAmp.h"

#include <cmath>
#include <cstring>

namespace cbss
{

namespace
{
    const int kPotUpdateInterval = 16;

    // 741 op-amps on +/-15 V rails ("mainly integrated circuits", IM&RW 1975)
    const double kGbw741   = 1.0e6;
    const double kSlew741  = 0.5;
    const double kSwing741 = 13.5;
    const double kKnee741  = 0.8;
    const double kRout741  = 75.0;

    const double kPickupR  = 6000.0;
    const double kOpen     = 1.0e9;
    const double kClosed   = 0.05;

    // ===== Measured (IM&RW, April 1975) =======================================
    // Sensitivity for full power (Volume and Master full, tone controls at 0,
    // 1 kHz): Ch 1 Normal 48 mV rms, Bright 38 mV; Ch 2 Normal 68 mV, Bright 54 mV.
    // The recovery gains below are set from these.
    const double kRecGain1 = 2.48;         // Ch 1: 48 mV rms -> 40 V peak
    const double kRecGain2 = 1.75;         // Ch 2: 68 mV rms -> 40 V peak
    // Tone control swings (cut to boost): Bass 15 dB @ 50 Hz (Ch 2 14.3),
    // Middle 13 dB @ 450 Hz, Treble 30 dB @ 10 kHz (Ch 2 31), Presence 9.5 dB @ 10 kHz
    const double kBassF = 150.0,  kBassDb1 = 7.7,  kBassDb2 = 7.35;     // low shelf
    const double kMidF  = 450.0,  kMidQ = 0.7,     kMidDb = 6.5;         // peak
    const double kTrebF = 3000.0, kTrebDb1 = 15.0, kTrebDb2 = 15.5;     // high shelf
    const double kPresF = 5000.0, kPresDb = 4.9;                         // high shelf
    // Tremolo: 3.3 to 7.0 Hz; depth 0 to 93% at 3.3 Hz and 0 to 80% at 7 Hz
    const double kTremMinHz = 3.3, kTremMaxHz = 7.0;
    const double kTremLagHz = 7.0;         // the drive's lag: 93% -> 80% from 3.3 to 7 Hz
    const double kTremDepthMax = 1.0;      // 93% at 3.3 Hz after the lag
    const double kTremShape = 0.15;        // "the tremolo waveform could be better": a lopsided sine
    // Power: 100 W at 1% THD, 107 W at 10% into 8 ohms; 176 W at 1% into 4 ohms;
    // re-entrant (foldback) current limiting
    // ===========================================================================

    // ===== Estimates (no schematic yet) =======================================
    // Input stage: 100K series into a x22 741, 100K bias; the Bright jack puts
    // 1n5 across the series resistor (+2 dB at 1 kHz, as measured, more above).
    const double kInSeriesR = 100.0e3;
    const double kInBiasR   = 100.0e3;
    const double kInBrightC = 1.5e-9;
    const double kInCouple  = 100.0e-9;
    const double kInFbR     = 100.0e3;
    const double kInGndR    = 4700.0;
    const double kInGndC    = 4.7e-6;

    // Suzz: padded back to guitar level, the pedal's circuit, make-up gain
    const double kSuzzPadTop = 22000.0, kSuzzPadBot = 2200.0;
    const double kSuzzMakeup = 16.0;

    // Reverb: send from Ch 1's tone section, bass cut on the reverb, three springs
    const double kRevDrive   = 0.6;        // into the driver, which saturates softly
    const double kRevReturn  = 6.5;        // return level at Reverb full
    const double kRevBassCut = 350.0;      // Hz

    const double kRecHP    = 8.0;
    const double kMixInR   = 100.0e3;
    const double kMixFbR   = 100.0e3;

    // Power amp and supply: two centre-tap full-wave rectifiers from a
    // centre-tapped secondary (a bridge package), one diode drop per rail
    const double kPaGain     = 22.0;
    const double kSecPeak    = 47.7;       // V, each half of the secondary
    const double kDiodeDrop  = 0.7;
    const double kMainsHz    = 50.0;
    const double kRailC      = 4700.0e-6;  // each rail
    const double kSecR       = 0.35;       // winding + diode resistance
    const double kBleedR     = 4700.0;     // bleeder across each reservoir
    const double kRailDrop   = 3.0;
    const double kRailKnee   = 1.2;
    const double kPaSlew     = 2.0;
    const double kILimShort  = 4.0;        // A into a short (re-entrant limiting)
    const double kILimSlope  = 0.15;       // A per output volt: 10 A at 40 V
    const double kIQuiet     = 0.05;

    // Two Carlsbro Powertone 60 12" (metal centre domes, 8 ohms as a pair)
    const double kSpkRe = 6.4, kSpkFs = 85.0, kSpkQms = 4.0, kSpkQes = 0.6, kSpkLe = 0.6e-3;
    // ===========================================================================

    // Suzz pedal values (from the drawing, as TB Suzz)
    const double kSzR1 = 120.0e3, kSzR2 = 120.0e3, kSzC1 = 10.0e-9;
    const double kSzR3 = 470.0e3, kSzC3 = 47.0e-12;
    const double kSzR4 = 470.0, kSzC2 = 1.0e-6, kSzP1 = 22.0e3;
    const double kSzC4 = 4.7e-6, kSzR5 = 100.0e3, kSzR6 = 3.3e3, kSzC5 = 220.0e-9;
    const double kSzP2 = 470.0;
    const double kSzSwingUp = 3.0, kSzSwingDown = 2.6, kSzKnee = 0.4;

    // BOOST stage: its output rounds off smoothly towards this level (volts of
    // guitar signal; a strong humbucker peaks near 1 V), a sixth-order knee
    const double kBoostCeiling = 1.5;

    const double kVFullScale = 40.0;

    inline double clamp01 (double x) { return x < 0.0 ? 0.0 : (x > 1.0 ? 1.0 : x); }
    inline double dbToGain (double dB) { return std::pow (10.0, dB / 20.0); }
    inline double potR (double r) { return r < 10.0 ? 10.0 : r; }
    inline double cutBoost (double v) { return clamp01 (v) * 2.0 - 1.0; }

    inline double rail741 (double v)
    {
        const double lin = kSwing741 - kKnee741;
        const double av = std::fabs (v);
        if (av <= lin) return v;
        const double y = lin + kKnee741 * (1.0 - std::exp (-(av - lin) / kKnee741));
        return v < 0.0 ? -y : y;
    }
}

//==============================================================================
SpringTank::SpringTank() : fs (44100.0), apCoef (0.55), lpCoef (0.5)
{
    for (int s = 0; s < kSprings; ++s) { len[s] = 1000; fb[s] = 0.0; }
    reset();
}

void SpringTank::prepare (double sr)
{
    fs = sr;
    const double delaysMs[kSprings] = { 28.7, 33.1, 39.4 };
    const double rt60 = 2.4;                       // s
    for (int s = 0; s < kSprings; ++s)
    {
        int n = (int) (delaysMs[s] * 0.001 * fs);
        if (n > kMaxDelay - 1) n = kMaxDelay - 1;
        if (n < 8) n = 8;
        len[s] = n;
        fb[s] = std::pow (10.0, -3.0 * ((double) n / fs) / rt60);
    }
    apCoef = 0.55;
    const double fLp = fs * 0.45 < 3800.0 ? fs * 0.45 : 3800.0;
    lpCoef = std::exp (-2.0 * kPi * fLp / fs);
    inHP.setHighPass (fs, kRevBassCut, 0.7);
    inLP.setLowPass (fs, fs * 0.45 < 5000.0 ? fs * 0.45 : 5000.0, 0.7);
    outHP.setHighPass1 (fs, 120.0);
    reset();
}

void SpringTank::reset()
{
    std::memset (line, 0, sizeof (line));
    std::memset (ap, 0, sizeof (ap));
    for (int s = 0; s < kSprings; ++s) { pos[s] = 0; lpState[s] = 0.0; }
    inHP.reset(); inLP.reset(); outHP.reset();
}

double SpringTank::process (double x)
{
    // Driver: band-limited and softly saturated
    x = inLP.process (inHP.process (x));
    x = std::tanh (x);
    double sum = 0.0;
    for (int s = 0; s < kSprings; ++s)
    {
        const int rd = pos[s];
        double v = (double) line[s][rd];
        sum += v;
        // Damping, then the dispersive allpass chain, in the loop
        lpState[s] = v + (lpState[s] - v) * lpCoef;
        double y = lpState[s];
        for (int k = 0; k < kAllpasses; ++k)
        {
            const double z = ap[s][k];
            const double o = -apCoef * y + z;
            ap[s][k] = y + apCoef * o;
            y = o;
        }
        double w = x + y * fb[s];
        if (! (std::fabs (w) < 1.0e3)) w = 0.0;
        line[s][rd] = (float) w;
        pos[s] = rd + 1 >= len[s] ? 0 : rd + 1;
    }
    return outHP.process (sum * (1.0 / kSprings));
}

//==============================================================================
double SuperAmp::logTaper (double x)
{
    const double k = 4.394449154672439;
    x = clamp01 (x);
    return (std::exp (k * x) - 1.0) / (std::exp (k) - 1.0);
}

double SuperAmp::powerAmpGain() { return kPaGain; }

double SuperAmp::currentLimitAt (double vOut)
{
    return kILimShort + kILimSlope * std::fabs (vOut);
}

SuperAmp::SuperAmp()
    : fsBase (44100.0), fsOs (176400.0), built (false),
      revSendAcc (0.0), revWetPrev (0.0), revWetCur (0.0),
      tremPhase (0.0), tremLag (0.0), tremLagCoef (0.0), tremGainPrev (1.0), tremGainCur (1.0),
      treRevMix (0.0),
      railPos (kSecPeak - kDiodeDrop), railNeg (kSecPeak - kDiodeDrop), vOutPrev (0.0), peakAmps (0.0),
      slewStep (1.0), mainsPhase (0.0), mainsStep (0.0), climHit (false),
      coneVPrev (0.0), cabNorm (1.0), spkMix (1.0),
      suzzOn (false), treRevOn (false), bright1 (false), bright2 (false), ch1On (true), ch2On (false),
      speakerOn (true), appB1 (false), appB2 (false),
      suzzMix (0.0), suzzRunning (false),
      ch1Gain (1.0), ch2Gain (0.0), ch1Running (true), ch2Running (false),
      inGainT (1.0), inGainC (1.0), outGainT (1.0), outGainC (1.0), boostT (1.0), boostC (1.0),
      smoothCoeff (0.001), potCountdown (0)
{
    // Panel defaults: volumes and tone at 5 / 0, Suzz Gain 8.5, Sustain 7.5,
    // Reverb 3, Speed 5, Depth 5
    const double defaults[kNumKnobs] = { 0.5, 0.5, 0.5, 0.5, 0.5, 0.85, 0.75, 0.3, 0.5, 0.5,
                                         0.5, 0.5, 0.5, 0.5 };
    for (int i = 0; i < kNumKnobs; ++i)
        knobTarget[i] = knobCur[i] = defaults[i];
    buildCircuits();
}

//==============================================================================
void SuperAmp::buildCircuits()
{
    for (int ch = 0; ch < 2; ++ch)
    {
        Netlist& n = ch == 0 ? in1 : in2;
        n.clear();
        const int s = n.addNode(), a = n.addNode(), bc = n.addNode(), p = n.addNode(),
                  m = n.addNode(), g = n.addNode(), o = n.addNode();
        n.addInput (s, kPickupR);
        n.addC (s, a, kInCouple);
        const int eN = n.addR (a, p, kInSeriesR);
        n.addC (a, bc, kInBrightC);
        const int eB = n.addR (bc, p, kOpen);
        n.addR (p, 0, kInBiasR);
        n.addR (o, m, kInFbR);
        n.addR (m, g, kInGndR);
        n.addC (g, 0, kInGndC);
        n.setOpAmp (p, m, o, kGbw741, kSlew741, kSwing741, kKnee741);
        if (ch == 0) { in1Out = o; eN1 = eN; eB1 = eB; }
        else         { in2Out = o; eN2 = eN; eB2 = eB; }
    }

    {
        Netlist& n = suzz; n.clear();
        const int s = n.addNode(), w = n.addNode(), p3 = n.addNode(), p2 = n.addNode(),
                  a = n.addNode(), b = n.addNode(), o = n.addNode(), c = n.addNode(), d = n.addNode();
        n.addInput (s, kRout741);
        n.addR (s, w, kSuzzPadTop);
        n.addR (w, 0, kSuzzPadBot);
        n.addC (w, p3, kSzC1);
        n.addR (p3, 0, kSzR1);
        n.addR (p3, 0, kSzR2);
        n.addR (o, p2, kSzR3);
        n.addC (o, p2, kSzC3);
        n.addR (p2, a, kSzR4);
        n.addC (a, b, kSzC2);
        eSusPot = n.addR (b, 0, kSzP1);
        n.addC (o, c, kSzC4);
        n.addR (c, 0, kSzR5);
        n.addR (c, d, kSzR6);
        n.addC (d, 0, kSzC5);
        n.addR (d, 0, kSzP2);
        n.setOpAmp (p3, p2, o, kGbw741, kSlew741, kSzSwingUp, kSzKnee);
        n.setOpAmpSwing (kSzSwingUp, kSzSwingDown);
        suzzOut = d;
    }

    {
        Netlist& n = mix; n.clear();
        const int m = n.addNode(), o = n.addNode();
        n.addInput (m, kMixInR);
        n.addInput (m, kMixInR);
        n.addR (m, o, kMixFbR);
        n.setOpAmp (0, m, o, kGbw741, kSlew741, kSwing741, kKnee741);
        mixOut = o;
    }

    {
        Netlist& n = speaker; n.clear();
        const int o = n.addNode(), z = n.addNode(), p = n.addNode(), q = n.addNode();
        n.addInput (o, 0.01);
        n.addR (o, z, 10.0);
        n.addC (z, 0, 0.1e-6);
        const double ws = 2.0 * kPi * kSpkFs;
        const double cmes = kSpkQes / (ws * kSpkRe);
        const double lces = 1.0 / (ws * ws * cmes);
        const double res = kSpkRe * kSpkQms / kSpkQes;
        n.addR (o, p, kSpkRe);
        n.addL (p, q, kSpkLe);
        n.addR (p, q, 20.0);
        n.addR (q, 0, res);
        n.addL (q, 0, lces);
        n.addC (q, 0, cmes);
        spkOut = o;
        spkCone = q;
    }

    built = in1Out > 0 && in2Out > 0 && suzzOut > 0 && mixOut > 0 && spkCone > 0
         && eSusPot >= 0 && eB1 >= 0 && eB2 >= 0;
}

//==============================================================================
void SuperAmp::prepare (double sr)
{
    fsBase = sr;
    fsOs = sr * Oversampler4x::kFactor;
    smoothCoeff = 1.0 - std::exp (-1.0 / (0.02 * sr));

    in1.prepare (fsOs); in2.prepare (fsOs); suzz.prepare (fsOs);
    mix.prepare (fsOs); speaker.prepare (fsOs);

    rec1HP.setHighPass1 (fsOs, kRecHP);
    rec2HP.setHighPass1 (fsOs, kRecHP);
    paInHP.setHighPass1 (fsOs, 10.0);
    paGbwLP.setLowPass1 (fsOs, kGbw741 / kPaGain * 1.5);
    slewStep = kPaSlew * 1.0e6 / fsOs;
    mainsStep = kMainsHz / fsOs;
    tremLagCoef = 1.0 - std::exp (-2.0 * kPi * kTremLagHz / fsBase);
    tank.prepare (fsBase);
    designTone();

    // Cone breakup and the open-backed cab; metal centre domes keep more top
    cab[0].setPeak (fsBase, 200.0, 1.0, 1.5);
    cab[1].setPeak (fsBase, 1200.0, 1.0, 2.0);
    cab[2].setPeak (fsBase, 2500.0, 1.2, 5.0);
    cab[3].setPeak (fsBase, 4200.0, 1.6, 3.5);
    const double lpF = fsBase * 0.45 < 6500.0 ? fsBase * 0.45 : 6500.0;
    cab[4].setLowPass (fsBase, lpF, 0.7);
    cab[5].setLowPass (fsBase, lpF * 1.15, 1.0);

    {
        const double fNorm = fsBase * 0.2 < 1000.0 ? fsBase * 0.2 : 1000.0;
        speaker.reset();
        for (int i = 0; i < 6; ++i) cab[i].reset();
        double prev = 0.0, peak = 0.0;
        const int nBase = (int) (0.12 * fsBase);
        const int F = Oversampler4x::kFactor;
        for (int i = 0; i < nBase; ++i)
        {
            double last = 0.0;
            for (int k = 0; k < F; ++k)
            {
                const double tt = (double) (i * F + k) / fsOs;
                const double vin = std::sin (2.0 * kPi * fNorm * tt);
                speaker.process (&vin);
                const double vc = speaker.v (spkCone);
                last = (vc - prev) * fsOs;
                prev = vc;
            }
            double y = last;
            for (int b = 0; b < 6; ++b) y = cab[b].process (y);
            if (i > nBase / 2 && std::fabs (y) > peak) peak = std::fabs (y);
        }
        cabNorm = peak > 0.0 ? 1.0 / peak : 1.0;
    }

    reset();
}

void SuperAmp::reset()
{
    for (int i = 0; i < kNumKnobs; ++i) knobCur[i] = knobTarget[i];
    inGainC = inGainT;
    outGainC = outGainT;
    boostC = boostT;
    applySwitches();
    applyPots();

    resetPreamp();
    speaker.reset();
    osMain.reset(); osSpkDown.reset();
    tank.reset();
    revSendAcc = revWetPrev = revWetCur = 0.0;
    tremPhase = 0.0; tremLag = 0.0; tremGainPrev = tremGainCur = 1.0;
    spkMix = speakerOn ? 1.0 : 0.0;
    suzzMix = suzzOn ? 1.0 : 0.0;
    treRevMix = treRevOn ? 1.0 : 0.0;
    suzzRunning = suzzOn;
    ch1Gain = ch1On ? 1.0 : 0.0;
    ch2Gain = ch2On ? 1.0 : 0.0;
    ch1Running = ch1On;
    ch2Running = ch2On;

    paInHP.reset(); paGbwLP.reset();
    for (int i = 0; i < 6; ++i) cab[i].reset();

    railPos = railNeg = kSecPeak - kDiodeDrop;
    mainsPhase = 0.0;
    vOutPrev = 0.0; coneVPrev = 0.0;
    climHit = false;
    potCountdown = 0;
}

void SuperAmp::resetPreamp()
{
    in1.reset(); in2.reset(); suzz.reset(); mix.reset();
    pres1.reset(); treb1.reset(); mid1.reset(); bass1.reset();
    treb2.reset(); bass2.reset();
    rec1HP.reset(); rec2HP.reset();
}

//==============================================================================
void SuperAmp::designTone()
{
    bass1.setLowShelf (fsOs, kBassF, cutBoost (knobCur[kB1]) * kBassDb1);
    mid1.setPeak (fsOs, kMidF, kMidQ, cutBoost (knobCur[kMid]) * kMidDb);
    treb1.setHighShelf (fsOs, kTrebF, cutBoost (knobCur[kT1]) * kTrebDb1);
    pres1.setHighShelf (fsOs, kPresF, cutBoost (knobCur[kPres]) * kPresDb);
    bass2.setLowShelf (fsOs, kBassF, cutBoost (knobCur[kB2]) * kBassDb2);
    treb2.setHighShelf (fsOs, kTrebF, cutBoost (knobCur[kT2]) * kTrebDb2);
}

void SuperAmp::applyPots()
{
    suzz.setR (eSusPot, potR (kSzP1 * logTaper (1.0 - knobCur[kSSus])));
    suzz.rebuild();
    designTone();
}

void SuperAmp::applySwitches()
{
    in1.setR (eB1, bright1 ? kClosed : kOpen);
    in2.setR (eB2, bright2 ? kClosed : kOpen);
    in1.setR (eN1, kInSeriesR);
    in2.setR (eN2, kInSeriesR);
    in1.rebuild(); in2.rebuild();
    appB1 = bright1; appB2 = bright2;
}

double SuperAmp::tremoloHz() const
{
    return kTremMinHz + (kTremMaxHz - kTremMinHz) * clamp01 (knobCur[kSpeed]);
}

//==============================================================================
void SuperAmp::setCh1Volume (double v)   { knobTarget[kV1]    = clamp01 (v); }
void SuperAmp::setPresence (double v)    { knobTarget[kPres]  = clamp01 (v); }
void SuperAmp::setCh1Treble (double v)   { knobTarget[kT1]    = clamp01 (v); }
void SuperAmp::setMiddle (double v)      { knobTarget[kMid]   = clamp01 (v); }
void SuperAmp::setCh1Bass (double v)     { knobTarget[kB1]    = clamp01 (v); }
void SuperAmp::setSuzzGain (double v)    { knobTarget[kSGain] = clamp01 (v); }
void SuperAmp::setSuzzSustain (double v) { knobTarget[kSSus]  = clamp01 (v); }
void SuperAmp::setReverb (double v)      { knobTarget[kRev]   = clamp01 (v); }
void SuperAmp::setTremSpeed (double v)   { knobTarget[kSpeed] = clamp01 (v); }
void SuperAmp::setTremDepth (double v)   { knobTarget[kDepth] = clamp01 (v); }
void SuperAmp::setCh2Volume (double v)   { knobTarget[kV2]    = clamp01 (v); }
void SuperAmp::setCh2Treble (double v)   { knobTarget[kT2]    = clamp01 (v); }
void SuperAmp::setCh2Bass (double v)     { knobTarget[kB2]    = clamp01 (v); }
void SuperAmp::setMaster (double v)      { knobTarget[kMast]  = clamp01 (v); }
void SuperAmp::setSuzzOn (bool on)       { suzzOn = on; }
void SuperAmp::setTreRevOn (bool on)     { treRevOn = on; }
void SuperAmp::setCh1Bright (bool b)     { bright1 = b; }
void SuperAmp::setCh1On (bool on)        { ch1On = on; }
void SuperAmp::setCh2Bright (bool b)     { bright2 = b; }
void SuperAmp::setCh2On (bool on)        { ch2On = on; }
void SuperAmp::setSpeaker (bool on)      { speakerOn = on; }
void SuperAmp::setInputGainDb (double dB)  { inGainT = dbToGain (dB); }
void SuperAmp::setOutputGainDb (double dB) { outGainT = dbToGain (dB); }
void SuperAmp::setBoostDb (double dB)
{
    if (! (dB == dB)) dB = 0.0;
    boostT = dbToGain (dB < 0.0 ? 0.0 : (dB > 24.0 ? 24.0 : dB));
}

double SuperAmp::boostStage (double x, double gain)
{
    // The ceiling comes in with the boost: at 0 dB the stage is exactly a
    // straight wire (the approved sound is untouched); from +6 dB up the
    // output rounds off towards kBoostCeiling.
    const double amt = gain - 1.0;
    if (amt <= 1.0e-6) return x * gain;
    const double ceiling = kBoostCeiling / (amt < 1.0 ? amt : 1.0);
    const double y = x * gain;
    const double r = std::fabs (y) / ceiling;       // well below the ceiling this is linear
    const double r2 = r * r;
    return y / std::pow (1.0 + r2 * r2 * r2, 1.0 / 6.0);
}

//==============================================================================
double SuperAmp::ch1Front (double g)
{
    in1.process (&g);
    const double clean = in1.v (in1Out);
    double v = clean;
    if (suzzRunning)
    {
        suzz.process (&clean);
        const double fz = suzz.v (suzzOut) * logTaper (knobCur[kSGain]) * kSuzzMakeup;
        v = clean + (fz - clean) * suzzMix;
    }
    v *= logTaper (knobCur[kV1]);
    v = bass1.process (v);
    v = mid1.process (v);
    v = treb1.process (v);
    return pres1.process (v);
}

double SuperAmp::ch2Path (double g)
{
    in2.process (&g);
    double v = in2.v (in2Out) * logTaper (knobCur[kV2]);
    v = bass2.process (v);
    v = treb2.process (v);
    return rail741 (rec2HP.process (v) * kRecGain2);
}

double SuperAmp::mixer (double v1, double v2)
{
    const double ins[2] = { v1, v2 };
    mix.process (ins);
    return -mix.v (mixOut) * logTaper (knobCur[kMast]);
}

void SuperAmp::probePreamp (double vIn, double& c1, double& c2, double& m)
{
    c1 = rail741 (rec1HP.process (ch1Front (vIn)) * kRecGain1);
    c2 = ch2Path (vIn);
    m = mixer (c1, c2);
}

void SuperAmp::rectifiers()
{
    // Each half of the centre-tapped secondary charges its own reservoir
    // through one diode on alternate half-cycles: |sin| at 100 Hz
    mainsPhase += mainsStep;
    if (mainsPhase >= 1.0) mainsPhase -= 1.0;
    const double vs = kSecPeak * std::fabs (std::sin (2.0 * kPi * mainsPhase)) - kDiodeDrop;
    const double dt = 1.0 / fsOs;
    const double chP = vs > railPos ? (vs - railPos) / kSecR : 0.0;
    const double chN = vs > railNeg ? (vs - railNeg) / kSecR : 0.0;
    railPos += (chP - railPos / kBleedR) * dt / kRailC;
    railNeg += (chN - railNeg / kBleedR) * dt / kRailC;
}

double SuperAmp::powerAmp (double vIn)
{
    double v = paGbwLP.process (paInHP.process (vIn) * kPaGain);

    double d = v - vOutPrev;
    if (d > slewStep) d = slewStep; else if (d < -slewStep) d = -slewStep;
    v = vOutPrev + d;

    const double lim = (v >= 0.0 ? railPos : railNeg) - kRailDrop;
    const double lin = lim - kRailKnee;
    const double av = std::fabs (v);
    if (av > lin)
    {
        const double y = lin + kRailKnee * (1.0 - std::exp (-(av - lin) / kRailKnee));
        v = v < 0.0 ? -y : y;
    }

    // Re-entrant current limiting: the allowed current falls with the output
    // voltage, so a short draws less than a normal peak
    double i0, gIn;
    speaker.inputCurrentTerms (i0, gIn);
    double i = i0 + gIn * v;
    climHit = false;
    const double iLim = currentLimitAt (v);
    if (std::fabs (i) > iLim)
    {
        // Solve i0 + g v = +/-(a + b|v|) for v on the same side
        const double sgn = i > 0.0 ? 1.0 : -1.0;
        const double sv = v >= 0.0 ? 1.0 : -1.0;
        const double den = gIn - sgn * sv * kILimSlope;
        double vNew = den != 0.0 ? (sgn * kILimShort - i0) / den : 0.0;
        if (vNew * v < 0.0 || std::fabs (vNew) > std::fabs (v)) vNew = v * 0.5;
        v = vNew;
        i = i0 + gIn * v;
        climHit = true;
    }

    speaker.process (&v);
    vOutPrev = v;
    if (std::fabs (i) > peakAmps) peakAmps = std::fabs (i);

    // Supply: the load comes off the rail on its own half of the waveform
    rectifiers();
    const double dt = 1.0 / fsOs;
    const double iPos = kIQuiet + (i > 0.0 ? i : 0.0);
    const double iNeg = kIQuiet + (i < 0.0 ? -i : 0.0);
    railPos -= iPos * dt / kRailC;
    railNeg -= iNeg * dt / kRailC;
    if (railPos < 5.0) railPos = 5.0;
    if (railNeg < 5.0) railNeg = 5.0;

    return speaker.v (spkOut);
}

void SuperAmp::process (const float* in, float* out, int numSamples)
{
    const int F = Oversampler4x::kFactor;
    const double a = smoothCoeff;
    const double aBlock = 1.0 - std::pow (1.0 - a, (double) kPotUpdateInterval);

    double up[F], term[F], spk[F];

    for (int n = 0; n < numSamples; ++n)
    {
        if (--potCountdown <= 0)
        {
            potCountdown = kPotUpdateInterval;
            if (bright1 != appB1 || bright2 != appB2) applySwitches();
            bool moved = false;
            for (int k = 0; k < kNumKnobs; ++k)
            {
                const double d = knobTarget[k] - knobCur[k];
                if (std::fabs (d) > 1.0e-5)
                {
                    knobCur[k] += d * aBlock;
                    if (std::fabs (knobTarget[k] - knobCur[k]) < 1.0e-5) knobCur[k] = knobTarget[k];
                    moved = true;
                }
            }
            if (moved) applyPots();

            if (suzzOn && ! suzzRunning) { suzz.reset(); suzzRunning = true; }
            if (! suzzOn && suzzMix < 1.0e-4) suzzRunning = false;

            if (ch1On && ! ch1Running)
            {
                in1.reset(); suzz.reset(); bass1.reset(); mid1.reset(); treb1.reset();
                pres1.reset(); rec1HP.reset(); ch1Running = true;
            }
            if (ch2On && ! ch2Running)
            {
                in2.reset(); bass2.reset(); treb2.reset(); rec2HP.reset(); ch2Running = true;
            }
            if (! ch1On && ch1Gain < 1.0e-4) ch1Running = false;
            if (! ch2On && ch2Gain < 1.0e-4) ch2Running = false;
        }

        inGainC   += (inGainT - inGainC) * a;
        outGainC  += (outGainT - outGainC) * a;
        boostC    += (boostT - boostC) * a;
        ch1Gain   += ((ch1On ? 1.0 : 0.0) - ch1Gain) * a;
        ch2Gain   += ((ch2On ? 1.0 : 0.0) - ch2Gain) * a;
        suzzMix   += ((suzzOn ? 1.0 : 0.0) - suzzMix) * a;
        treRevMix += ((treRevOn ? 1.0 : 0.0) - treRevMix) * a;

        // Tremolo at the base rate: a lopsided sine through the drive's lag
        {
            tremPhase += tremoloHz() / fsBase;
            if (tremPhase >= 1.0) tremPhase -= 1.0;
            const double ph = 2.0 * kPi * tremPhase;
            const double w = (std::sin (ph) + kTremShape * std::sin (2.0 * ph)) / (1.0 + kTremShape * 0.5);
            tremLag += (w - tremLag) * tremLagCoef;
            const double m = clamp01 (knobCur[kDepth]) * kTremDepthMax * treRevMix;
            tremGainPrev = tremGainCur;
            tremGainCur = 1.0 - m * (0.5 - 0.5 * tremLag);
        }
        revWetPrev = revWetCur;

        const double x = (double) in[n] * inGainC;
        osMain.upsample (x, up);

        double sendSum = 0.0;
        for (int k = 0; k < F; ++k)
        {
            up[k] = boostStage (up[k], boostC);
            const double frac = (double) (k + 1) / F;
            double v1 = 0.0;
            if (ch1Running)
            {
                const double front = ch1Front (up[k]);
                sendSum += front;
                const double wet = revWetPrev + (revWetCur - revWetPrev) * frac;
                const double tg = tremGainPrev + (tremGainCur - tremGainPrev) * frac;
                v1 = rail741 (rec1HP.process (front + wet) * kRecGain1) * tg * ch1Gain;
            }
            const double v2 = ch2Running ? ch2Path (up[k]) * ch2Gain : 0.0;
            const double vs = powerAmp (mixer (v1, v2));

            const double vc = speaker.v (spkCone);
            spk[k] = (vc - coneVPrev) * fsOs;
            coneVPrev = vc;
            term[k] = vs;
        }

        // Reverb at the base rate: send from Ch 1's tone section, return next sample
        {
            const double send = sendSum / F * kRevDrive;
            const double wet = tank.process (send);
            revWetCur = wet * logTaper (knobCur[kRev]) * kRevReturn * treRevMix;
        }

        const double yTerm = osMain.downsample (term);
        double yAc = osSpkDown.downsample (spk);
        for (int b = 0; b < 6; ++b) yAc = cab[b].process (yAc);
        yAc *= cabNorm;
        spkMix += ((speakerOn ? 1.0 : 0.0) - spkMix) * a;
        double o = (yTerm + (yAc - yTerm) * spkMix) * (outGainC / kVFullScale);

        if (! (std::fabs (o) < 1.0e6)) { reset(); o = 0.0; }
        out[n] = (float) o;
    }
}

} // namespace cbss
