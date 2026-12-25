#include "PluginProcessor.h"
#include <algorithm>

HolySheetProcessor::HolySheetProcessor()
    : AudioProcessor(BusesProperties()
          .withOutput("Output", juce::AudioChannelSet::stereo(), true))
{
    pendingNoteOff.fill(-1);
    recentPitches.fill(12);
}

void HolySheetProcessor::prepareToPlay(double sampleRate, int)
{
    if (sampleRate > 0.0)
        currentSampleRate = sampleRate;
}

void HolySheetProcessor::releaseResources()
{
    clearHeldNotes();
    captureRhythm({}, 0);
}

bool HolySheetProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void HolySheetProcessor::processBlock(juce::AudioBuffer<float>& buffer,
                                       juce::MidiBuffer& midiMessages)
{
    buffer.clear();
    bool changed = false;

    for (const auto metadata : midiMessages)
    {
        auto msg = metadata.getMessage();
        if (!msg.isNoteOnOrOff() && !msg.isAllNotesOff() && !msg.isAllSoundOff())
            continue;

        auto channelBit = (uint16_t)(1u << (msg.getChannel() - 1));

        if (msg.isNoteOn())
        {
            heldVelocity[(size_t)msg.getNoteNumber()].store(msg.getVelocity());
            heldChannels[(size_t)msg.getNoteNumber()].fetch_or(channelBit);
            auto pitchClass = (uint8_t)(msg.getNoteNumber() % 12);
            auto& previous = recentPitches[nextPitch];
            if (previous != pitchClass)
            {
                if (previous < pitchClassCounts.size())
                    pitchClassCounts[previous].fetch_sub(1, std::memory_order_relaxed);
                pitchClassCounts[pitchClass].fetch_add(1, std::memory_order_relaxed);
                previous = pitchClass;
            }
            nextPitch = (nextPitch + 1) % recentPitches.size();
            changed = true;
        }
        else if (msg.isNoteOff())
        {
            heldChannels[(size_t)msg.getNoteNumber()].fetch_and((uint16_t)~channelBit);
            changed = true;
        }
        else
        {
            for (auto& channels : heldChannels)
                channels.fetch_and((uint16_t)~channelBit);
            changed = true;
        }
    }

    const int numSamples = buffer.getNumSamples();
    if (numSamples > 0)
        captureRhythm(midiMessages, numSamples);
    std::unique_lock<std::mutex> lock(notesMutex, std::try_to_lock);

    if (lock.owns_lock())
    {
        for (int note : notesToSend)
        {
            if (pendingNoteOff[(size_t)note] >= 0)
                midiMessages.addEvent(juce::MidiMessage::noteOff(1, note), 0);

            midiMessages.addEvent(juce::MidiMessage::noteOn(1, note, (juce::uint8)100), 0);
            pendingNoteOff[(size_t)note] = juce::jmax(1, (int)(currentSampleRate * 0.1));
        }
        notesToSend.clear();
    }

    for (int note = 0; note < 128; ++note)
    {
        auto& remaining = pendingNoteOff[(size_t)note];
        if (remaining < 0)
            continue;

        if (remaining < numSamples)
        {
            midiMessages.addEvent(juce::MidiMessage::noteOff(1, note), remaining);
            remaining = -1;
        }
        else
        {
            remaining -= numSamples;
        }
    }

    if (changed)
        displayVersion.fetch_add(1, std::memory_order_relaxed);
}

void HolySheetProcessor::captureRhythm(const juce::MidiBuffer& midi, int numSamples)
{
    auto* hostPlayHead = numSamples > 0 ? getPlayHead() : nullptr;
    auto position = hostPlayHead != nullptr ? hostPlayHead->getPosition() : juce::Optional<juce::AudioPlayHead::PositionInfo> {};
    auto ppq = position ? position->getPpqPosition() : juce::Optional<double> {};
    auto bpm = position ? position->getBpm() : juce::Optional<double> {};
    auto meter = position ? position->getTimeSignature() : juce::Optional<juce::AudioPlayHead::TimeSignature> {};

    if (position && position->getIsPlaying() && ppq && std::isfinite(*ppq)
        && bpm && std::isfinite(*bpm) && *bpm > 0 && meter && meter->numerator > 0 && meter->denominator > 0)
    {
        const double beatsPerSample = *bpm / (60.0 * currentSampleRate);
        if (!rhythm.playing || meter->numerator != rhythm.numerator || meter->denominator != rhythm.denominator
            || std::abs(*ppq - rhythm.playPosition) > 0.02)
        {
            rhythm.count = 0;
            nextRhythmNote = 0;
        }

        rhythm.playing = true;
        rhythm.bpm = *bpm;
        rhythm.numerator = meter->numerator;
        rhythm.denominator = meter->denominator;
        auto bar = position->getPpqPositionOfLastBarStart();
        rhythm.barStart = bar && std::isfinite(*bar) ? *bar : std::floor(*ppq / rhythm.barLength()) * rhythm.barLength();
        rhythm.playPosition = *ppq + numSamples * beatsPerSample;

        for (const auto event : midi)
        {
            if (event.numBytes != 3)
                continue;

            auto message = event.getMessage();
            const bool allOff = message.isAllNotesOff() || message.isAllSoundOff();
            if (!allOff && !message.isNoteOnOrOff())
                continue;

            int channel = message.getChannel();
            int pitch = allOff ? -1 : message.getNoteNumber();
            double beat = *ppq + event.samplePosition * beatsPerSample;
            for (size_t i = 0; i < rhythm.count; ++i)
            {
                auto& note = rhythm.notes[i];
                if (note.held && note.channel == channel && (allOff || note.pitch == pitch))
                {
                    note.held = false;
                    note.end = beat;
                }
            }

            if (message.isNoteOn())
            {
                rhythm.notes[nextRhythmNote] = { beat, beat, pitch, channel, message.getVelocity(), true };
                nextRhythmNote = (nextRhythmNote + 1) % rhythm.notes.size();
                rhythm.count = std::min(rhythm.count + 1, rhythm.notes.size());
            }
        }
        rhythmDirty = true;
    }
    else if (rhythm.playing)
    {
        for (size_t i = 0; i < rhythm.count; ++i)
        {
            auto& note = rhythm.notes[i];
            if (note.held)
            {
                note.held = false;
                note.end = rhythm.playPosition;
            }
        }
        rhythm.playing = false;
        rhythmDirty = true;
    }

    if (rhythmDirty)
    {
        juce::SpinLock::ScopedTryLockType lock(rhythmLock);
        if (lock.isLocked())
        {
            displayRhythm = rhythm;
            rhythmDirty = false;
            displayVersion.fetch_add(1, std::memory_order_relaxed);
        }
    }
}

CapturedRhythm HolySheetProcessor::getRhythm() const
{
    juce::SpinLock::ScopedLockType lock(rhythmLock);
    return displayRhythm;
}

void HolySheetProcessor::clearHeldNotes()
{
    for (auto& channels : heldChannels)
        channels.store(0);
    displayVersion.fetch_add(1, std::memory_order_relaxed);
}

std::optional<KeySignature> HolySheetProcessor::getKey() const
{
    std::array<double, 12> histogram {};
    for (size_t i = 0; i < histogram.size(); ++i)
        histogram[i] = pitchClassCounts[i].load(std::memory_order_relaxed);

    if (std::count_if(histogram.begin(), histogram.end(), [](auto count) { return count > 0; }) < 4)
        return std::nullopt;

    double correlation = 0;
    auto detected = detectKey(histogram, correlation);
    return correlation >= 0.65 ? std::optional { detected } : std::nullopt;
}

std::vector<HeldNote> HolySheetProcessor::getHeldNotes() const
{
    std::vector<HeldNote> notes;
    for (int note = 0; note < 128; ++note)
        if (heldChannels[(size_t)note].load() != 0)
            notes.push_back({ note, heldVelocity[(size_t)note].load() });
    return notes;
}

std::vector<PlacedNote> HolySheetProcessor::getPlacedNotes() const
{
    std::lock_guard<std::mutex> lock(notesMutex);
    return placedNotes;
}

void HolySheetProcessor::addPlacedNote(int midiNote)
{
    {
        std::lock_guard<std::mutex> lock(notesMutex);

        for (const auto& n : placedNotes)
            if (n.midiNote == midiNote)
                return;

        placedNotes.push_back({ midiNote, 100 });
        notesToSend.push_back(midiNote);
    }
    displayVersion.fetch_add(1, std::memory_order_relaxed);
}

void HolySheetProcessor::removePlacedNote(int midiNote)
{
    {
        std::lock_guard<std::mutex> lock(notesMutex);
        placedNotes.erase(
            std::remove_if(placedNotes.begin(), placedNotes.end(),
                [&](const PlacedNote& n) { return n.midiNote == midiNote; }),
            placedNotes.end());
    }
    displayVersion.fetch_add(1, std::memory_order_relaxed);
}

void HolySheetProcessor::clearPlacedNotes()
{
    {
        std::lock_guard<std::mutex> lock(notesMutex);
        placedNotes.clear();
    }
    displayVersion.fetch_add(1, std::memory_order_relaxed);
}

void HolySheetProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    juce::XmlElement xml("HolySheet");
    for (const auto& n : getPlacedNotes())
        xml.createNewChildElement("Note")->setAttribute("midi", n.midiNote);
    copyXmlToBinary(xml, destData);
}

void HolySheetProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary(data, sizeInBytes);
    if (xml == nullptr || !xml->hasTagName("HolySheet"))
        return;

    std::vector<PlacedNote> restored;
    for (auto* child : xml->getChildWithTagNameIterator("Note"))
    {
        int midi = child->getIntAttribute("midi", -1);
        bool duplicate = std::any_of(restored.begin(), restored.end(),
            [&](const PlacedNote& n) { return n.midiNote == midi; });
        if (midi >= 0 && midi <= 127 && !duplicate)
            restored.push_back({ midi, 100 });
    }

    {
        std::lock_guard<std::mutex> lock(notesMutex);
        placedNotes = std::move(restored);
    }
    displayVersion.fetch_add(1, std::memory_order_relaxed);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new HolySheetProcessor();
}
