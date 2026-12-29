#include "EqView.h"

#include "Theme.h"

namespace onirique
{

using namespace theme;

namespace
{
    const char* const kBandNames[] { "Low cut", "Low", "Mid", "High", "High cut" };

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
    return getLocalBounds().toFloat().withTrimmedLeft (22.0f).withTrimmedRight (32.0f).withTrimmedTop (52.0f).withTrimmedBottom (66.0f);
}

Rectangle<float> EqView::tab (bool out) const noexcept
{
    return { plot().getRight() - (out ? 52.0f : 104.0f), 18.0f, 52.0f, 26.0f };
}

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
    const auto a = plot();

    for (auto f : { 100.0f, 1000.0f, 10000.0f })
    {
        sobre::vline (g, xFor (f), a.getY(), a.getBottom(), sobre::grid);
        sobre::write (g, f >= 1000.0f ? String ((int) (f / 1000.0f)) + "k" : String ((int) f), xFor (f), a.getBottom() + 24.0f,
                      sobre::mono (11.0f), sobre::dim);
    }

    sobre::hline (g, a.getX(), a.getRight(), yFor (0.0f), sobre::axis);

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
        g.setGradientFill (ColourGradient (Colour (0xffd9d2d4).withAlpha (0.16f), 0.0f, a.getY(), Colour (0xffd9d2d4).withAlpha (0.02f), 0.0f, a.getBottom(), false));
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
    g.setGradientFill (ColourGradient (sobre::data().withAlpha (0.30f), 0.0f, a.getY(), sobre::data().withAlpha (0.03f), 0.0f, a.getBottom(), false));
    g.fillPath (fill);
    g.setColour (Colours::white);
    g.strokePath (curve, PathStrokeType (2.2f, PathStrokeType::curved, PathStrokeType::rounded));

    for (int band = 0; band < ebx::Eq::kBands; ++band)
    {
        const auto pt = handle (band);
        const auto hot = band == grabbed || band == hover;
        const auto r = hot ? 7.0f : 5.5f;

        g.setColour (hot ? sobre::accent() : sobre::ground);
        g.fillEllipse (circle (pt, r));
        g.setColour (Colours::white);
        g.drawEllipse (circle (pt, r), 2.0f);
    }

    // In or out, then the band being touched or what the chosen EQ is for.
    sobre::box (g, tab (false).getUnion (tab (true)));

    for (auto out : { false, true })
    {
        if (out == editOut)
            sobre::litBox (g, tab (out).reduced (2.0f), 6.0f);

        g.setFont (sobre::text (12.0f));
        g.setColour (out == editOut ? Colours::white : sobre::dim);
        g.drawText (out ? "Out" : "In", tab (out), Justification::centred, false);
    }

    const auto shown = grabbed >= 0 ? grabbed : hover;

    if (shown >= 0)
    {
        auto text = String (kBandNames[shown]) + "  " + freqParam (shown)->getCurrentValueAsText();

        if (auto* gp = gainParam (shown))
            text << "  " << gp->getCurrentValueAsText();

        sobre::write (g, text, a.getX(), 38.0f, sobre::mono (11.5f), sobre::ink, Justification::left);
    }
    else
    {
        sobre::write (g, editOut ? "EQ on repeats" : "EQ into the echo", a.getX(), 38.0f, sobre::text (13.0f), sobre::ink, Justification::left);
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
