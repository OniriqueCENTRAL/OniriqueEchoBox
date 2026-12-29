#if __has_include ("ui/OniriqueTheme.h")
 #include "ui/OniriqueTheme.h"
#elif __has_include ("UI/OniriqueTheme.h")
 #include "UI/OniriqueTheme.h"
#elif __has_include ("OniriqueTheme.h")
 #include "OniriqueTheme.h"
#elif __has_include ("../License/OniriqueTheme.h")
 #include "../License/OniriqueTheme.h"
#elif __has_include ("../../License/OniriqueTheme.h")
 #include "../../License/OniriqueTheme.h"
#else
 #include "License/OniriqueTheme.h"
#endif
#include "EchoDisplay.h"

#include "Theme.h"

namespace onirique
{

using namespace theme;

namespace
{
    constexpr float kFloorDb = -48.0f;

    float heightOf (float level) noexcept
    {
        if (level <= 0.0f)
            return 0.0f;

        return jlimit (0.0f, 1.0f, (Decibels::gainToDecibels (level, -100.0f) - kFloorDb) / -kFloorDb);
    }

    float smoothstep (float a, float b, float x) noexcept
    {
        const auto t = jlimit (0.0f, 1.0f, (x - a) / (b - a));
        return t * t * (3.0f - 2.0f * t);
    }

    String timeText (float ms)
    {
        return ms >= 1000.0f ? String (ms / 1000.0f, 2) + "s" : String (roundToInt (ms)) + "ms";
    }

    /** Reels of tape: a hub, three spokes, and the tape wound round them. */
    void drawReel (Graphics& g, Point<float> centre, float radius, float wound, float angle, Colour colour, float alpha)
    {
        const auto disc = [centre] (float r) { return Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (centre); };

        g.setColour (onirique::look::tint (0xff1c0d10).withAlpha (alpha));
        g.fillEllipse (disc (radius));

        // The tape on it, a ring that grows and shrinks.
        g.setColour (sobre::dataDeep().withAlpha (alpha));
        g.fillEllipse (disc (radius * (0.42f + 0.4f * wound)));

        g.setColour (colour.withAlpha (alpha));
        g.drawEllipse (disc (radius), 1.6f);

        for (int k = 0; k < 3; ++k)
        {
            const auto a = angle + (float) k * MathConstants<float>::twoPi / 3.0f;
            const Point<float> way (std::sin (a), -std::cos (a));
            g.drawLine ({ centre + way * (radius * 0.24f), centre + way * (radius * 0.94f) }, 1.8f);
        }

        g.fillEllipse (disc (radius * 0.2f));
    }
}

Colour EchoDisplay::characterColour (float c)
{
    // White when digital, the colour of the interface as it nears the tape.
    return sobre::ink.interpolatedWith (sobre::data(), smoothstep (0.15f, 0.7f, c));
}

EchoDisplay::EchoDisplay (EchoBoxProcessor& p) : processor (p)
{
    setOpaque (false);
}

float EchoDisplay::lastHitAgeMs() const
{
    const auto head = processor.getTraceHead();
    const auto reach = EchoBoxProcessor::kTraceFrames - 8;

    // The last frame that rose clearly over the ones before it.
    for (int back = 0; back < reach; ++back)
    {
        const auto now = processor.getTraceFrame (head - back).in;

        if (now < 0.03f)
            continue;

        float before = 0.0f;

        for (int k = 1; k <= 4; ++k)
            before = jmax (before, processor.getTraceFrame (head - back - k).in);

        if (now > before * 1.8f + 0.01f)
            return (float) back * 1000.0f / (float) EchoBoxProcessor::kTraceRate;
    }

    return -1.0f;
}

void EchoDisplay::paint (Graphics& g)
{
    const auto s = processor.readSettings();

    // Time passes for the reels and the chip whether or not anything plays.
    const auto now = Time::getMillisecondCounterHiRes();
    const auto dt = lastPaint > 0.0 ? (float) jmin (0.1, (now - lastPaint) * 0.001) : 0.0f;
    lastPaint = now;

    const auto heard = jmax (ebx::kMinTimeMs, processor.getHeardTimeMs());

    if (! s.bypass)
    {
        // The reels turn the faster the shorter the time, as the tape does.
        reelAngle += dt * MathConstants<float>::twoPi * jlimit (0.15f, 3.0f, 300.0f / heard)
                     * (1.0f + 0.25f * s.wobble * processor.getWobbleNow());
        reelAngle = std::fmod (reelAngle, MathConstants<float>::twoPi);

        if (! s.freeze)
            scan = std::fmod (scan + dt * 1000.0f / heard, 1.0f);
    }

    if (s.bypass)
        g.beginTransparencyLayer (0.35f);

    paintMachine (g, s);
    paintRepeats (g, Rectangle<float> (226.0f, 24.0f, (float) getWidth() - 246.0f, (float) getHeight() - 24.0f), s);

    if (s.bypass)
        g.endTransparencyLayer();
}

void EchoDisplay::paintMachine (Graphics& g, const ebx::Settings& s)
{
    const auto colour = characterColour (s.character);
    const auto tapeAlpha = smoothstep (0.4f, 0.75f, s.character);
    const auto chipAlpha = 1.0f - smoothstep (0.25f, 0.6f, s.character);

    // Midway down, whatever the height; the heads are buttons of the window,
    // laid on the tape.
    Graphics::ScopedSaveState state (g);
    g.addTransform (AffineTransform::translation (0.0f, ((float) getHeight() - 310.0f) * 0.5f));

    if (tapeAlpha > 0.0f)
    {
        Path tape;
        tape.startNewSubPath (31.0f, 124.0f);
        tape.lineTo (52.0f, 222.0f);
        tape.lineTo (168.0f, 222.0f);
        tape.lineTo (189.0f, 124.0f);
        g.setColour (onirique::look::tint (0xffc9404f).withAlpha (tapeAlpha));
        g.strokePath (tape, PathStrokeType (1.8f, PathStrokeType::curved, PathStrokeType::rounded));

        const auto wound = 0.5f + 0.25f * std::sin ((float) Time::getMillisecondCounterHiRes() * 0.00005f);
        drawReel (g, { 66.0f, 116.0f }, 36.0f, wound, reelAngle, colour, tapeAlpha);
        drawReel (g, { 154.0f, 116.0f }, 36.0f, 1.0f - wound, reelAngle * 0.8f, colour, tapeAlpha);
    }

    // The chip: cells of memory, written one after the other, round and round.
    if (chipAlpha > 0.0f)
    {
        constexpr int columns = 10, rows = 6;
        constexpr float cell = 15.0f;
        const auto lit = (int) (scan * columns * rows);

        for (int r = 0; r < rows; ++r)
        {
            for (int k = 0; k < columns; ++k)
            {
                const auto index = r * columns + k;
                const auto since = (lit - index + columns * rows) % (columns * rows);
                const auto strength = s.freeze ? 0.55f : jmax (0.1f, 1.0f - (float) since / 10.0f);

                g.setColour (colour.withAlpha (strength * chipAlpha * 0.85f));
                g.fillRoundedRectangle (Rectangle<float> (35.0f + (float) k * cell, 72.0f + (float) r * cell, cell, cell).reduced (1.5f), 2.0f);
            }
        }
    }

    sobre::write (g, "Heads", 110.0f, 256.0f, sobre::text (12.0f), sobre::dim);
}

void EchoDisplay::paintRepeats (Graphics& g, Rectangle<float> area, const ebx::Settings& s)
{
    const auto colour = characterColour (s.character);
    const auto body = Colour (0xff6f676a).interpolatedWith (sobre::dataMid(), smoothstep (0.15f, 0.7f, s.character));
    const auto digital = ebx::digitalAmount (s.character), analog = ebx::analogAmount (s.character);

    // A band at the top for the pitch, the times and a word at the foot, the
    // rest for the repeats.
    auto plot = area.withTrimmedBottom (50.0f);
    const auto pitched = std::abs (s.pitch) >= 1.0f;
    auto pitchBand = pitched ? plot.removeFromTop (28.0f) : Rectangle<float>();

    const auto mid = plot.getCentreY();
    const auto halfHeight = plot.getHeight() * 0.5f - 8.0f;
    const auto spanMs = jlimit (300.0f, 10000.0f, s.timeMs * 9.6f);
    const auto left = plot.getX() + 34.0f, width = plot.getWidth() - 40.0f;
    auto xOf = [=] (float ms) { return left + width * ms / spanMs; };

    // The grid: one line for each multiple of the time, the axis between
    // the two sides.
    const auto labelEvery = jmax (1, (int) std::ceil (50.0f / jmax (1.0f, xOf (s.timeMs) - xOf (0.0f))));
    const auto timesAt = plot.getBottom() + 24.0f;

    for (int k = 1; s.timeMs * (float) k <= spanMs; ++k)
    {
        const auto x = xOf (s.timeMs * (float) k);
        sobre::vline (g, x, plot.getY(), plot.getBottom(), sobre::grid);

        if (k % labelEvery == 0 && x < plot.getRight() - 18.0f)
            sobre::write (g, timeText (s.timeMs * (float) k), x, timesAt, sobre::mono (11.0f), k == 1 ? sobre::ink : sobre::dim);
    }

    sobre::hline (g, plot.getX(), plot.getRight(), mid, sobre::axis);
    sobre::write (g, "L", plot.getX(), plot.getY() + 12.0f, sobre::text (12.0f), sobre::dim, Justification::left);
    sobre::write (g, "R", plot.getX(), plot.getBottom() - 2.0f, sobre::text (12.0f), sobre::dim, Justification::left);

    // The hit itself, where it all starts.
    {
        const auto x = xOf (0.0f);
        g.setColour (Colours::white);
        g.fillRoundedRectangle (Rectangle<float> (6.0f, jmax (6.0f, 2.0f * halfHeight * heightOf (ebx::dryGain (s.mix)))).withCentre ({ x, mid }), 3.0f);
        sobre::write (g, "dry", x, timesAt, sobre::mono (11.0f), sobre::dim);
    }

    auto repeats = ebx::predictRepeats (s, s.timeMs, spanMs);

    // As loud as they are heard: the mix and the delay out move them too.
    const auto heardAt = ebx::wetGain (s.mix) * Decibels::decibelsToGain (s.delayOutDb);

    for (auto& r : repeats)
        for (auto& level : r.level)
            level *= heardAt;

    repeatsPlot = plot;
    plotLeft = left;
    plotWidth = width;
    plotSpanMs = spanMs;
    plotMid = mid;
    plotHalf = halfHeight;
    plotTimeMs = s.timeMs;
    plotHeard = heardAt;
    const auto hitAge = s.bypass ? -1.0f : lastHitAgeMs();
    const auto wobble = processor.getWobbleNow() * s.wobble;

    // The space they fall into: a haze behind each, as long as the room rings.
    if (s.space > 0.01f)
    {
        const auto tail = width * jmin (1.0f, 2200.0f / spanMs) * (0.3f + 0.7f * s.space);

        for (const auto& r : repeats)
        {
            const auto x = xOf (r.timeMs);
            const auto h = heightOf (jmax (r.level[0], r.level[1])) * halfHeight * 0.7f;

            if (h <= 0.5f)
                continue;

            ColourGradient fog (colour.withAlpha (0.16f * s.space), x, 0.0f, colour.withAlpha (0.0f), x + tail, 0.0f, false);
            g.setGradientFill (fog);
            g.fillRect (Rectangle<float> (x, mid - h, jmin (tail, plot.getRight() - x), 2.0f * h));
        }
    }

    int index = 0;

    for (const auto& r : repeats)
    {
        ++index;
        const auto baseX = xOf (r.timeMs);

        // Heard just now: the cursor has just gone past it.
        auto flash = 0.0f;

        if (hitAge >= r.timeMs)
            flash = std::exp (-(hitAge - r.timeMs) / 220.0f);

        for (int side = 0; side < 2; ++side)
        {
            const auto h = heightOf (r.level[side]) * halfHeight;

            if (h < 0.75f)
                continue;

            const auto direction = side == 0 ? -1.0f : 1.0f;
            const auto lit = colour.interpolatedWith (Colours::white, 0.6f * flash);
            const auto alpha = 0.55f + 0.45f * jmax (flash, 1.0f - (float) index / 30.0f);

            // Tape: a soft mound, the wider the further back, wavering as the tape does.
            if (analog > 0.0f)
            {
                const auto x = baseX + wobble * (float) index * 1.4f * analog;
                const auto spread = 3.0f + (5.0f + 1.6f * (float) index) * analog;

                Path mound;
                mound.startNewSubPath (x - spread * 2.2f, mid);

                for (int k = 0; k <= 24; ++k)
                {
                    const auto t = -2.2f + 4.4f * (float) k / 24.0f;
                    mound.lineTo (x + t * spread, mid + direction * h * std::exp (-t * t * 0.9f));
                }

                mound.closeSubPath();

                g.setColour (body.interpolatedWith (lit, 0.6f * flash).withAlpha (alpha * 0.7f * analog));
                g.fillPath (mound);
                g.setColour (lit.withAlpha (alpha * analog));
                g.strokePath (mound, PathStrokeType (1.4f));
            }

            // Digital: a sharp line with a dot on top, the more exact the more
            // digital, with a glow around it.
            const auto crisp = (1.0f - analog) * (1.0f - analog);

            if (crisp > 0.0f)
            {
                const auto barWidth = 2.0f + digital;
                const auto bar = side == 0 ? Rectangle<float> (baseX - barWidth * 0.5f, mid - h, barWidth, h)
                                           : Rectangle<float> (baseX - barWidth * 0.5f, mid, barWidth, h);

                g.setColour (lit.withAlpha (crisp * alpha));
                g.fillRect (bar);
            }

            // What is taken hold of to shape it.
            const Point<float> tip (baseX + wobble * (float) index * 1.4f * analog, mid + direction * h);

            if (h > 9.0f && (side == 0 || r.level[1] > r.level[0] * 1.25f))
            {
                const auto ring = Rectangle<float> (7.0f, 7.0f).withCentre (tip);
                g.setColour (sobre::ground);
                g.fillEllipse (ring);
                g.setColour (lit.withAlpha (alpha));
                g.drawEllipse (ring, 1.6f);
            }
        }
    }

    // The pitch: a stair, each repeat a step further up or down.
    if (pitched && ! repeats.empty())
    {
        const auto most = jmax (1.0f, std::abs (s.pitch) * jmin (12.0f, repeats.back().passes[0]));
        Path stair;
        bool started = false;
        float lastY = 0.0f;
        int labelled = 0;
        float lastLabelX = -100.0f;

        g.setFont (sobre::mono (11.0f));

        for (const auto& r : repeats)
        {
            const auto level = jmax (r.level[0], r.level[1]);

            if (level < 0.004f)
                break;

            const auto passes = r.level[0] >= r.level[1] ? r.passes[0] : r.passes[1];
            const auto semis = s.pitch * passes;
            const auto y = pitchBand.getCentreY() - jlimit (-1.0f, 1.0f, semis / most) * (pitchBand.getHeight() * 0.4f);
            const auto x = xOf (r.timeMs);

            if (! started)
            {
                stair.startNewSubPath (xOf (0.0f), pitchBand.getCentreY());
                started = true;
            }
            else
            {
                stair.lineTo (x, lastY);
            }

            stair.lineTo (x, y);
            lastY = y;

            // Past four octaves the repeats are out of hearing: the stair goes
            // on, the numbers stop.
            if (labelled < 10 && x - lastLabelX > 34.0f && std::abs (semis) <= 48.5f)
            {
                const auto n = roundToInt (semis);
                g.setColour (characterColour (s.character).withAlpha (0.9f));
                g.drawText ((n > 0 ? "+" : "") + String (n), Rectangle<float> (x + 3.0f, y - 13.0f, 34.0f, 12.0f),
                            Justification::centredLeft, false);
                lastLabelX = x;
                ++labelled;
            }
        }

        g.setColour (colour.withAlpha (0.8f));
        g.strokePath (stair, PathStrokeType (1.3f));
    }

    // The cursor, from the last hit.
    if (hitAge >= 0.0f && hitAge <= spanMs)
    {
        const auto x = xOf (hitAge);
        const auto fade = 1.0f - hitAge / spanMs;
        ColourGradient sweep (colour.withAlpha (0.0f), x - 40.0f, 0.0f, colour.withAlpha (0.18f * fade), x, 0.0f, false);
        g.setGradientFill (sweep);
        g.fillRect (Rectangle<float> (x - 40.0f, plot.getY(), 40.0f, plot.getHeight()));
        g.setColour (Colours::white.withAlpha (0.6f * fade));
        g.fillRect (x, plot.getY(), 1.0f, plot.getHeight());
    }

    // What is not plain to see from the marks alone.
    const auto word = ! s.pattern ? String ("Drag a repeat to shape it")
                    : s.pingPong > 0.0f ? String ("Drag up for left, down for right. Click for both sides, double-click to reset")
                                        : String ("Drag a repeat for its level, double-click to reset");
    sobre::write (g, word, plot.getCentreX(), plot.getBottom() + 47.0f, sobre::text (12.0f), sobre::dim);

    if (s.freeze)
    {
        const auto loop = s.timeMs * (float) ((ebx::headMask (s.heads) & 4) != 0 ? 3 : ((ebx::headMask (s.heads) & 2) != 0 ? 2 : 1));
        const auto x0 = xOf (0.0f), x1 = xOf (jmin (loop, spanMs));

        sobre::write (g, "Frozen", plot.getRight(), plot.getY() + 12.0f, sobre::text (12.0f), sobre::ink, Justification::right);
        g.setColour (sobre::accent());
        g.fillRect (x0, plot.getBottom() + 3.0f, x1 - x0, 2.0f);
    }
    else if (s.feedback > 1.0f && ! s.pattern)
    {
        sobre::write (g, "Self-oscillating", plot.getRight(), plot.getY() + 12.0f, sobre::text (12.0f), sobre::accent(), Justification::right);
    }
}

//==============================================================================
int EchoDisplay::stepAt (Point<float> p) const
{
    if (! repeatsPlot.contains (p) || plotTimeMs <= 0.0f)
        return -1;

    const auto ms = (p.x - plotLeft) / plotWidth * plotSpanMs;
    const auto k = roundToInt (ms / plotTimeMs) - 1;
    return k >= 0 && k < ebx::kPatternSteps ? k : -1;
}

void EchoDisplay::setParameter (const String& id, float value)
{
    if (auto* p = processor.apvts.getParameter (id))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (value));
        p->endChangeGesture();
    }
}

void EchoDisplay::mouseMove (const MouseEvent& e)
{
    setMouseCursor (stepAt (e.position) >= 0 ? MouseCursor::UpDownResizeCursor : MouseCursor::NormalCursor);
}

void EchoDisplay::mouseDown (const MouseEvent& e)
{
    dragStep = stepAt (e.position);
    dragged = false;
    justStarted = false;

    if (dragStep < 0 || processor.readSettings().pattern)
        return;

    // The first touch: the pattern starts as what was heard, each repeat on
    // the side it was loudest.
    auto s = processor.readSettings();
    const auto repeats = ebx::predictRepeats (s, s.timeMs, (float) ebx::kPatternSteps * s.timeMs + 1.0f);

    for (int k = 0; k < ebx::kPatternSteps; ++k)
    {
        const auto l = k < (int) repeats.size() ? repeats[(size_t) k].level[0] : 0.0f;
        const auto r = k < (int) repeats.size() ? repeats[(size_t) k].level[1] : 0.0f;
        setParameter ("step" + String (k + 1), 100.0f * jlimit (0.0f, 1.0f, jmax (l, r)));
        setParameter ("side" + String (k + 1), l > r * 1.25f ? 0.0f : (r > l * 1.25f ? 2.0f : 1.0f));
    }

    setParameter ("pattern", 1.0f);
    justStarted = true;     // this click only starts the pattern; it moves no side
}

void EchoDisplay::mouseDrag (const MouseEvent& e)
{
    if (dragStep < 0 || (! dragged && e.getDistanceFromDragStart() < 3))
        return;

    dragged = true;

    // As high as it is drawn, on the same scale as the drawing.
    const auto h = jlimit (0.0f, 1.0f, std::abs (e.position.y - plotMid) / plotHalf);
    const auto level = h < 0.02f ? 0.0f : Decibels::decibelsToGain ((h - 1.0f) * -kFloorDb) / jmax (1.0e-4f, plotHeard);
    setParameter ("step" + String (dragStep + 1), 100.0f * jlimit (0.0f, 1.0f, level));

    // With ping-pong, the half it is dragged into is its side: left above, right below.
    if (processor.readSettings().pingPong > 0.0f)
        setParameter ("side" + String (dragStep + 1), e.position.y < plotMid ? 0.0f : 2.0f);
}

void EchoDisplay::mouseUp (const MouseEvent&)
{
    // With ping-pong, a click without a drag puts it back on both sides.
    if (dragStep >= 0 && ! dragged && ! justStarted && processor.readSettings().pingPong > 0.0f)
        setParameter ("side" + String (dragStep + 1), 1.0f);

    dragStep = -1;
}

void EchoDisplay::mouseDoubleClick (const MouseEvent& e)
{
    if (repeatsPlot.contains (e.position))
        setParameter ("pattern", 0.0f);
}

} // namespace onirique
