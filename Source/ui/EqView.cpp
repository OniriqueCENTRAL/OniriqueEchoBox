#include "EqView.h"

#include "Theme.h"

namespace onirique
{

using namespace theme;

namespace
{
    const char* const kBandNames[] { "LOW CUT", "LOW", "MID", "HIGH", "HIGH CUT" };

    // Which value of the EQ each band's frequency and gain are; -1: none.
    constexpr int kFreqOf[] { ebx::Eq::lowCut, ebx::Eq::lowFreq, ebx::Eq::midFreq, ebx::Eq::highFreq, ebx::Eq::highCut };
    constexpr int kGainOf[] { -1, ebx::Eq::lowGain, ebx::Eq::midGain, ebx::Eq::highGain, -1 };

    constexpr float kTop = 15.0f, kBottom = -27.0f;
    constexpr float kSpecTop = -18.0f, kSpecBottom = -96.0f;   // dBFS, tilted +3 dB an octave round 1 kHz

    Rectangle<float> circle (Point<float> c, float r) noexcept { return Rectangle<float> (2.0f * r, 2.0f * r).withCentre (c); }
}

EqView::EqView (EchoBoxProcessor& p) : processor (p)
{
    scope.assign ((size_t) ebx::Echo::kScope, 0.0f);
    fftData.assign ((size_t) kFftSize * 2, 0.0f);
    spectrum.assign ((size_t) kFftSize / 2, kSpecBottom);
}

ebx::Eq EqView::read (bool out) const noexcept
{
    const auto s = processor.readSettings();
    return out ? s.eqOut : s.eqIn;
}

RangedAudioParameter* EqView::freqParam (int band) const
{
    return processor.apvts.getParameter (ebx::kEqIds[editOut ? 1 : 0][kFreqOf[band]]);
}

RangedAudioParameter* EqView::gainParam (int band) const
{
    return kGainOf[band] < 0 ? nullptr : processor.apvts.getParameter (ebx::kEqIds[editOut ? 1 : 0][kGainOf[band]]);
}

Rectangle<float> EqView::plot() const noexcept
{
    return getLocalBounds().toFloat().reduced (14.0f, 10.0f).withTrimmedTop (22.0f).withTrimmedBottom (12.0f);
}

Rectangle<float> EqView::tab (bool out) const noexcept { return { out ? 54.0f : 18.0f, 9.0f, 34.0f, 18.0f }; }

float EqView::xFor (float hz) const noexcept
{
    const auto a = plot();
    return a.getX() + std::log (hz / 20.0f) / std::log (1000.0f) * a.getWidth();
}

float EqView::hzFor (float x) const noexcept
{
    const auto a = plot();
    return 20.0f * std::pow (1000.0f, jlimit (0.0f, 1.0f, (x - a.getX()) / a.getWidth()));
}

float EqView::yFor (float db) const noexcept
{
    const auto a = plot();
    return jmap (jlimit (kBottom, kTop, db), kTop, kBottom, a.getY(), a.getBottom());
}

Point<float> EqView::handle (int band) const
{
    const auto* g = gainParam (band);
    const auto db = g != nullptr ? g->convertFrom0to1 (g->getValue()) : -3.0f;
    const auto* f = freqParam (band);
    return { xFor (f->convertFrom0to1 (f->getValue())), yFor (db) };
}

int EqView::bandAt (Point<float> pos) const
{
    int best = -1;
    auto bestDistance = 1.0e9f;

    for (int b = 0; b < ebx::Eq::kBands; ++b)
        if (const auto d = handle (b).getDistanceFrom (pos); d < bestDistance)
        {
            bestDistance = d;
            best = b;
        }

    return best;
}

void EqView::tick (double seconds)
{
    // The spectrum: the last kFftSize samples through a Hann window, quick to rise, slow to fall.
    processor.getEcho().copyScope (editOut, scope.data());
    std::fill (fftData.begin(), fftData.end(), 0.0f);
    const auto offset = ebx::Echo::kScope - kFftSize;

    for (int i = 0; i < kFftSize; ++i)
        fftData[(size_t) i] = scope[(size_t) (offset + i)]
                              * (0.5f - 0.5f * std::cos (MathConstants<float>::twoPi * (float) i / (float) kFftSize));

    fft.performFrequencyOnlyForwardTransform (fftData.data(), true);
    const auto fall = (float) (40.0 * seconds);
    auto alive = false;

    for (int k = 1; k < kFftSize / 2; ++k)
    {
        const auto db = Decibels::gainToDecibels (fftData[(size_t) k] * 4.0f / (float) kFftSize, -140.0f);
        auto& s = spectrum[(size_t) k];
        s = db > s ? s + 0.6f * (db - s) : jmax (db, s - fall);
        alive |= s > kSpecBottom - 6.0f;
    }

    std::vector<float> now;

    for (auto out : { false, true })
        for (auto v : read (out).v)
            now.push_back (v);

    if (now != seen || alive || spectrumAlive)
    {
        seen = std::move (now);
        repaint();
    }

    spectrumAlive = alive;
}

void EqView::paint (Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat().reduced (0.5f);

    g.setColour (deep);
    g.fillRoundedRectangle (bounds, 10.0f);
    g.setColour (line);
    g.drawRoundedRectangle (bounds, 10.0f, 1.0f);

    const auto a = plot();
    g.setFont (monoFont (9.0f));

    for (auto f : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f })
    {
        g.setColour (bone.withAlpha (f == 100.0f || f == 1000.0f || f == 10000.0f ? 0.08f : 0.04f));
        g.drawVerticalLine ((int) xFor (f), a.getY(), a.getBottom());
        g.setColour (haze.withAlpha (0.7f));
        g.drawText (f >= 1000.0f ? String ((int) (f / 1000.0f)) + "k" : String ((int) f),
                    Rectangle<float> (xFor (f) - 15.0f, a.getBottom() + 1.0f, 30.0f, 11.0f), Justification::centred, false);
    }

    for (auto db : { 12.0f, -12.0f, -24.0f })
    {
        g.setColour (bone.withAlpha (0.04f));
        g.drawHorizontalLine ((int) yFor (db), a.getX(), a.getRight());
    }

    g.setColour (bone.withAlpha (0.12f));
    g.drawHorizontalLine ((int) yFor (0.0f), a.getX(), a.getRight());

    // The live spectrum, behind the curves.
    {
        const auto fs = processor.getEcho().getSampleRate();
        Path spec;

        for (auto x = a.getX(); x <= a.getRight() + 0.5f; x += 2.0f)
        {
            const auto hz = hzFor (x), bin = (float) (hz / fs * kFftSize);
            const auto i = jlimit (1, kFftSize / 2 - 2, (int) bin);
            const auto f = jlimit (0.0f, 1.0f, bin - (float) i);
            auto db = spectrum[(size_t) i] + f * (spectrum[(size_t) i + 1] - spectrum[(size_t) i]);
            db += 3.0f * std::log2 (hz / 1000.0f);
            const auto y = jmap (jlimit (kSpecBottom, kSpecTop, db), kSpecTop, kSpecBottom, a.getY(), a.getBottom());

            if (spec.isEmpty())
                spec.startNewSubPath (x, a.getBottom());

            spec.lineTo (x, y);
        }

        spec.lineTo (a.getRight(), a.getBottom());
        spec.closeSubPath();
        g.setGradientFill (ColourGradient (bone.withAlpha (0.14f), 0.0f, a.getY(), bone.withAlpha (0.02f), 0.0f, a.getBottom(), false));
        g.fillPath (spec);
    }

    // The two curves: the one being set lit, the other faint.
    const auto fs = 48000.0;

    auto curveFor = [&] (bool out, Path& curve, Path& fill)
    {
        BiquadCoeffs c[ebx::Eq::kBands];
        bool on[ebx::Eq::kBands];
        read (out).design (fs, c, on);

        for (auto x = a.getX(); x <= a.getRight(); x += 2.0f)
        {
            const double f = hzFor (x);
            double mag = 1.0;

            for (int k = 0; k < ebx::Eq::kBands; ++k)
                if (on[k])
                    mag *= std::abs (c[k].response (fs, f));

            const auto y = yFor ((float) (20.0 * std::log10 (mag + 1.0e-9)));

            if (curve.isEmpty())
            {
                curve.startNewSubPath (x, y);
                fill.startNewSubPath (x, a.getBottom());
            }

            curve.lineTo (x, y);
            fill.lineTo (x, y);
        }

        fill.lineTo (a.getRight(), a.getBottom());
        fill.closeSubPath();
    };

    {
        Path other, unused;
        curveFor (! editOut, other, unused);
        g.setColour (bone.withAlpha (0.28f));
        g.strokePath (other, PathStrokeType (1.0f));
    }

    Path curve, fill;
    curveFor (editOut, curve, fill);
    g.setGradientFill (ColourGradient (ember.withAlpha (0.22f), 0.0f, a.getY(), ember.withAlpha (0.0f), 0.0f, a.getBottom(), false));
    g.fillPath (fill);
    g.setColour (ember.withAlpha (0.25f));
    g.strokePath (curve, PathStrokeType (4.0f));
    g.setColour (emberLit);
    g.strokePath (curve, PathStrokeType (1.5f));

    for (int band = 0; band < ebx::Eq::kBands; ++band)
    {
        const auto pt = handle (band);
        const auto hot = band == grabbed || band == hover;
        const auto r = hot ? 6.0f : 4.5f;

        if (hot)
        {
            g.setColour (ember.withAlpha (0.25f));
            g.fillEllipse (circle (pt, r * 2.0f));
        }

        g.setColour (night);
        g.fillEllipse (circle (pt, r));
        g.setColour (gainParam (band) != nullptr ? emberLit : bone);
        g.drawEllipse (circle (pt, r), 1.5f);
    }

    // IN / OUT, then the band being touched or what the chosen EQ is for.
    for (auto out : { false, true })
    {
        const auto t = tab (out);
        const auto selected = out == editOut;
        g.setFont (capsFont (10.5f));
        g.setColour (selected ? emberLit : haze.withAlpha (0.6f));
        g.drawText (out ? "OUT" : "IN", t, Justification::centred, false);

        if (selected)
            g.fillRect (t.getCentreX() - 8.0f, t.getBottom() - 1.0f, 16.0f, 1.5f);
    }

    g.setFont (monoFont (10.0f));
    const auto shown = grabbed >= 0 ? grabbed : hover;
    const auto info = Rectangle<float> (98.0f, 9.0f, bounds.getWidth() - 112.0f, 18.0f);

    if (shown >= 0)
    {
        auto text = String (kBandNames[shown]) + "  " + freqParam (shown)->getCurrentValueAsText();

        if (auto* gp = gainParam (shown))
            text << "  " << gp->getCurrentValueAsText();

        g.setColour (bone);
        g.drawText (text, info, Justification::centredRight, false);
    }
    else
    {
        g.setColour (haze);
        g.setFont (capsFont (9.0f));
        g.drawText (editOut ? "EQ  -  THE REPEATS" : "EQ  -  INTO THE ECHO", info, Justification::centredRight, false);
    }
}

void EqView::mouseMove (const MouseEvent& e)
{
    const auto h = onTab (e.position) ? -1 : bandAt (e.position);

    if (h != hover)
    {
        hover = h;
        repaint();
    }
}

void EqView::mouseExit (const MouseEvent&)
{
    hover = -1;
    repaint();
}

void EqView::mouseDown (const MouseEvent& e)
{
    for (auto out : { false, true })
        if (tab (out).contains (e.position))
        {
            if (editOut != out)
                std::fill (spectrum.begin(), spectrum.end(), kSpecBottom);

            editOut = out;
            grabbed = -1;
            repaint();
            return;
        }

    grabbed = bandAt (e.position);
    freqParam (grabbed)->beginChangeGesture();

    if (auto* gp = gainParam (grabbed))
        gp->beginChangeGesture();

    mouseDrag (e);
}

void EqView::mouseDrag (const MouseEvent& e)
{
    if (grabbed < 0)
        return;

    auto set = [] (RangedAudioParameter* p, float v)
    {
        p->setValueNotifyingHost (p->convertTo0to1 (p->getNormalisableRange().snapToLegalValue (v)));
    };

    set (freqParam (grabbed), hzFor (e.position.x));

    if (auto* gp = gainParam (grabbed))
        set (gp, jmap (e.position.y, plot().getY(), plot().getBottom(), kTop, kBottom));

    repaint();
}

void EqView::mouseUp (const MouseEvent&)
{
    if (grabbed >= 0)
    {
        freqParam (grabbed)->endChangeGesture();

        if (auto* gp = gainParam (grabbed))
            gp->endChangeGesture();
    }

    grabbed = -1;
    repaint();
}

void EqView::mouseDoubleClick (const MouseEvent& e)
{
    if (onTab (e.position))
        return;

    const auto band = bandAt (e.position);

    // Low, mid and high back to 0 dB; a cut back to open.
    auto* p = gainParam (band) != nullptr ? gainParam (band) : freqParam (band);
    p->beginChangeGesture();
    p->setValueNotifyingHost (p->getDefaultValue());
    p->endChangeGesture();
}

} // namespace onirique
