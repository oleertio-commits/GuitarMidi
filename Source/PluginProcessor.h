#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>
#include <vector>

// GuitarMidi: convierte la senal de una guitarra en notas MIDI polifonicas.
class GuitarMidiProcessor : public juce::AudioProcessor,
                            private juce::Timer
{
public:
    static constexpr int ringSize  = 8192;   // potencia de 2
    static constexpr int hop       = 256;    // analisis cada 256 muestras (~5 ms)
    static constexpr int onFrames  = 2;
    static constexpr int offFrames = 8;
    static constexpr int numVoices = 12;

    GuitarMidiProcessor();
    ~GuitarMidiProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "GuitarMidi"; }
    bool acceptsMidi() const override  { return false; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // --- usado por el editor ---
    bool  isNoteActive (int note) const noexcept;   // nota detectada (sin transposicion)
    float getLevel() const noexcept { return level.load(); }
    int   getRecordedCount() const;
    void  clearRecording();
    bool  exportMidiFile (const juce::File& file);

    juce::AudioProcessorValueTreeState apvts;

private:
    struct NoteEvent { int64_t sample; int note; int velocity; bool on; };
    struct Voice
    {
        bool active = false;
        int stage = 0;          // 0 ataque, 1 caida, 2 liberacion
        int note = -1;
        uint32_t age = 0;
        float phase = 0.0f, inc = 0.0f, env = 0.0f, amp = 0.0f;
    };

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void analyse (int sampleOffset, int64_t absoluteSample, juce::MidiBuffer& midi, int channel);
    void emit (juce::MidiBuffer& midi, int channel, int sampleOffset, int64_t absSample,
               int note, int velocity, bool on);
    void updateMasks();
    void timerCallback() override;

    void  synthNoteOn (int note, int velocity);
    void  synthNoteOff (int note);
    void  synthClear();
    float synthRender();

    juce::dsp::FFT fftA, fftB;                        // ventana 4096 / 8192, relleno x2
    std::vector<float> ring, fftData, mag, winA, winB;
    float sumWinA = 1.0f, sumWinB = 1.0f;
    std::array<float, 128> noteFreq {};
    int writePos = 0, hopCount = 0, currentWindow = 4096;
    double sampleRate = 44100.0;
    int64_t samplesProcessed = 0;
    bool synthEnabled = true;

    std::array<int, 128>   onCount {}, offCount {}, age {}, lastVel {}, emitted {};
    std::array<float, 128> lastS {}, baseS {};
    std::array<bool, 128>  sounding {};
    std::atomic<bool> needAllOff { false };

    std::array<Voice, numVoices> voices;
    float atkInc = 0.01f, decayK = 0.9999f, relK = 0.999f;

    std::atomic<uint64_t> maskLo { 0 }, maskHi { 0 };
    std::atomic<float> level { 0.0f };

    std::atomic<float> *pGain = nullptr, *pThreshold = nullptr, *pVoices = nullptr, *pMode = nullptr,
                       *pOctave = nullptr, *pLow = nullptr, *pHigh = nullptr, *pChannel = nullptr,
                       *pThru = nullptr, *pSynth = nullptr, *pSynthLevel = nullptr;

    juce::AbstractFifo fifo { 4096 };
    std::array<NoteEvent, 4096> fifoBuf {};
    mutable juce::CriticalSection recLock;
    std::vector<NoteEvent> recorded;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GuitarMidiProcessor)
};
