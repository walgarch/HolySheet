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
            drawNote(g, x, staffTop, staffNote, colour, keyAlteration(key, staffNote.letter));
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

    struct Stem
    {
        double start;
        double end;
        float x;
        float y;
        int flags;
    };
    std::array<std::vector<Stem>, 2> stems;
    std::vector<std::pair<double, int>> onsets;
    std::vector<const CapturedRhythm::Note*> visible;
    for (size_t i = 0; i < rhythm.count; ++i)
    {
        const auto& span = rhythm.notes[i];
        if ((span.held ? rhythm.playPosition : span.end) > firstBar && span.start < rhythm.barStart + length)
            visible.push_back(&span);
    }
    std::sort(visible.begin(), visible.end(), [](auto a, auto b) { return a->start < b->start; });

    std::array<std::array<std::optional<int>, 130>, 2> measureAccidentals {};
    for (const auto* item : visible)
    {
        const auto& span = *item;
        double end = span.held ? rhythm.playPosition : span.end;

        auto note = spellNote(span.pitch, key);
        float x = xAt(std::max(firstBar, span.start));
        float y = linespaceToY(staffTop, note.linespace);
        g.setColour(juce::Colours::white.withAlpha(0.45f));
        g.drawLine(x, y, xAt(std::min(rhythm.barStart + length, end)), y, 2.0f);
        if (span.start >= firstBar)
        {
            const double duration = end - span.start;
            auto& prior = measureAccidentals[span.start < rhythm.barStart ? 0u : 1u][(size_t)(span.pitch + 1 - note.alteration)];
            drawNote(g, x, staffTop, note, juce::Colours::white,
                     prior.value_or(keyAlteration(key, note.letter)), !span.held && duration >= 1.5);
            prior = note.alteration;
            if (!span.held && duration < 3.0)
                stems[note.linespace < 0 ? 1u : 0u].push_back({ span.start, end, x, y,
                                                               duration < 0.375 ? 2 : duration < 0.75 ? 1 : 0 });
            onsets.emplace_back(span.start, span.velocity);
        }
    }

    const bool compound = rhythm.denominator == 8 && rhythm.numerator > 3 && rhythm.numerator % 3 == 0;
    const double beatGroup = (compound ? 3.0 : 1.0) * 4.0 / rhythm.denominator;
    auto beamBeat = [&](double start) { return std::floor((start - firstBar + 0.000001) / beatGroup); };

    g.setColour(juce::Colours::white);
    for (size_t staff = 0; staff < stems.size(); ++staff)
    {
        auto& row = stems[staff];
        const float middle = linespaceToY(staffTop, staff == 0 ? 6 : -6);
        for (size_t first = 0; first < row.size();)
        {
            const auto& start = row[first];
            size_t after = first + 1;
            float high = start.y, low = start.y;
            while (after < row.size() && start.flags > 0 && row[after].flags == start.flags
                   && std::abs(beamBeat(row[after].start) - beamBeat(start.start)) < 0.5
                   && row[after].start > row[after - 1].start + 0.000001
                   && std::abs(row[after].start - row[after - 1].end) <= beatGroup / 4.0)
            {
                high = std::min(high, row[after].y);
                low = std::max(low, row[after++].y);
            }

            const bool up = (high + low) / 2.0f > middle;
            const float tip = up ? high - 24.0f : low + 24.0f;
            const float side = up ? noteRadius - 1.0f : 1.0f - noteRadius;
            for (size_t i = first; i < after; ++i)
                g.drawLine(row[i].x + side, row[i].y, row[i].x + side, tip, 1.2f);

            for (int i = 0; i < start.flags; ++i)
            {
                const float flagY = tip + (up ? 1.0f : -1.0f) * 4.0f * (float)i;
                if (after > first + 1)
                    g.drawLine(start.x + side, flagY, row[after - 1].x + side, flagY, 2.5f);
                else
                {
                    juce::Path flag;
                    flag.startNewSubPath(start.x + side, flagY);
                    flag.quadraticTo(start.x + side + 2.0f, flagY + (up ? 6.0f : -6.0f),
                                     start.x + side + 7.0f, flagY + (up ? 9.0f : -9.0f));
                    g.strokePath(flag, juce::PathStrokeType(1.5f));
                }
            }
            first = after;
        }
    }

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
                             const StaffNote& note, juce::Colour colour, int precedingAlteration, bool hollow)
{
    float y = linespaceToY(staffTop, note.linespace);

    drawLedgerLines(g, centerX, staffTop, note.linespace, juce::Colours::white.withAlpha(0.6f));

    // Note head
    g.setColour(colour);
    juce::Rectangle<float> head(centerX - noteRadius, y - noteRadius * 0.8f, noteRadius * 2.0f, noteRadius * 1.6f);
    if (hollow)
    {
        g.setColour(juce::Colour(30, 30, 35));
        g.fillEllipse(head);
        g.setColour(colour);
        g.drawEllipse(head, 1.5f);
    }
    else
        g.fillEllipse(head);

    if (note.alteration != precedingAlteration)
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
