// Onirique EchoBox — editor
#pragma once
#include "ui/OniriqueBar.h"   // la barre « Nuit » de VOCALBOX

#include <juce_audio_processors/juce_audio_processors.h>
#include "../License/OniriqueThemeButton.h"
#include "ui/OniriqueDA.h"

#include "License/LicenseOverlay.h"
#include "PluginProcessor.h"
#include "ui/Controls.h"
#include "ui/EchoDisplay.h"
#include "ui/EqView.h"
#include "ui/PresetBrowser.h"
#include "ui/Theme.h"

namespace onirique
{

/** Three zones, each with one job: the header is which settings are loaded,
    the screen shows what they do, and under it the three families of
    controls: the echo itself, its character from digital to tape, and the
    colour of the repeats. */
class EchoBoxEditor final : public AudioProcessorEditor,
                            private Timer
{
public:
    explicit EchoBoxEditor (EchoBoxProcessor&);
    ~EchoBoxEditor() override;

    void paint (Graphics&) override;
    void resized() override;

    /** Turns the preset's name into the field its new name is typed in. */
    void beginSaving();

    /** Opens the preset browser, as a click on the preset's name does. */
    void showBrowser() { browser.open(); }
    void closeBrowser (bool keepPreset) { browser.close (keepPreset); }
    bool isBrowserOpen() const { return browser.isVisible(); }

    /** What is clicked to open it. */
    Component& getPresetField() noexcept { return presetBox; }

private:
    using ButtonAttachment = AudioProcessorValueTreeState::ButtonAttachment;
    using SliderAttachment = AudioProcessorValueTreeState::SliderAttachment;

    void timerCallback() override;

    /** Fills the preset menu from what is built in and what is on disk. */
    void refreshPresets();
    void stepPreset (int direction);
    void deleteClicked();

    /** The time dial follows the time in ms, or the note value when synced. */
    void attachTime (bool synced);

    /** The name of the preset, drawn as a menu is; but what it opens is the
        browser, not a list of its own. */
    struct PresetField final : ComboBox
    {
        void showPopup() override
        {
            // A menu counts as open from the click until it is hidden, and
            // takes no other click meanwhile: there being no menu, it is
            // hidden at once.
            hidePopup();

            if (onOpen != nullptr)
                onOpen();
        }

        std::function<void()> onOpen;
    };

    EchoBoxProcessor& processor;


    // la barre « Nuit » (presets, IN, A/B, copier/coller, menu ⋯ avec la couleur de l'interface), à la place de l'en-tête

    static constexpr int kBarUnits = 1160;
    static constexpr float kSheetWidth = 1160.0f, kSheetHeight = 720.0f;   // la fenêtre à 100 %

    static Image barSigil();

    onirique::nuit::Bar bar { processor.presets, processor.apvts, "ECHOBOX", barSigil(), kBarUnits, 1160 };


    EchoDisplay display;
    EqView eq { processor };    // IN and OUT, beside the screen

    // The header: presets, the two slots, and bypass.
    TextButton previousButton { "<" }, nextButton { ">" }, saveButton { "SAVE" }, deleteButton { "DELETE" };
    PresetField presetBox;
    PresetBrowser browser;
    Label presetNameEditor;
    StringArray presetNames;
    int deleteArmed = 0;    // ticks left in which a second click deletes

    TextButton slotAButton { "A" }, slotBButton { "B" }, copyButton;
    TextButton bypassButton { "BYPASS" };

    // The echo: how far apart, how many times, how much of it; on which
    // heads, on the beat or not, and held for good.
    Knob time { "Time" }, feedback { "Feedback" }, mix { "Mix" }, delayOut { "Delay out" };
    TextButton syncButton { "Sync" }, freezeButton { "Freeze" }, pingButton { "Ping-pong" };
    TextButton headButtons[ebx::kNumHeads];
    std::unique_ptr<ParameterAttachment> headsAttachment;
    int synced = -1;

    // The character, from digital to tape.
    Knob character { "Character" };
    float shownCharacter = -1.0f;

    // The colour of the repeats.
    Knob tone { "Tone" }, pitch { "Pitch" }, wobble { "Wobble" }, space { "Space" };
    ValueField pingPong { "Amount" };     // how much of the ping-pong, under its button

    // The foot.
    ValueField output { "Output" };

    std::vector<std::unique_ptr<ButtonAttachment>> buttonAttachments;
    std::vector<std::unique_ptr<SliderAttachment>> sliderAttachments;


    //==============================================================================
    /** The description of whatever the pointer is resting on.

        Shown only once the pointer has been still on a control for two full
        seconds. From then on it stays for as long as the pointer is on that
        control, moving or not, and goes when it leaves. */
    struct HoverTip final : Component
    {
        void paint (Graphics& g) override
        {
            getLookAndFeel().drawTooltip (g, text, getWidth(), getHeight());
        }

        String text;
    };

    struct Described
    {
        Component* component;
        String text;
    };

    void describe (std::initializer_list<Component*>, const char* text);
    void updateHoverTip();

    std::vector<Described> described;
    HoverTip hoverTip;
    int resting = -1;           // which of the described, or none
    Point<int> restingAt;
    uint32 restingSince = 0;

    /** The licence badge and its activation page. Declared last and added
        last: it lies over everything else. */
    std::unique_ptr<onirique::license::Overlay> licenseOverlay;

    onirique::look::ThemeButton themeButton;   // ⋯ : la couleur de l'interface

    int themeSeen = -1;


    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (EchoBoxEditor)
};

} // namespace onirique
