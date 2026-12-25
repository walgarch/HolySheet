#include "StaffRenderer.h"
#include "PluginProcessor.h"

static juce::String accidental(int alteration)
{
    return juce::CharPointer_UTF8(alteration > 0 ? "\xe2\x99\xaf" : alteration < 0 ? "\xe2\x99\xad" : "\xe2\x99\xae");
}

StaffRenderer::StaffRenderer()
{
}

void StaffRenderer::draw(juce::Graphics& g, juce::Rectangle<int> bounds,
                          const std::vector<HeldNote>& liveNotes,
                          const std::vector<PlacedNote>& placedNotes,
                          int hoveredLinespace, KeySignature key, const CapturedRhythm& rhythm)
{
    g.fillAll(juce::Colour(30, 30, 35));

    float staffTop = getStaffTop(bounds);

    drawStaffLines(g, bounds, staffTop);
    drawClefs(g, bounds.getX() + 20.0f, staffTop);

    // Draw hover ghost (semi-transparent note where mouse is)
    if (hoveredLinespace > -999)
        drawHoverGhost(g, staffTop, hoveredLinespace, bounds);

    const std::array<int, 7> sharps { 10, 7, 11, 8, 5, 9, 6 };
    const std::array<int, 7> flats { 6, 9, 5, 8, 4, 7, 3 };
    g.setColour(juce::Colours::white.withAlpha(0.9f));
    g.setFont(juce::FontOptions(19.0f));
    for (int i = 0; i < std::abs(key.fifths); ++i)
    {
        auto linespace = (key.fifths > 0 ? sharps : flats)[(size_t)i];
        for (int position : { linespace, linespace - 14 })
            g.drawText(accidental(key.fifths), bounds.getX() + 62 + i * 11,
                       (int)linespaceToY(staffTop, position) - 12, 12, 24, juce::Justification::centred);
    }

    float placedStart = noteAreaStartX + std::abs(key.fifths) * 11.0f;
    float groupWidth = (bounds.getWidth() - 30.0f - placedStart) / 2.0f;

    auto drawGroup = [&](std::vector<int> midiNotes, float startX, float direction, juce::Colour colour)
    {
        if (midiNotes.empty())
            return;

        std::sort(midiNotes.begin(), midiNotes.end());
        float spacing = juce::jmin(35.0f, groupWidth / (float)midiNotes.size());

        for (size_t i = 0; i < midiNotes.size(); ++i)
        {
            size_t index = direction > 0 ? i : midiNotes.size() - 1 - i;
            float x = startX + direction * (float)i * spacing;
            auto staffNote = spellNote(midiNotes[index], key);
            drawNote(g, x, staffTop, staffNote, colour, key);
            drawNoteLabel(g, x, staffTop, staffNote, colour.withAlpha(0.6f));
        }
    };

    std::vector<int> placed, live;
    for (const auto& n : placedNotes) placed.push_back(n.midiNote);
    for (const auto& n : liveNotes) live.push_back(n.midiNote);

    drawGroup(placed, bounds.getX() + placedStart, 1.0f, juce::Colour(0, 200, 220));
    if (!rhythm.playing && (rhythm.count == 0 || !liveNotes.empty()))
    {
        drawGroup(live, bounds.getRight() - 30.0f, -1.0f, juce::Colours::white);
        return;
    }

    const float left = bounds.getX() + placedStart + groupWidth;
    const float right = bounds.getRight() - 18.0f;
    const double length = rhythm.barLength();
    const double firstBar = rhythm.barStart - length;
    auto xAt = [&](double beat)
    {
        return left + (right - left) * (float)((beat - firstBar) / (2.0 * length));
    };

    g.setColour(juce::Colours::white.withAlpha(0.55f));
    for (double bar : { firstBar, rhythm.barStart, rhythm.barStart + length })
        g.drawVerticalLine((int)xAt(bar), staffTop, linespaceToY(staffTop, -10));

    if (rhythm.playing)
    {
        g.setColour(juce::Colour(0, 200, 220).withAlpha(0.8f));
        g.drawVerticalLine((int)juce::jlimit(left, right, xAt(rhythm.playPosition)),
                           staffTop - 6.0f, linespaceToY(staffTop, -10) + 6.0f);
    }

    auto meter = juce::String(rhythm.numerator) + "/" + juce::String(rhythm.denominator);
    g.setFont(juce::FontOptions(13.0f));
    g.drawText(meter + "  |  " + juce::String(rhythm.bpm, 1) + " BPM",
               bounds.reduced(12, 8).removeFromTop(18), juce::Justification::centredRight);

    std::vector<std::pair<double, int>> onsets;
    for (size_t i = 0; i < rhythm.count; ++i)
    {
        const auto& span = rhythm.notes[i];
        double end = span.held ? rhythm.playPosition : span.end;
        if (end <= firstBar || span.start >= rhythm.barStart + length)
            continue;

        auto note = spellNote(span.pitch, key);
        float x = xAt(std::max(firstBar, span.start));
        float y = linespaceToY(staffTop, note.linespace);
        g.setColour(juce::Colours::white.withAlpha(0.45f));
        g.drawLine(x, y, xAt(std::min(rhythm.barStart + length, end)), y, 2.0f);
        if (span.start >= firstBar)
        {
            drawNote(g, x, staffTop, note, juce::Colours::white, key);
            onsets.emplace_back(span.start, span.velocity);
        }
    }

    std::sort(onsets.begin(), onsets.end());
    const std::array<const char*, 8> markings { "ppp", "pp", "p", "mp", "mf", "f", "ff", "fff" };
    g.setColour(juce::Colours::white.withAlpha(0.85f));
    g.setFont(juce::FontOptions(14.0f).withStyle("Italic"));
    int previousDynamic = -1;
    for (size_t i = 0; i < onsets.size();)
    {
        double start = onsets[i].first;
        int velocity = onsets[i++].second;
        while (i < onsets.size() && onsets[i].first - start < 0.000001)
            velocity = std::max(velocity, onsets[i++].second);

        int dynamic = velocity / 16;
        if (dynamic == previousDynamic)
            continue;

        g.drawText(markings[(size_t)dynamic], (int)xAt(start) - 14, bounds.getBottom() - 58,
                   28, 20, juce::Justification::centred);
        previousDynamic = dynamic;
    }
}

void StaffRenderer::drawStaffLines(juce::Graphics& g, juce::Rectangle<int> bounds, float staffTop)
{
    g.setColour(juce::Colours::white.withAlpha(0.7f));

    for (float top : { staffTop, linespaceToY(staffTop, -2) })
        for (int i = 0; i < 5; ++i)
            g.drawHorizontalLine((int)(top + i * staffLineSpacing), (float)bounds.getX() + 10.0f,
                                 (float)bounds.getRight() - 10.0f);

    g.drawVerticalLine(bounds.getX() + 10, staffTop, linespaceToY(staffTop, -10) + 1.0f);
}

void StaffRenderer::drawClefs(juce::Graphics& g, float x, float staffTop)
{
    g.setColour(juce::Colours::white.withAlpha(0.9f));
    g.setFont(juce::FontOptions(staffLineSpacing * 5.5f));
    auto font = g.getCurrentFont();

    juce::String trebleClef = juce::CharPointer_UTF8("\xf0\x9d\x84\x9e");
    if (font.getStringWidth(trebleClef) == 0)
        trebleClef = "G";

    g.drawText(trebleClef,
               (int)x, (int)(staffTop - staffLineSpacing * 1.5f),
               40, (int)(staffLineSpacing * 7),
               juce::Justification::centredLeft, false);

    juce::String bassClef = juce::CharPointer_UTF8("\xf0\x9d\x84\xa2");
    if (font.getStringWidth(bassClef) == 0)
        bassClef = "F";

    float bassTop = linespaceToY(staffTop, -2);
    g.setFont(juce::FontOptions(staffLineSpacing * 4.0f));
    g.drawText(bassClef,
               (int)x, (int)(bassTop - staffLineSpacing * 0.5f),
               40, (int)(staffLineSpacing * 4),
               juce::Justification::centredLeft, false);
}

void StaffRenderer::drawNote(juce::Graphics& g, float centerX, float staffTop,
                             const StaffNote& note, juce::Colour colour, KeySignature key)
{
    float y = linespaceToY(staffTop, note.linespace);

    drawLedgerLines(g, centerX, staffTop, note.linespace, juce::Colours::white.withAlpha(0.6f));

    // Note head
    g.setColour(colour);
    g.fillEllipse(centerX - noteRadius, y - noteRadius * 0.8f,
                  noteRadius * 2.0f, noteRadius * 1.6f);

    if (note.alteration != keyAlteration(key, note.letter))
    {
        g.setColour(juce::Colour(255, 165, 0));
        g.setFont(juce::FontOptions(staffLineSpacing * 1.5f));
        g.drawText(accidental(note.alteration),
                   (int)(centerX + sharpOffsetX), (int)(y - staffLineSpacing * 0.75f),
                   14, (int)(staffLineSpacing * 1.5f),
                   juce::Justification::centred, false);
    }
}

void StaffRenderer::drawNoteLabel(juce::Graphics& g, float centerX, float staffTop,
                                   const StaffNote& note, juce::Colour colour)
{
    g.setColour(colour);
    g.setFont(juce::FontOptions(10.0f));

    auto label = juce::String::charToString("CDEFGAB"[note.letter]);
    if (note.alteration != 0)
        label += accidental(note.alteration);
    label += juce::String(note.octave);

    g.drawText(label,
               (int)(centerX - 15), (int)(linespaceToY(staffTop, -12) + 4.0f),
               30, 14,
               juce::Justification::centred, false);
}

void StaffRenderer::drawHoverGhost(juce::Graphics& g, float staffTop, int linespace,
                                    juce::Rectangle<int> bounds)
{
    float y = linespaceToY(staffTop, linespace);
    float centerX = bounds.getCentreX();

    // Ghost note head
    g.setColour(juce::Colour(0, 200, 220).withAlpha(0.3f));
    g.fillEllipse(centerX - noteRadius, y - noteRadius * 0.8f,
                  noteRadius * 2.0f, noteRadius * 1.6f);

    drawLedgerLines(g, centerX, staffTop, linespace, juce::Colours::white.withAlpha(0.15f));
}

void StaffRenderer::drawLedgerLines(juce::Graphics& g, float centerX, float staffTop,
                                     int linespace, juce::Colour colour)
{
    g.setColour(colour);

    auto ledger = [&](int ls)
    {
        g.drawHorizontalLine((int)linespaceToY(staffTop, ls), centerX - noteRadius - 4, centerX + noteRadius + 4);
    };

    if (linespace == 0)
        ledger(0);

    for (int ls = 12; ls <= linespace; ls += 2)
        ledger(ls);

    for (int ls = -12; ls >= linespace; ls -= 2)
        ledger(ls);
}

float StaffRenderer::linespaceToY(float staffTop, int linespace) const
{
    float y = staffTop + (10.0f - linespace) * (staffLineSpacing / 2.0f);
    return linespace < 0 ? y + staffGap : y;
}

float StaffRenderer::getStaffTop(juce::Rectangle<int> bounds) const
{
    return bounds.getCentreY() - 10.0f - (linespaceToY(0.0f, -10) / 2.0f);
}

int StaffRenderer::yToLinespace(float staffTop, float y) const
{
    float halfSpace = staffLineSpacing / 2.0f;
    float betweenStaves = (linespaceToY(staffTop, 0) + linespaceToY(staffTop, -1)) / 2.0f;
    if (y > betweenStaves)
        y -= staffGap;
    return (int)std::round(10.0f - (y - staffTop) / halfSpace);
}
