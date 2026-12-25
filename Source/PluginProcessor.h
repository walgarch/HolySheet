#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "NoteMapper.h"
#include <array>
#include <atomic>
#include <cstdint>
#include <vector>
#include <mutex>

struct HeldNote
{
    int midiNote;
    int velocity;
};

// A note placed by the user on the staff
struct PlacedNote
{
    int midiNote;
    int velocity = 100;
};

struct CapturedRhythm
{
    struct Note
    {
        double start;
        double end;
        int pitch;
        int channel;
        int velocity;
        bool held;
    };

    std::array<Note, 256> notes {};
    size_t count = 0;
    double barStart = 0;
    double playPosition = 0;
    double bpm = 0;
    int numerator = 0;
    int denominator = 0;
    bool playing = false;

    double barLength() const { return 4.0 * numerator / denominator; }
};

class HolySheetProcessor : public juce::AudioProcessor
{
public:
    HolySheetProcessor();
    ~HolySheetProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const BusesLayout&) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "HolySheet"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;

    std::vector<HeldNote> getHeldNotes() const;
    std::vector<PlacedNote> getPlacedNotes() const;
    CapturedRhythm getRhythm() const;

    uint32_t getDisplayVersion() const { return displayVersion.load(std::memory_order_relaxed); }

    std::optional<KeySignature> getKey() const;

    void addPlacedNote(int midiNote);
    void removePlacedNote(int midiNote);
    void clearPlacedNotes();

private:
    std::array<std::atomic<uint16_t>, 128> heldChannels {};
    std::array<std::atomic<uint8_t>, 128> heldVelocity {};
    std::atomic<uint32_t> displayVersion { 0 };

    std::vector<PlacedNote> placedNotes;
    std::vector<int> notesToSend;
    mutable std::mutex notesMutex;

    std::array<int, 128> pendingNoteOff;
    double currentSampleRate = 44100.0;

    void clearHeldNotes();

    std::array<std::atomic<uint32_t>, 12> pitchClassCounts {};
    std::array<uint8_t, 64> recentPitches;
    size_t nextPitch = 0;

    void captureRhythm(const juce::MidiBuffer&, int numSamples);
    CapturedRhythm rhythm;
    CapturedRhythm displayRhythm;
    mutable juce::SpinLock rhythmLock;
    size_t nextRhythmNote = 0;
    bool rhythmDirty = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(HolySheetProcessor)
};
