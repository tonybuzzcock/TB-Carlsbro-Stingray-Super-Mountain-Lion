// SuperAmp.h
// TB Carlsbro Stingray Super: model of the Carlsbro Stingray Super guitar
// amplifier (the original 1974 family, solid state), the whole amplifier,
// one mono path, played through two Carlsbro Powertone 60 12" speakers in an
// open-backed cab.
//
// No schematic has been found yet. The circuit is built from the front panel,
// the International Musician & Recording World test of the Super Stingray
// (April 1975), which measured the power, the input sensitivities, the tone
// control ranges and the tremolo, and the owner's note on the supply (a
// centre-tapped transformer and a bridge package used as two full-wave
// rectifiers, one per rail). Every value that would normally come from the
// drawing is an estimate, named in SuperAmp.cpp and listed in the README. The
// Suzz section is the circuit of Carlsbro's own Suzz pedal (as in TB Suzz).
//
//   guitar -> BOOST (plugin) -+
//           +-> Ch 1: Normal/Bright input -> 741 preamp -+-> clean ----------+
//           |                                             +-> Suzz (pedal) ----+- Suzz f/switch
//           |      -> VOLUME -> PRESENCE / TREBLE / MIDDLE / BASS (active)
//           |      -> + spring REVERB (send from the tone section, bass cut)
//           |      -> recovery 741 -> TREMOLO (SPEED, DEPTH) ------------------+
//           |                          Tre/Rev f/switch: reverb and tremolo   |
//           +-> Ch 2: Normal/Bright input -> 741 preamp -> VOLUME             |
//                  -> TREBLE / BASS (active) -> recovery 741 ------------------+
//   mixer 741 -> MASTER VOLUME -> 100 W power amp (split rails from two
//   centre-tap full-wave rectifiers, 100 Hz ripple, re-entrant current
//   limiting) -> 8 ohm 2x12 (two Carlsbro Powertone 60 12")
//
// Calibration: 1.0 at the input is 1 V peak from the guitar. Output 1.0 is
// 40 V peak at the speaker terminals (100 W into 8 ohms); with Speaker on, the
// cab-miked signal is scaled to match at 1 kHz.
// Plain C++98, no allocation or locks in process(). One instance per channel.

#ifndef TBSS_SUPERAMP_H
#define TBSS_SUPERAMP_H

#include "Netlist.h"
#include "Oversampler4x.h"
#include "Biquad.h"

namespace cbss
{

// Spring reverb tank (estimate): three springs, each a delay line with a
// chain of allpasses for the dispersion "chirp" and damping in the loop.
class SpringTank
{
public:
    enum { kSprings = 3, kAllpasses = 6, kMaxDelay = 4 * 48000 / 10 };   // 100 ms at 192 kHz

    SpringTank();
    void prepare (double fs);
    void reset();
    double process (double x);

private:
    double fs;
    float line[kSprings][kMaxDelay];
    int len[kSprings], pos[kSprings];
    double fb[kSprings];
    double ap[kSprings][kAllpasses];
    double apCoef;
    double lpState[kSprings], lpCoef;
    Biquad inHP, inLP, outHP;
};

class SuperAmp
{
public:
    SuperAmp();

    void prepare (double sampleRate);
    void reset();

    // Front panel, left to right. Knobs are 0..1 (min to max, or - to +
    // with 0 at the top for the tone controls). Changes are smoothed.
    void setCh1Volume (double v);
    void setPresence (double v);
    void setCh1Treble (double v);
    void setMiddle (double v);
    void setCh1Bass (double v);
    void setSuzzGain (double v);
    void setSuzzSustain (double v);
    void setReverb (double v);
    void setTremSpeed (double v);
    void setTremDepth (double v);
    void setCh2Volume (double v);
    void setCh2Treble (double v);
    void setCh2Bass (double v);
    void setMaster (double v);

    void setSuzzOn (bool on);           // Suzz f/switch
    void setTreRevOn (bool on);         // Tre/Rev f/switch: tremolo and reverb in
    void setCh1Bright (bool bright);    // which Ch 1 input jack the guitar is in
    void setCh1On (bool on);            // plugin: feed Ch 1
    void setCh2Bright (bool bright);
    void setCh2On (bool on);            // plugin: feed Ch 2

    // Plugin-only controls
    void setSpeaker (bool on);
    void setInputGainDb (double dB);
    void setOutputGainDb (double dB);
    // BOOST: clean gain before the amp (0..+24 dB), like a guitar preamp,
    // rounding off smoothly near its ceiling instead of clipping hard.
    // Runs inside the 4x oversampling, so a hot setting stays free of aliasing.
    void setBoostDb (double dB);
    static double boostStage (double x, double gain);

    void process (const float* in, float* out, int numSamples);

    static int latencySamples() { return Oversampler4x::latencySamples(); }

    // For tests
    double railPositive() const { return railPos; }
    double railNegative() const { return railNeg; }
    double peakSpeakerAmps() const { return peakAmps; }
    void   clearPeakAmps() { peakAmps = 0.0; }
    bool   currentLimitHit() const { return climHit; }
    bool   circuitsBuilt() const { return built; }
    double tremoloHz() const;
    static double currentLimitAt (double vOut);

    // Probe: one oversampled sample of the preamp alone (no reverb, no
    // tremolo); returns Ch 1 output, Ch 2 output and the mixer output after Master.
    void   probePreamp (double vIn, double& ch1, double& ch2, double& mix);
    void   resetPreamp();
    double oversampledRate() const { return fsOs; }
    static double powerAmpGain();

    static double logTaper (double x);

private:
    enum Knob { kV1, kPres, kT1, kMid, kB1, kSGain, kSSus, kRev, kSpeed, kDepth,
                kV2, kT2, kB2, kMast, kNumKnobs };

    void buildCircuits();
    void applyPots();
    void applySwitches();
    void designTone();
    double ch1Front (double g);       // input stage, Suzz, Volume, tone
    double ch2Path (double g);
    double mixer (double v1, double v2);
    double powerAmp (double vIn);
    void   rectifiers();

    double fsBase, fsOs;
    bool built;

    // Circuits
    Netlist in1, in2, suzz, mix, speaker;
    int in1Out, in2Out, suzzOut, mixOut, spkOut, spkCone;
    int eN1, eB1, eN2, eB2;
    int eSusPot;

    // Active tone stages (oversampled rate)
    Biquad pres1, treb1, mid1, bass1, treb2, bass2;
    Biquad rec1HP, rec2HP;

    // Reverb (base rate) and tremolo
    SpringTank tank;
    double revSendAcc, revWetPrev, revWetCur;
    double tremPhase, tremLag, tremLagCoef, tremGainPrev, tremGainCur;
    double treRevMix;                   // smoothed f/switch (0 out, 1 in)

    // Power amp and supply
    Biquad paInHP, paGbwLP;
    double railPos, railNeg, vOutPrev, peakAmps, slewStep;
    double mainsPhase, mainsStep;
    bool climHit;

    Oversampler4x osMain, osSpkDown;

    // Speaker acoustics
    double coneVPrev;
    Biquad cab[6];
    double cabNorm;
    double spkMix;

    // Controls
    double knobTarget[kNumKnobs], knobCur[kNumKnobs];
    bool suzzOn, treRevOn, bright1, bright2, ch1On, ch2On, speakerOn;
    bool appB1, appB2;
    double suzzMix;
    bool suzzRunning;
    double ch1Gain, ch2Gain;
    bool ch1Running, ch2Running;
    double inGainT, inGainC, outGainT, outGainC, boostT, boostC;
    double smoothCoeff;
    int potCountdown;
};

} // namespace cbss

#endif
