// Onirique EchoBox — the EQ, IN and OUT, as on ONIRIQUE VERB
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

#include "../PluginProcessor.h"

namespace onirique
{

/** The EQ of the echo, with its spectrum live: IN shapes what goes onto the
    tape (the dry sound is not touched), OUT the repeats that come off it.
    The points are dragged: the cuts sideways, low, mid and high sideways
    (frequency) and up and down (gain). A double click puts one back. */
class EqView final : public Component
{
public:
    explicit EqView (EchoBoxProcessor&);

    void paint (Graphics&) override;
    void mouseMove (const MouseEvent&) override;
    void mouseExit (const MouseEvent&) override;
    void mouseDown (const MouseEvent&) override;
    void mouseDrag (const MouseEvent&) override;
    void mouseUp (const MouseEvent&) override;
    void mouseDoubleClick (const MouseEvent&) override;

    /** Called by the editor's timer: the spectrum moves on, and the curve
        follows what the host or a preset changed. */
    void tick (double seconds);

private:
    static constexpr int kFftOrder = 11, kFftSize = 1 << kFftOrder;

    ebx::Eq read (bool out) const noexcept;
    RangedAudioParameter* freqParam (int band) const;
    RangedAudioParameter* gainParam (int band) const;   // nullptr for the cuts
    Rectangle<float> plot() const noexcept;
    Rectangle<float> tab (bool out) const noexcept;
    float xFor (float hz) const noexcept;
    float hzFor (float x) const noexcept;
    float yFor (float db) const noexcept;
    Point<float> handle (int band) const;
    int bandAt (Point<float>) const;
    bool onTab (Point<float> p) const noexcept { return tab (false).contains (p) || tab (true).contains (p); }

    EchoBoxProcessor& processor;
    bool editOut = true;
    int grabbed = -1, hover = -1;
    std::vector<float> seen;
    dsp::FFT fft { kFftOrder };
    std::vector<float> scope, fftData, spectrum;   // spectrum: each bin's level, smoothed, in dB
    bool spectrumAlive = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (EqView)
};

} // namespace onirique
