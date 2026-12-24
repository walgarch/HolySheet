#include "StaffRenderer.h"
#include "PluginProcessor.h"

StaffRenderer::StaffRenderer()
{
}

void StaffRenderer::draw(juce::Graphics& g, juce::Rectangle<int> bounds,
                          const std::vector<HeldNote>& liveNotes,
                          const std::vector<PlacedNote>& placedNotes,
                          int hoveredLinespace)
{
    g.fillAll(juce::Colour(30, 30, 35));

    float staffTop = getStaffTop(bounds);

    drawStaffLines(g, bounds, staffTop);
    drawClefs(g, bounds.getX() + 20.0f, staffTop);

    // Draw hover ghost (semi-transparent note where mouse is)
    if (hoveredLinespace > -999)
        drawHoverGhost(g, staffTop, hoveredLinespace, bounds);

    float groupWidth = (bounds.getRight() - 20.0f - noteAreaStartX) / 2.0f;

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
            auto staffNote = midiToStaffNote(midiNotes[index]);
            drawNote(g, x, staffTop, staffNote, colour);
            drawNoteLabel(g, x, staffTop, staffNote, colour.withAlpha(0.6f));
        }
    };

    std::vector<int> placed, live;
    for (const auto& n : placedNotes) placed.push_back(n.midiNote);
    for (const auto& n : liveNotes) live.push_back(n.midiNote);

    drawGroup(placed, bounds.getX() + noteAreaStartX, 1.0f, juce::Colour(0, 200, 220));
    drawGroup(live, bounds.getRight() - 30.0f, -1.0f, juce::Colours::white);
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
                              const StaffNote& note, juce::Colour colour)
{
    float y = linespaceToY(staffTop, note.linespace);

    drawLedgerLines(g, centerX, staffTop, note.linespace, juce::Colours::white.withAlpha(0.6f));

    // Note head
    g.setColour(colour);
    g.fillEllipse(centerX - noteRadius, y - noteRadius * 0.8f,
                  noteRadius * 2.0f, noteRadius * 1.6f);

    // Sharp
    if (note.sharp)
    {
        g.setColour(juce::Colour(255, 165, 0));
        g.setFont(juce::FontOptions(staffLineSpacing * 1.5f));
        g.drawText("#",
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

    static const char* noteNames[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    int step = ((note.linespace % 7) + 7) % 7;
    static const int stepToSemitone[] = { 0, 2, 4, 5, 7, 9, 11 };
    int semitone = stepToSemitone[step] + (note.sharp ? 1 : 0);
    juce::String label = juce::String(noteNames[semitone % 12]) + juce::String(note.octave);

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
