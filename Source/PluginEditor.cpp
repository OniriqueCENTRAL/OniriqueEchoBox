#include "PluginEditor.h"
#include "ui/OniriqueWindowSize.h"

#include <BinaryData.h>

namespace onirique
{

using namespace theme;

namespace
{
    OniriqueLookAndFeel& sharedLookAndFeel()
    {
        static OniriqueLookAndFeel laf;
        return laf;
    }
}

EchoBoxEditor::EchoBoxEditor (EchoBoxProcessor& p)
    : AudioProcessorEditor (&p),
      processor (p),
      display (p),
      browser (p)
{
    setLookAndFeel (&sharedLookAndFeel());

    auto& state = processor.apvts;

    addAndMakeVisible (display);
    addAndMakeVisible (eq);

    // Presets.
    for (auto* b : { &previousButton, &nextButton, &saveButton, &deleteButton, &slotAButton, &slotBButton, &copyButton })
    {
        b->getProperties().set ("plain", true);
        addAndMakeVisible (*b);
    }

    previousButton.onClick = [this] { stepPreset (-1); };
    nextButton.onClick = [this] { stepPreset (1); };
    saveButton.onClick = [this] { beginSaving(); };
    deleteButton.onClick = [this] { deleteClicked(); };

    // The preset's name is what opens the browser, where one is chosen.
    presetBox.onOpen = [this] { browser.open(); };
    addAndMakeVisible (presetBox);

    browser.onClose = [this] { refreshPresets(); };
    addChildComponent (browser);

    // The name of a preset being saved is typed where its name is shown.
    // It lies over the menu and looks like it, with the text where the menu
    // had it, so that the name seems to be typed into the menu itself.
    presetNameEditor.getProperties().set ("box", true);
    presetNameEditor.setJustificationType (Justification::centredLeft);
    presetNameEditor.setBorderSize ({ 0, 13, 0, 30 });
    presetNameEditor.setEditable (true);
    presetNameEditor.onTextChange = [this]
    {
        const auto saved = processor.saveUserPreset (presetNameEditor.getText());

        if (saved.isNotEmpty())
            refreshPresets();
    };
    presetNameEditor.onEditorHide = [this] { presetNameEditor.setVisible (false); };
    addChildComponent (presetNameEditor);

    refreshPresets();

    // A and B.
    slotAButton.onClick = [this] { processor.switchToSlot (0); };
    slotBButton.onClick = [this] { processor.switchToSlot (1); };
    copyButton.onClick = [this] { processor.copyToOtherSlot(); };

    const std::pair<Knob*, const char*> knobs[] = { { &feedback, "feedback" }, { &mix, "mix" }, { &delayOut, "delayout" }, { &character, "character" },
                                                    { &tone, "tone" }, { &pitch, "pitch" }, { &wobble, "wobble" },
                                                    { &space, "space" } };

    for (const auto& [knob, id] : knobs)
    {
        knob->attach (state, id);
        addAndMakeVisible (*knob);
    }

    addAndMakeVisible (time);
    attachTime (state.getRawParameterValue ("sync")->load() > 0.5f);

    character.setEnds ("Digital", "Tape");
    character.setTicks (33);

    for (auto* b : { &syncButton, &freezeButton, &bypassButton })
    {
        b->setClickingTogglesState (true);
        addAndMakeVisible (*b);
    }

    bypassButton.getProperties().set ("star", true);

    buttonAttachments.push_back (std::make_unique<ButtonAttachment> (state, "sync", syncButton));
    buttonAttachments.push_back (std::make_unique<ButtonAttachment> (state, "freeze", freezeButton));
    buttonAttachments.push_back (std::make_unique<ButtonAttachment> (state, "bypass", bypassButton));

    // Ping-pong on or off; its amount stays on the dial. Lit only when it is
    // heard, so turning it on with the dial at 0 brings the dial all the way.
    pingButton.onClick = [this]
    {
        auto set = [this] (const char* id, float value)
        {
            auto* p = processor.apvts.getParameter (id);
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->convertTo0to1 (value));
            p->endChangeGesture();
        };

        if (processor.readSettings().pingPong > 0.0f)
        {
            set ("pingon", 0.0f);
            return;
        }

        set ("pingon", 1.0f);

        if (pingPong.getValue() <= 0.0)
            set ("pingpong", 100.0f);
    };
    addAndMakeVisible (pingButton);

    // The three heads, each switched on and off by itself; one is always on.
    headsAttachment = std::make_unique<ParameterAttachment> (*state.getParameter ("heads"), [this] (float value)
    {
        const auto mask = ebx::headMask (roundToInt (value));

        for (int k = 0; k < ebx::kNumHeads; ++k)
            headButtons[k].setToggleState ((mask & (1 << k)) != 0, dontSendNotification);
    });

    for (int k = 0; k < ebx::kNumHeads; ++k)
    {
        auto& button = headButtons[k];
        button.setButtonText (String (k + 1));
        button.getProperties().set ("head", true);
        button.onClick = [this, k]
        {
            const auto mask = ebx::headMask (roundToInt (processor.apvts.getRawParameterValue ("heads")->load())) ^ (1 << k);

            if (mask != 0)
                headsAttachment->setValueAsCompleteGesture ((float) (mask - 1));
            else
                headsAttachment->sendInitialUpdate();
        };
        addAndMakeVisible (button);
    }

    headsAttachment->sendInitialUpdate();

    sliderAttachments.push_back (std::make_unique<SliderAttachment> (state, "out", output));
    addAndMakeVisible (output);

    sliderAttachments.push_back (std::make_unique<SliderAttachment> (state, "pingpong", pingPong));
    addAndMakeVisible (pingPong);

    // What each control does, for a pointer that rests on it.
    describe ({ &eq }, "L'EQ de l'écho, comme sur ONIRIQUE VERB, avec le spectre en direct. IN : ce qui entre dans l'écho (le son sec n'est pas touché). OUT : les répétitions qui en sortent. Tire les points : les coupes en largeur ; grave, médium et aigu en largeur (fréquence) et en hauteur (gain). Double-clic sur un point : retour à zéro.");
    describe ({ &presetBox }, "Le preset chargé. Un clic ouvre le navigateur : les presets en colonnes, à filtrer par origine et par type d'écho, ou à chercher par nom.");
    describe ({ &previousButton, &nextButton }, "Le preset d'avant, le preset d'après, parmi ceux que les filtres du navigateur laissent passer.");
    describe ({ &saveButton }, "Enregistre les réglages comme un preset à toi : tape son nom, puis Entrée.");
    describe ({ &deleteButton }, "Supprime le preset affiché, si c'est l'un des tiens. Il demande une confirmation.");
    describe ({ &slotAButton, &slotBButton }, "A et B : deux réglages côte à côte, pour comparer.");
    describe ({ &copyButton }, "Copie les réglages qu'on écoute dans l'autre slot.");
    describe ({ &bypassButton }, "Bypass : l'entrée telle qu'elle est arrivée.");
    describe ({ &display }, "À gauche, la machine : une puce numérique qui devient un magnéto à bande quand le caractère tourne vers TAPE, avec ses têtes de lecture. À droite, les répétitions qu'un son va produire : une marque par écho, aussi haute qu'il revient fort, la gauche au-dessus, la droite en dessous.  Glisse une répétition vers le haut ou le bas pour régler son volume, clique dessus pour l’envoyer à gauche, des deux côtés ou à droite ; double-clic pour revenir au delay normal. Un curseur part de la dernière note jouée et allume chaque écho au moment où il sonne. En bas, ce qui vient de sortir.");

    describe ({ &time }, "Time : le temps entre le son et son premier écho (tête 1). Avec Sync, une valeur de note calée sur le tempo du morceau.");
    describe ({ &syncButton }, "Sync : cale le temps sur le tempo du DAW, en valeurs de notes (1/4, 1/8 pointée, triolets...).");
    describe ({ &feedback }, "Feedback : combien de fois l'écho revient. Au-delà de 100 %, il s'emballe et chante tout seul : la bande sature doucement, le numérique sature franchement.");
    describe ({ &mix }, "Mix : de l'entrée seule (0) aux échos seuls (100). Au milieu, les deux à plein.");
    describe ({ &delayOut }, "Delay Out : le niveau des échos seuls, de -30 à +6 dB, sans toucher au son direct. En insert, baisse-le pour doser finement la quantité de delay ; Out règle tout ce qui sort.");
    describe ({ &headButtons[0], &headButtons[1], &headButtons[2] }, "Les têtes de lecture, comme sur un écho à bande multi-têtes : la tête 1 lit au temps choisi, la 2 au double, la 3 au triple. Plusieurs à la fois donnent des rythmes ; elles se renvoient toutes dans le feedback.");
    describe ({ &freezeButton }, "Freeze : fige ce qui est sur la bande et le fait tourner en boucle, sans perte, pendant que tu joues par-dessus.");
    describe ({ &character }, "Character : le voyage du delay. Tout à gauche, un numérique pur : chaque répétition est la copie exacte du son, sans filtre, sans couleur, et le temps change net. En allant vers le milieu, les répétitions s'adoucissent à peine. Vers les trois quarts, une bande chaude qui sature doucement ; tout à droite, une bande usée, sombre, saturée, qui pleure.");
    describe ({ &tone }, "Tone : la couleur des répétitions. À gauche, de plus en plus sombres à chaque passage ; à droite, plus brillantes et plus fines.");
    describe ({ &pitch }, "Pitch : chaque répétition monte ou descend de ce nombre de demi-tons, à la façon des pitch shifters numériques des années 80 : +12 grimpe d'octave en octave, -5 tombe en cascade.");
    describe ({ &wobble }, "Wobble : l'instabilité du temps. Côté bande, le pleurage lent et le scintillement rapide d'un moteur fatigué ; côté numérique, une modulation régulière et nette, gauche et droite opposées, comme un chorus.");
    describe ({ &pingButton }, "Ping-Pong : allume ou coupe le ping-pong. Allumé, en mode motif, glisse une répétition vers le haut pour l'envoyer à gauche, vers le bas pour la droite, et clique pour la remettre des deux côtés.");
    describe ({ &pingPong }, "Ping-Pong, la dose : à 0, chaque côté a ses propres échos ; à 100, ils passent d'un côté à l'autre, gauche, droite, gauche...");
    describe ({ &space }, "Space : la réverbe dans laquelle tombent les répétitions. Côté bande, elle prend le son d'un ressort.");
    describe ({ &output }, "Out : le niveau de tout ce qui sort.");
    hoverTip.setInterceptsMouseClicks (false, false);
    hoverTip.setAlwaysOnTop (true);
    addChildComponent (hoverTip);

    // la barre « Nuit » à la place de l'ancien en-tête (ses boutons restent, cachés : la barre fait leur travail)
    addAndMakeVisible (bar);
    bar.onThemeChanged = [this] { themeSeen = -1; };
    for (auto* c : std::initializer_list<Component*> { &previousButton, &nextButton, &saveButton, &deleteButton, &presetBox, &presetNameEditor, &slotAButton, &slotBButton, &copyButton, &bypassButton })
        c->setVisible (false);

    licenseOverlay = std::make_unique<onirique::license::Overlay> ("ECHOBOX", processor.license);
    addAndMakeVisible (*licenseOverlay);
    bar.setLicenceAction ([this] { licenseOverlay->openPage(); });

    setResizable (true, true);
    setResizeLimits (980, 620, 2200, 1300);
    // taille d'ouverture : la règle commune des plugins ONIRIQUE (ui/OniriqueWindowSize.h)
    const auto opening = onirique::window::openingSize ({}, "ONIRIQUE ECHOBOX", { 1160, 720 }, { 980, 620 }, { 2200, 1300 });
    setSize (opening.x, opening.y);

    timerCallback();
    startTimerHz (30);
}

EchoBoxEditor::~EchoBoxEditor()
{
    onirique::window::rememberOnThisComputer ("ONIRIQUE ECHOBOX", getWidth(), getHeight());
    setLookAndFeel (nullptr);
}

void EchoBoxEditor::attachTime (bool shouldSync)
{
    if ((int) shouldSync == synced)
        return;

    synced = (int) shouldSync;
    time.attach (processor.apvts, shouldSync ? "division" : "time");

    time.repaint();
}

Image EchoBoxEditor::barSigil()
{
    return ImageCache::getFromMemory (BinaryData::sigil_png, BinaryData::sigil_pngSize);
}

//==============================================================================
void EchoBoxEditor::refreshPresets()
{
    // What the two arrows step through: the presets the browser is narrowed to.
    presetNames = processor.getFilteredPresets();
}

void EchoBoxEditor::stepPreset (int direction)
{
    if (presetNames.isEmpty())
        return;

    const auto count = presetNames.size();
    const auto current = presetNames.indexOf (processor.getPresetName());
    const auto next = current < 0 ? 0 : (current + direction + count) % count;

    processor.loadPreset (presetNames[next]);
}

void EchoBoxEditor::beginSaving()
{
    const auto current = processor.getPresetName();

    presetNameEditor.setText ({}, dontSendNotification);
    presetNameEditor.setVisible (true);
    presetNameEditor.showEditor();

    // The name on show is there, selected: Enter keeps it, typing replaces
    // it, Escape gives up. A stock preset's name comes back with "(user)".
    if (auto* editor = presetNameEditor.getCurrentTextEditor())
    {
        // Where the menu wrote it: the same inset, on the middle line.
        editor->setBorder ({ 0, 13, 0, 30 });
        editor->setIndents (0, 0);
        editor->setJustification (Justification::centredLeft);
        editor->setText (current, false);
        editor->selectAll();
    }
}

void EchoBoxEditor::deleteClicked()
{
    // Deleting is for good, so it takes two clicks: the first asks.
    if (deleteArmed == 0)
    {
        deleteArmed = 90;
        return;
    }

    deleteArmed = 0;
    processor.deleteUserPreset (processor.getPresetName());
    refreshPresets();
}

void EchoBoxEditor::timerCallback()
{
    // la couleur de l'interface (menu ⋯, ou changée dans un autre plugin ONIRIQUE) : tout se redessine
    if (onirique::look::changedSince (themeSeen))
    {
        // les menus, champs et boutons reprennent la nouvelle couleur tout de suite
        if (auto* lf = dynamic_cast<onirique::theme::OniriqueLookAndFeel*> (&getLookAndFeel())) { lf->applyColours(); sendLookAndFeelChange(); }
        std::function<void (juce::Component&)> all = [&all] (juce::Component& k) { k.repaint(); for (auto* ch : k.getChildren()) all (*ch); };
        all (*this);
        shownCharacter = -1.0f;
    }
    eq.tick (1.0 / 30.0);

    // What a preset, the other slot or the host may have changed under us.
    const auto name = processor.getPresetName();

    if (presetBox.getText() != name)
        presetBox.setText (name, dontSendNotification);

    if (browser.isVisible())
        browser.repaint();

    if (deleteArmed > 0)
        --deleteArmed;

    deleteButton.setEnabled (processor.isUserPreset (name));
    deleteButton.setButtonText (deleteArmed > 0 ? "SURE ?" : "DELETE");
    deleteButton.setToggleState (deleteArmed > 0, dontSendNotification);

    const auto slot = processor.getActiveSlot();

    slotAButton.setToggleState (slot == 0, dontSendNotification);
    slotBButton.setToggleState (slot == 1, dontSendNotification);
    copyButton.setButtonText (slot == 0 ? "A > B" : "B > A");

    attachTime (processor.apvts.getRawParameterValue ("sync")->load() > 0.5f);

    // The character dial wears the colour of where it stands.
    const auto c = (float) character.slider.getValue() * 0.01f;

    if (std::abs (c - shownCharacter) > 0.001f)
    {
        shownCharacter = c;
        character.setAccent (EchoDisplay::characterColour (c));
    }

    // What counts for nothing as things stand is drawn fainter: the crossing
    // of repeats that are not fed back.
    // and, while the repeats are drawn by hand, the feedback, the heads and the crossing.
    const auto drawn = processor.apvts.getRawParameterValue ("pattern")->load() > 0.5f;
    const auto pinging = processor.readSettings().pingPong > 0.0f;
    pingButton.setToggleState (pinging, dontSendNotification);
    pingPong.setAlpha (pinging && (drawn || feedback.slider.getValue() > 0.0) ? 1.0f : 0.4f);
    feedback.setAlpha (drawn ? 0.4f : 1.0f);

    for (auto& button : headButtons)
        button.setAlpha (drawn ? 0.4f : 1.0f);

    display.repaint();
    updateHoverTip();

}

void EchoBoxEditor::describe (std::initializer_list<Component*> components, const char* text)
{
    // The descriptions are written in French, accents and all.
    for (auto* c : components)
        described.push_back ({ c, String::fromUTF8 (text) });
}

void EchoBoxEditor::updateHoverTip()
{
    const auto now = Time::getMillisecondCounter();
    const auto at = getMouseXYRelative();

    // Only while the pointer is over this window with no button held.
    auto* under = Desktop::getInstance().getMainMouseSource().getComponentUnderMouse();
    const auto here = under != nullptr && (under == this || isParentOf (under))
                      && ! ModifierKeys::currentModifiers.isAnyMouseButtonDown();

    int over = -1;

    // Nothing under the browser is being pointed at.
    if (here && ! browser.isVisible())
        for (int i = 0; i < (int) described.size(); ++i)
            if (auto* c = described[(size_t) i].component; c->isShowing() && getLocalArea (c, c->getLocalBounds()).contains (at))
                over = i;

    // Leaving the control takes the description away, and starts the wait
    // for the next one.
    if (over != resting)
    {
        resting = over;
        restingAt = at;
        restingSince = now;
        hoverTip.setVisible (false);
        return;
    }

    // Once it is there it stays for as long as the pointer is on the
    // control, moving or not.
    if (resting < 0 || hoverTip.isVisible())
        return;

    // Until then, any movement starts the two seconds again.
    if (at.getDistanceFrom (restingAt) > 3)
    {
        restingAt = at;
        restingSince = now;
        return;
    }

    if (now - restingSince < 2000)
        return;

    const auto& text = described[(size_t) resting].text;

    hoverTip.text = text;
    hoverTip.setBounds (getLookAndFeel().getTooltipBounds (text, at, getLocalBounds().reduced (6)));
    hoverTip.setVisible (true);
    hoverTip.toFront (false);
    hoverTip.repaint();
}

void EchoBoxEditor::paint (Graphics& g)
{
    sobre::backdrop (g, getLocalBounds().toFloat());

    const sobre::Sheet sheet (*this, kSheetWidth, kSheetHeight);
    Graphics::ScopedSaveState state (g);
    g.addTransform (sheet.transform());

    // One rule under the screens, and one either side of the character.
    const auto dy = sheet.dy();
    sobre::hline (g, 28.0f, sheet.width - 28.0f, 378.0f + dy);
    sobre::vline (g, sheet.x (440.0f), 396.0f + dy, 694.0f + dy);
    sobre::vline (g, sheet.x (720.0f), 396.0f + dy, 694.0f + dy);
    sobre::write (g, "Output", sheet.x (1068.0f), 574.0f + dy, sobre::text (12.5f), sobre::ink);
}

void EchoBoxEditor::resized()
{
    const sobre::Sheet sheet (*this, kSheetWidth, kSheetHeight);

    // la barre en haut, la pastille de licence à sa place dans la barre
    bar.setPillWidth (licenseOverlay != nullptr ? licenseOverlay->pillWidth() : 0);
    bar.place (sheet.scale, getLocalBounds());
    if (licenseOverlay != nullptr)
        licenseOverlay->fit (getLocalBounds(), sheet.scale, bar.getPillArea(), Justification::centredRight);

    // What the window has to spare in height goes to the screens.
    const auto dy = sheet.dy();
    const auto screens = sheet.x (806.0f);
    sheet.put (display, 0.0f, 60.0f, screens, 310.0f + dy);
    sheet.put (eq, screens, 60.0f, sheet.width - screens, 310.0f + dy);

    // The heads, on the tape under the reels.
    for (int k = 0; k < ebx::kNumHeads; ++k)
        sheet.put (headButtons[k], 51.0f + 42.0f * (float) k, 272.0f + dy * 0.5f, 22.0f, 20.0f);

    time.place (sheet, sheet.x (94.0f), 486.0f + dy, 34.0f, 14.0f);
    feedback.place (sheet, sheet.x (222.0f), 486.0f + dy, 34.0f, 14.0f);
    mix.place (sheet, sheet.x (350.0f), 486.0f + dy, 34.0f, 14.0f);
    sheet.put (syncButton, sheet.x (94.0f) - 44.0f, 612.0f + dy, 88.0f, 30.0f);
    sheet.put (freezeButton, sheet.x (222.0f) - 44.0f, 612.0f + dy, 88.0f, 30.0f);
    sheet.put (pingButton, sheet.x (350.0f) - 44.0f, 612.0f + dy, 88.0f, 30.0f);
    sheet.put (pingPong, sheet.x (350.0f) - 44.0f, 650.0f + dy, 88.0f, 26.0f);

    character.place (sheet, sheet.x (580.0f), 526.0f + dy, 74.0f, 18.0f);

    tone.place (sheet, sheet.x (812.0f), 474.0f + dy, 25.0f);
    pitch.place (sheet, sheet.x (940.0f), 474.0f + dy, 25.0f);
    wobble.place (sheet, sheet.x (1068.0f), 474.0f + dy, 25.0f);
    space.place (sheet, sheet.x (812.0f), 612.0f + dy, 25.0f);
    delayOut.place (sheet, sheet.x (940.0f), 612.0f + dy, 25.0f);
    sheet.put (output, sheet.x (1068.0f) - 46.0f, 594.0f + dy, 92.0f, 32.0f);
}

} // namespace onirique
