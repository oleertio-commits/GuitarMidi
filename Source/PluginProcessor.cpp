#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <algorithm>
#include <cmath>

using namespace juce;

namespace
{
    constexpr int kMaxEvents = 200000;
    constexpr int kHarmonics = 6;
    constexpr float kWeights[kHarmonics] = { 1.0f, 0.8f, 0.65f, 0.5f, 0.4f, 0.3f };

    // Ventana asimetrica: sube suave y cae rapido al final, para que las notas
    // recien tocadas pesen mucho antes (menos latencia que una ventana Hann).
    void makeWindow (std::vector<float>& w, float& sum)
    {
        const int n = (int) w.size();
        sum = 0.0f;
        for (int k = 0; k < n; ++k)
        {
            const float x = (float) k / (float) (n - 1);
            const float v = x < 0.85f ? 0.5f - 0.5f * std::cos (MathConstants<float>::pi * x / 0.85f)
                                      : 0.5f + 0.5f * std::cos (MathConstants<float>::pi * (x - 0.85f) / 0.15f);
            w[(size_t) k] = v;
            sum += v;
        }
    }
}

AudioProcessorValueTreeState::ParameterLayout GuitarMidiProcessor::createLayout()
{
    auto noteText = [] (int v, int) { return MidiMessage::getMidiNoteName (v, true, true, 4); };
    auto noteParse = [] (const String& t)
    {
        for (int n = 0; n < 128; ++n)
            if (MidiMessage::getMidiNoteName (n, true, true, 4).equalsIgnoreCase (t.trim()))
                return n;
        return t.getIntValue();
    };

    std::vector<std::unique_ptr<RangedAudioParameter>> p;

    p.push_back (std::make_unique<AudioParameterFloat> (
        ParameterID { "gain", 1 }, "Ganancia",
        NormalisableRange<float> (-12.0f, 36.0f, 0.1f), 0.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction (
            [] (float v, int) { return String (v, 1) + " dB"; })));

    p.push_back (std::make_unique<AudioParameterFloat> (
        ParameterID { "threshold", 1 }, "Umbral",
        NormalisableRange<float> (-80.0f, -25.0f, 0.1f), -55.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction (
            [] (float v, int) { return String (v, 1) + " dB"; })));

    p.push_back (std::make_unique<AudioParameterInt> (ParameterID { "voices", 1 }, "Voces", 1, 6, 6));

    p.push_back (std::make_unique<AudioParameterChoice> (
        ParameterID { "mode", 1 }, "Modo", StringArray { "Rapido", "Preciso" }, 1));

    p.push_back (std::make_unique<AudioParameterInt> (
        ParameterID { "octave", 1 }, "Octava", -2, 2, 0,
        AudioParameterIntAttributes().withStringFromValueFunction (
            [] (int v, int) { return (v > 0 ? String ("+") : String()) + String (v); })));

    p.push_back (std::make_unique<AudioParameterInt> (
        ParameterID { "lowNote", 1 }, "Nota grave", 28, 100, 40,
        AudioParameterIntAttributes().withStringFromValueFunction (noteText)
                                     .withValueFromStringFunction (noteParse)));

    p.push_back (std::make_unique<AudioParameterInt> (
        ParameterID { "highNote", 1 }, "Nota aguda", 28, 100, 88,
        AudioParameterIntAttributes().withStringFromValueFunction (noteText)
                                     .withValueFromStringFunction (noteParse)));

    StringArray channels;
    for (int i = 1; i <= 16; ++i) channels.add (String (i));
    p.push_back (std::make_unique<AudioParameterChoice> (
        ParameterID { "channel", 1 }, "Canal MIDI", channels, 0));

    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "thru", 1 }, "Audio directo", true));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "synth", 1 }, "Sinte interno", true));
    p.push_back (std::make_unique<AudioParameterFloat> (
        ParameterID { "synthLevel", 1 }, "Nivel sinte", NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.5f));

    return { p.begin(), p.end() };
}

GuitarMidiProcessor::GuitarMidiProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",  AudioChannelSet::stereo(), true)
                        .withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "GuitarMidi", createLayout()),
      fftA (13), fftB (14),
      ring (ringSize, 0.0f),
      fftData (2 * 16384, 0.0f),
      mag (8192 + 1, 0.0f),
      winA (4096, 0.0f),
      winB (8192, 0.0f)
{
    makeWindow (winA, sumWinA);
    makeWindow (winB, sumWinB);

    for (int n = 0; n < 128; ++n)
        noteFreq[(size_t) n] = 440.0f * std::pow (2.0f, ((float) n - 69.0f) / 12.0f);

    emitted.fill (-1);

    pGain       = apvts.getRawParameterValue ("gain");
    pThreshold  = apvts.getRawParameterValue ("threshold");
    pVoices     = apvts.getRawParameterValue ("voices");
    pMode       = apvts.getRawParameterValue ("mode");
    pOctave     = apvts.getRawParameterValue ("octave");
    pLow        = apvts.getRawParameterValue ("lowNote");
    pHigh       = apvts.getRawParameterValue ("highNote");
    pChannel    = apvts.getRawParameterValue ("channel");
    pThru       = apvts.getRawParameterValue ("thru");
    pSynth      = apvts.getRawParameterValue ("synth");
    pSynthLevel = apvts.getRawParameterValue ("synthLevel");

    recorded.reserve (4096);
    startTimerHz (20);
}

GuitarMidiProcessor::~GuitarMidiProcessor() { stopTimer(); }

void GuitarMidiProcessor::prepareToPlay (double sr, int)
{
    sampleRate = sr;
    std::fill (ring.begin(), ring.end(), 0.0f);
    writePos = hopCount = 0;
    onCount.fill (0);
    offCount.fill (0);
    age.fill (0);
    lastS.fill (0.0f);
    baseS.fill (0.0f);

    atkInc  = 1.0f / (float) (0.003 * sr);
    decayK  = std::exp (-1.0f / (float) (0.9 * sr));
    relK    = std::exp (-1.0f / (float) (0.05 * sr));
    synthClear();

    bool any = false;
    for (bool s : sounding) any = any || s;
    if (any) needAllOff = true;
    level = 0.0f;
}

bool GuitarMidiProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto out = l.getMainOutputChannelSet();
    return (out == AudioChannelSet::mono() || out == AudioChannelSet::stereo())
           && out == l.getMainInputChannelSet();
}

void GuitarMidiProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer& midi)
{
    ScopedNoDenormals noDenormals;
    midi.clear();

    const int numSamples  = buffer.getNumSamples();
    const int numChannels = jmin (buffer.getNumChannels(), 8);
    const int channel = jlimit (1, 16, (int) pChannel->load() + 1);
    const bool thru = pThru->load() > 0.5f;
    const float synthLvl = pSynthLevel->load();
    const float gainLin = Decibels::decibelsToGain (pGain->load());

    const bool wantSynth = pSynth->load() > 0.5f;
    if (synthEnabled && ! wantSynth) synthClear();
    synthEnabled = wantSynth;

    if (needAllOff.exchange (false))
    {
        for (int n = 0; n < 128; ++n)
            if (sounding[(size_t) n])
            {
                if (emitted[(size_t) n] >= 0) midi.addEvent (MidiMessage::noteOff (channel, emitted[(size_t) n]), 0);
                sounding[(size_t) n] = false;
                emitted[(size_t) n] = -1;
            }
        synthClear();
        updateMasks();
    }

    int64_t blockStart = samplesProcessed;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            if (auto t = pos->getTimeInSamples())
                blockStart = *t;

    std::array<float*, 8> ch {};
    for (int c = 0; c < numChannels; ++c) ch[(size_t) c] = buffer.getWritePointer (c);

    float peak = 0.0f;
    for (int i = 0; i < numSamples; ++i)
    {
        float s = 0.0f;
        for (int c = 0; c < numChannels; ++c) s += ch[(size_t) c][i];
        if (numChannels > 0) s /= (float) numChannels;
        s *= gainLin;

        peak = jmax (peak, std::abs (s));
        ring[(size_t) writePos] = s;
        writePos = (writePos + 1) & (ringSize - 1);

        if (++hopCount >= hop)
        {
            hopCount = 0;
            analyse (i, blockStart + i, midi, channel);
        }

        const float syn = synthEnabled ? synthRender() * synthLvl : 0.0f;
        for (int c = 0; c < numChannels; ++c)
            ch[(size_t) c][i] = (thru ? ch[(size_t) c][i] : 0.0f) + syn;
    }

    level.store (jmax (peak, level.load() * 0.85f));
    samplesProcessed += numSamples;
}

void GuitarMidiProcessor::analyse (int sampleOffset, int64_t absSample, MidiBuffer& midi, int channel)
{
    // 1) FFT de la ventana mas reciente (relleno con ceros x2 para interpolar)
    const bool fast = pMode->load() < 0.5f;
    const int N = fast ? 4096 : 8192;
    const int padded = 2 * N;
    currentWindow = N;
    auto& fftObj = fast ? fftA : fftB;
    const auto& win = fast ? winA : winB;
    const float sumW = fast ? sumWinA : sumWinB;

    for (int k = 0; k < N; ++k)
        fftData[(size_t) k] = ring[(size_t) ((writePos + ringSize - N + k) & (ringSize - 1))] * win[(size_t) k];
    std::fill (fftData.begin() + N, fftData.begin() + 2 * padded, 0.0f);
    fftObj.performFrequencyOnlyForwardTransform (fftData.data());

    const float norm = 2.0f / sumW;
    const int nBins = padded / 2;
    for (int k = 0; k <= nBins; ++k) mag[(size_t) k] = fftData[(size_t) k] * norm;

    // 2) seleccion iterativa de notas (suma armonica + supresion)
    const float thr    = Decibels::decibelsToGain (pThreshold->load());
    const int   lo     = jmin ((int) pLow->load(), (int) pHigh->load());
    const int   hi     = jmax ((int) pLow->load(), (int) pHigh->load());
    const int   voicesMax = jlimit (1, 6, (int) pVoices->load());
    const float binHz  = (float) sampleRate / (float) padded;

    std::array<bool, 128>  detected {};
    std::array<int, 128>   velocity {};
    std::array<float, 128> detS {};
    float firstS = 0.0f;

    for (int v = 0; v < voicesMax; ++v)
    {
        int best = -1;
        float bestS = 0.0f;

        for (int n = lo; n <= hi; ++n)
        {
            if (detected[(size_t) n]) continue;
            float S = 0.0f, a1 = 0.0f;
            for (int h = 1; h <= kHarmonics; ++h)
            {
                const float fh = noteFreq[(size_t) n] * (float) h;
                if (fh >= (float) sampleRate * 0.45f) break;
                const int hw = jlimit (1, 3, (int) (0.4f * 0.0595f * fh / binHz + 0.5f));
                const int c = (int) (fh / binHz + 0.5f);
                if (c + hw >= nBins || c - hw < 0) break;
                float a = 0.0f;
                for (int k = c - hw; k <= c + hw; ++k) a = jmax (a, mag[(size_t) k]);
                if (h == 1) a1 = a;
                S += kWeights[h - 1] * a;
            }
            if (a1 < 0.5f * thr) continue;
            if (S > bestS) { bestS = S; best = n; }
        }

        if (best < 0 || bestS < thr) break;
        if (v == 0) firstS = bestS;
        else if (bestS < 0.15f * firstS) break;

        detected[(size_t) best] = true;
        detS[(size_t) best] = bestS;
        velocity[(size_t) best] = jlimit (25, 127, (int) (40.0f + Decibels::gainToDecibels (bestS / thr) * 2.2f));

        for (int h = 1; h <= 8; ++h)
        {
            const float fh = noteFreq[(size_t) best] * (float) h;
            const int hw = jlimit (1, 3, (int) (0.4f * 0.0595f * fh / binHz + 0.5f));
            const int c = (int) (fh / binHz + 0.5f);
            if (c + hw >= nBins || c - hw < 0) break;
            for (int k = c - hw; k <= c + hw; ++k) mag[(size_t) k] *= 0.4f;
        }
    }

    // 3) histeresis, re-pulsacion y emision de eventos
    const int shift = 12 * (int) pOctave->load();
    for (int n = 0; n < 128; ++n)
    {
        const auto i = (size_t) n;
        if (detected[i])
        {
            offCount[i] = 0;
            ++onCount[i];

            if (! sounding[i])
            {
                if (onCount[i] >= onFrames)
                {
                    const int out = n + shift;
                    if (out >= 0 && out <= 127)
                    {
                        emitted[i] = out;
                        sounding[i] = true;
                        age[i] = 0;
                        lastS[i] = baseS[i] = detS[i];
                        lastVel[i] = velocity[i];
                        emit (midi, channel, sampleOffset, absSample, out, velocity[i], true);
                    }
                }
            }
            else
            {
                ++age[i];
                // el "valle" de energia sigue la caida y sube despacio: un salto fuerte = nueva pulsacion
                baseS[i] = detS[i] < baseS[i] ? detS[i] : baseS[i] + 0.15f * (detS[i] - baseS[i]);
                if (age[i] >= 6 && detS[i] > 2.5f * baseS[i])
                {
                    emit (midi, channel, sampleOffset, absSample, emitted[i], 0, false);
                    emit (midi, channel, sampleOffset, absSample, emitted[i], velocity[i], true);
                    age[i] = 0;
                    baseS[i] = detS[i];
                    lastVel[i] = velocity[i];
                }
                lastS[i] = detS[i];
            }
        }
        else
        {
            onCount[i] = 0;
            if (sounding[i] && ++offCount[i] >= offFrames)
            {
                sounding[i] = false;
                emit (midi, channel, sampleOffset, absSample, emitted[i], 0, false);
                emitted[i] = -1;
                lastS[i] = baseS[i] = 0.0f;
            }
        }
    }
    updateMasks();
}

void GuitarMidiProcessor::emit (MidiBuffer& midi, int channel, int sampleOffset, int64_t absSample,
                                int note, int velocity, bool on)
{
    if (note < 0 || note > 127) return;

    if (on) midi.addEvent (MidiMessage::noteOn  (channel, note, (uint8) velocity), sampleOffset);
    else    midi.addEvent (MidiMessage::noteOff (channel, note), sampleOffset);

    if (synthEnabled)
    {
        if (on) synthNoteOn (note, velocity);
        else    synthNoteOff (note);
    }

    // compensar el retardo del analisis en el MIDI exportado
    const int64_t comp = on ? (int64_t) (currentWindow * 0.15f) + (int64_t) hop * (onFrames - 1)
                            : (int64_t) hop * offFrames;
    NoteEvent e { jmax<int64_t> (0, absSample - comp), note, velocity, on };

    int s1, n1, s2, n2;
    fifo.prepareToWrite (1, s1, n1, s2, n2);
    if (n1 > 0) { fifoBuf[(size_t) s1] = e; fifo.finishedWrite (1); }
}

//==============================================================================
// Sinte interno minimo (para oir las notas al instante, sin enrutar MIDI)
void GuitarMidiProcessor::synthNoteOn (int note, int velocity)
{
    Voice* v = nullptr;
    for (auto& x : voices) if (! x.active) { v = &x; break; }
    if (v == nullptr)
    {
        v = &voices[0];
        for (auto& x : voices) if (x.age > v->age) v = &x;
    }
    v->active = true;
    v->stage = 0;
    v->note = note;
    v->age = 0;
    v->phase = 0.0f;
    v->env = 0.0f;
    v->inc = (440.0f * std::pow (2.0f, ((float) note - 69.0f) / 12.0f)) / (float) sampleRate;
    v->amp = ((float) velocity / 127.0f) * 0.22f;
}

void GuitarMidiProcessor::synthNoteOff (int note)
{
    for (auto& v : voices)
        if (v.active && v.note == note && v.stage != 2) v.stage = 2;
}

void GuitarMidiProcessor::synthClear()
{
    for (auto& v : voices) v = Voice();
}

float GuitarMidiProcessor::synthRender()
{
    float out = 0.0f;
    for (auto& v : voices)
    {
        if (! v.active) continue;

        v.phase += v.inc;
        if (v.phase >= 1.0f) v.phase -= 1.0f;
        const float p = MathConstants<float>::twoPi * v.phase;
        const float s = std::sin (p) + 0.5f * std::sin (2.0f * p) + 0.25f * std::sin (3.0f * p);

        if (v.stage == 0)      { v.env += atkInc; if (v.env >= 1.0f) { v.env = 1.0f; v.stage = 1; } }
        else if (v.stage == 1) { v.env *= decayK; }
        else                   { v.env *= relK; }

        if (v.stage != 0 && v.env < 1.0e-4f) v.active = false;
        ++v.age;
        out += s * v.env * v.amp;
    }
    return std::tanh (out);
}

//==============================================================================
void GuitarMidiProcessor::updateMasks()
{
    uint64_t lo = 0, hi = 0;
    for (int n = 0; n < 64; ++n)   if (sounding[(size_t) n]) lo |= (uint64_t) 1 << n;
    for (int n = 64; n < 128; ++n) if (sounding[(size_t) n]) hi |= (uint64_t) 1 << (n - 64);
    maskLo.store (lo);
    maskHi.store (hi);
}

bool GuitarMidiProcessor::isNoteActive (int n) const noexcept
{
    if (n < 0 || n > 127) return false;
    return n < 64 ? ((maskLo.load() >> n) & 1u) != 0 : ((maskHi.load() >> (n - 64)) & 1u) != 0;
}

void GuitarMidiProcessor::timerCallback()
{
    const int ready = fifo.getNumReady();
    if (ready <= 0) return;

    int s1, n1, s2, n2;
    fifo.prepareToRead (ready, s1, n1, s2, n2);
    {
        const ScopedLock sl (recLock);
        for (int i = 0; i < n1; ++i) if ((int) recorded.size() < kMaxEvents) recorded.push_back (fifoBuf[(size_t) (s1 + i)]);
        for (int i = 0; i < n2; ++i) if ((int) recorded.size() < kMaxEvents) recorded.push_back (fifoBuf[(size_t) (s2 + i)]);
    }
    fifo.finishedRead (n1 + n2);
}

int GuitarMidiProcessor::getRecordedCount() const
{
    const ScopedLock sl (recLock);
    return (int) recorded.size();
}

void GuitarMidiProcessor::clearRecording()
{
    const ScopedLock sl (recLock);
    recorded.clear();
}

bool GuitarMidiProcessor::exportMidiFile (const File& file)
{
    std::vector<NoteEvent> events;
    {
        const ScopedLock sl (recLock);
        events = recorded;
    }
    if (events.empty()) return false;

    std::stable_sort (events.begin(), events.end(),
                      [] (const NoteEvent& a, const NoteEvent& b) { return a.sample < b.sample; });

    constexpr int ppq = 960;                       // a 120 BPM: 1 s = 1920 ticks
    const double ticksPerSample = 2.0 * ppq / sampleRate;
    const int channel = jlimit (1, 16, (int) pChannel->load() + 1);

    MidiMessageSequence notes, tempo;
    tempo.addEvent (MidiMessage::tempoMetaEvent (500000), 0.0);
    for (auto& e : events)
        notes.addEvent (e.on ? MidiMessage::noteOn (channel, e.note, (uint8) e.velocity)
                             : MidiMessage::noteOff (channel, e.note),
                        (double) e.sample * ticksPerSample);
    notes.updateMatchedPairs();

    MidiFile mf;
    mf.setTicksPerQuarterNote (ppq);
    mf.addTrack (tempo);
    mf.addTrack (notes);

    file.deleteFile();
    FileOutputStream out (file);
    if (! out.openedOk()) return false;
    return mf.writeTo (out);
}

void GuitarMidiProcessor::getStateInformation (MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, dest);
}

void GuitarMidiProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (ValueTree::fromXml (*xml));
}

AudioProcessorEditor* GuitarMidiProcessor::createEditor() { return new GuitarMidiEditor (*this); }

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new GuitarMidiProcessor(); }
