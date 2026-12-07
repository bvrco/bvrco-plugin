#include "PluginEditor.h"

namespace bvrco
{
using namespace ui;

// ------------------------------------------------------------------------------------------------
// Settings / advanced page
// ------------------------------------------------------------------------------------------------
class SettingsPanel final : public juce::Component
{
public:
    SettingsPanel (BvrcoProcessor& p, juce::Component& owner, std::function<void()> onInit)
        : proc (p), ownerComp (owner)
    {
        auto& a = proc.getApvts();
        smooth = std::make_unique<Knob> (a, "seq_smooth", "Step Smooth");
        safe = std::make_unique<Toggle> (a, "safe", "Output Safety Limiter");
        addAndMakeVisible (*smooth); addAndMakeVisible (*safe);

        scale.addItemList ({ "75 %", "100 %", "125 %", "150 %" }, 1);
        scale.setSelectedId (2, juce::dontSendNotification);
        scale.onChange = [this]
        {
            static const float f[] = { 0.75f, 1.0f, 1.25f, 1.5f };
            const float s = f[juce::jlimit (0, 3, scale.getSelectedId() - 1)];
            if (auto* ed = dynamic_cast<juce::AudioProcessorEditor*> (&ownerComp))
                ed->setScaleFactor (s);   // host-aware scaling (VST3/AU resize the window for us)
        };
        addAndMakeVisible (scale);
        scaleLabel.setText ("Interface size", juce::dontSendNotification);
        scaleLabel.setFont (uiFont (10.5f));
        scaleLabel.setColour (juce::Label::textColourId, col::dim);
        addAndMakeVisible (scaleLabel);

        folderBtn.setButtonText ("OPEN PRESET FOLDER");
        folderBtn.onClick = [] { auto d = PresetManager::userFolder(); d.createDirectory(); d.revealToUser(); };
        addAndMakeVisible (folderBtn);

        initBtn.setButtonText ("RESET ALL (INIT)");
        initBtn.onClick = std::move (onInit);
        addAndMakeVisible (initBtn);

        info.setText ("bvrco FX  v" + juce::String (JucePlugin_VersionString)
                          + "\nMotor DSP: Filter, Glitch, Reverse, Tape Stop. Secuenciador 1-16 pasos sincronizado al transporte del DAW.\n"
                            "Los parametros de este plugin son todos automatizables desde el DAW.\n"
                            "Presets de usuario: " + PresetManager::userFolder().getFullPathName(),
                      juce::dontSendNotification);
        info.setFont (uiFont (11.5f));
        info.setColour (juce::Label::textColourId, col::dim);
        info.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (info);
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (col::panel);
        g.fillRoundedRectangle (r, 8.0f);
        g.setColour (col::line);
        g.drawRoundedRectangle (r, 8.0f, 1.0f);
        g.setColour (col::dim);
        g.setFont (uiFont (11.0f, true));
        g.drawText ("ADVANCED SETTINGS", 16, 10, 300, 16, juce::Justification::centredLeft);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (16, 12);
        r.removeFromTop (28);
        auto row = r.removeFromTop (90);
        smooth->setBounds (row.removeFromLeft (76));
        row.removeFromLeft (20);
        auto col2 = row.removeFromLeft (220);
        safe->setBounds (col2.removeFromTop (24));
        col2.removeFromTop (14);
        scaleLabel.setBounds (col2.removeFromTop (13));
        scale.setBounds (col2.removeFromTop (22).withWidth (110));
        r.removeFromTop (14);
        auto btns = r.removeFromTop (28);
        folderBtn.setBounds (btns.removeFromLeft (170));
        btns.removeFromLeft (10);
        initBtn.setBounds (btns.removeFromLeft (150));
        r.removeFromTop (16);
        info.setBounds (r.removeFromTop (100));
    }

private:
    BvrcoProcessor& proc;
    juce::Component& ownerComp;
    std::unique_ptr<Knob> smooth;
    std::unique_ptr<Toggle> safe;
    juce::ComboBox scale;
    juce::Label scaleLabel, info;
    juce::TextButton folderBtn, initBtn;
};

// ------------------------------------------------------------------------------------------------
// Editor
// ------------------------------------------------------------------------------------------------
BvrcoEditor::BvrcoEditor (BvrcoProcessor& p) : AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&lnf);
    setSize (1180, 790);

    auto& apvts = proc.getApvts();
    auto& engine = proc.getEngine();

    for (auto* b : { &prevBtn, &nextBtn, &presetBtn, &saveBtn, &importBtn, &exportBtn })
        addAndMakeVisible (*b);
    prevBtn.onClick = [this] { stepPreset (-1); };
    nextBtn.onClick = [this] { stepPreset (+1); };
    presetBtn.onClick = [this] { openPresetMenu(); };
    saveBtn.onClick = [this] { promptSavePreset(); };
    importBtn.onClick = [this] { importPreset(); };
    exportBtn.onClick = [this] { exportPreset(); };

    inKnob  = std::make_unique<Knob> (apvts, "in_gain", "In");
    outKnob = std::make_unique<Knob> (apvts, "out_gain", "Out");
    mixKnob = std::make_unique<Knob> (apvts, "mix", "Mix");
    addAndMakeVisible (*inKnob); addAndMakeVisible (*outKnob); addAndMakeVisible (*mixKnob);

    inMeter  = std::make_unique<LevelMeter> ([&engine] { return engine.getInPeak(); });
    outMeter = std::make_unique<LevelMeter> ([&engine] { return engine.getOutPeak(); });
    scope = std::make_unique<ScopeView> ([&engine] (int i) { return engine.getScopeSample (i); },
                                         [&engine] { return engine.getScopeWrite(); }, Engine::kScopeSize);
    addAndMakeVisible (*inMeter); addAndMakeVisible (*outMeter); addAndMakeVisible (*scope);

    for (auto* b : { &tabFx, &tabMod, &tabSettings })
    {
        b->setClickingTogglesState (true);
        b->setRadioGroupId (101);
        addAndMakeVisible (*b);
    }
    tabFx.onClick = [this] { showTab (0); };
    tabMod.onClick = [this] { showTab (1); };
    tabSettings.onClick = [this] { showTab (2); };

    addAndMakeVisible (fxPage);
    for (auto& layout : moduleLayouts())
    {
        modulePanels.push_back (std::make_unique<ModulePanel> (apvts, layout));
        fxPage.addAndMakeVisible (*modulePanels.back());
    }
    modPanel = std::make_unique<ModulationPanel> (apvts, engine);
    addChildComponent (*modPanel);
    settings = std::make_unique<SettingsPanel> (proc, *this, [this]
    {
        if (! allPresets.empty()) applyPreset (allPresets[0]);
    });
    addChildComponent (*settings);

    sequencer = std::make_unique<SequencerView> (apvts, engine);
    addAndMakeVisible (*sequencer);

    rebuildPresetList();
    tabFx.setToggleState (true, juce::dontSendNotification);
    showTab (0);
    startTimerHz (10);
    timerCallback();
}

BvrcoEditor::~BvrcoEditor() { setLookAndFeel (nullptr); }

void BvrcoEditor::showTab (int i)
{
    fxPage.setVisible (i == 0);
    modPanel->setVisible (i == 1);
    settings->setVisible (i == 2);
}

void BvrcoEditor::paint (juce::Graphics& g)
{
    g.fillAll (col::bg);

    // wordmark
    g.setColour (col::accent);
    g.fillRoundedRectangle (18.0f, 22.0f, 8.0f, 30.0f, 2.0f);
    g.setColour (col::text);
    g.setFont (uiFont (30.0f, true));
    g.drawText ("bvrco", 34, 14, 120, 40, juce::Justification::centredLeft);
    g.setColour (col::accent);
    g.setFont (uiFont (13.0f, true));
    g.drawText ("FX", 128, 24, 40, 16, juce::Justification::centredLeft);

    g.setColour (col::line);
    g.drawHorizontalLine (68, 16.0f, (float) getWidth() - 16.0f);
}

void BvrcoEditor::resized()
{
    auto r = getLocalBounds();
    auto top = r.removeFromTop (68).reduced (16, 10);
    top.removeFromLeft (170);

    prevBtn.setBounds (top.removeFromLeft (28).withTrimmedTop (8).withHeight (26));
    top.removeFromLeft (4);
    presetBtn.setBounds (top.removeFromLeft (250).withTrimmedTop (8).withHeight (26));
    top.removeFromLeft (4);
    nextBtn.setBounds (top.removeFromLeft (28).withTrimmedTop (8).withHeight (26));
    top.removeFromLeft (12);
    saveBtn.setBounds (top.removeFromLeft (56).withTrimmedTop (8).withHeight (26));
    top.removeFromLeft (4);
    importBtn.setBounds (top.removeFromLeft (64).withTrimmedTop (8).withHeight (26));
    top.removeFromLeft (4);
    exportBtn.setBounds (top.removeFromLeft (64).withTrimmedTop (8).withHeight (26));

    // right side: meters + scope + mix knobs
    outMeter->setBounds (top.removeFromRight (8).reduced (0, 2));
    top.removeFromRight (4);
    inMeter->setBounds (top.removeFromRight (8).reduced (0, 2));
    top.removeFromRight (10);
    mixKnob->setBounds (top.removeFromRight (56).withTrimmedTop (-4).withHeight (58));
    outKnob->setBounds (top.removeFromRight (56).withTrimmedTop (-4).withHeight (58));
    inKnob->setBounds (top.removeFromRight (56).withTrimmedTop (-4).withHeight (58));
    top.removeFromRight (10);
    scope->setBounds (top.removeFromRight (170).reduced (0, 3));

    r.removeFromTop (6);
    auto content = r.reduced (16, 0);
    auto tabs = content.removeFromTop (26);
    tabFx.setBounds (tabs.removeFromLeft (70));
    tabs.removeFromLeft (4);
    tabMod.setBounds (tabs.removeFromLeft (110));
    tabs.removeFromLeft (4);
    tabSettings.setBounds (tabs.removeFromLeft (90));
    content.removeFromTop (8);

    auto seq = content.removeFromBottom (216);
    content.removeFromBottom (10);
    sequencer->setBounds (seq);

    const auto area = content.withTrimmedBottom (0);
    fxPage.setBounds (area);
    modPanel->setBounds (area);
    settings->setBounds (area);

    const int gap = 10;
    const int w = (area.getWidth() - gap) / 2, h = (area.getHeight() - gap) / 2;
    for (size_t i = 0; i < modulePanels.size(); ++i)
        modulePanels[i]->setBounds ((int) (i % 2) * (w + gap), (int) (i / 2) * (h + gap), w, h);
}

void BvrcoEditor::timerCallback()
{
    if (proc.currentPresetName != shownName)
    {
        shownName = proc.currentPresetName;
        presetBtn.setButtonText (shownName.isEmpty() ? "Init" : shownName);
    }
}

// ------------------------------------------------------------------------------------------------
// Presets
// ------------------------------------------------------------------------------------------------
void BvrcoEditor::rebuildPresetList()
{
    allPresets.clear();
    for (auto& p : proc.getPresets().factory()) allPresets.push_back (p);
    for (auto& p : proc.getPresets().loadUserPresets()) allPresets.push_back (p);
    currentIndex = -1;
    for (int i = 0; i < (int) allPresets.size(); ++i)
        if (allPresets[(size_t) i].name == proc.currentPresetName) { currentIndex = i; break; }
}

void BvrcoEditor::applyPreset (const PresetDef& p)
{
    proc.getPresets().apply (p);
    proc.currentPresetName = p.name;
    timerCallback();
}

void BvrcoEditor::stepPreset (int delta)
{
    rebuildPresetList();
    if (allPresets.empty()) return;
    const int n = (int) allPresets.size();
    currentIndex = currentIndex < 0 ? (delta > 0 ? 0 : n - 1) : (currentIndex + delta + n) % n;
    applyPreset (allPresets[(size_t) currentIndex]);
}

void BvrcoEditor::openPresetMenu()
{
    rebuildPresetList();
    juce::PopupMenu menu;
    const int nFactory = (int) proc.getPresets().factory().size();
    for (auto& cat : presetCategories())
    {
        juce::PopupMenu sub;
        for (int i = 0; i < nFactory; ++i)
            if (allPresets[(size_t) i].category == cat)
                sub.addItem (i + 1, allPresets[(size_t) i].name, true, i == currentIndex);
        menu.addSubMenu (cat, sub);
    }
    juce::PopupMenu user;
    int count = 0;
    for (int i = nFactory; i < (int) allPresets.size(); ++i, ++count)
        user.addItem (i + 1, allPresets[(size_t) i].name, true, i == currentIndex);
    if (count == 0) user.addItem (-1, "(no user presets yet)", false, false);
    menu.addSubMenu ("User", user);

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetBtn).withMinimumWidth (presetBtn.getWidth()),
                        [this] (int id)
                        {
                            if (id >= 1 && id <= (int) allPresets.size())
                            {
                                currentIndex = id - 1;
                                applyPreset (allPresets[(size_t) currentIndex]);
                            }
                        });
}

void BvrcoEditor::promptSavePreset()
{
    auto* w = new juce::AlertWindow ("Save preset", "Name for your preset:", juce::MessageBoxIconType::NoIcon, this);
    w->addTextEditor ("name", proc.currentPresetName == "Init" ? juce::String() : proc.currentPresetName);
    w->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    juce::Component::SafePointer<BvrcoEditor> safe (this);
    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w] (int result)
    {
        if (result != 1 || safe == nullptr) return;
        const auto name = w->getTextEditorContents ("name").trim();
        if (name.isEmpty()) return;
        if (safe->proc.getPresets().saveUser (name))
        {
            safe->proc.currentPresetName = name;
            safe->rebuildPresetList();
            safe->timerCallback();
        }
    }), true);
}

void BvrcoEditor::importPreset()
{
    chooser = std::make_unique<juce::FileChooser> ("Import preset", juce::File::getSpecialLocation (juce::File::userDocumentsDirectory),
                                                   "*" + juce::String (PresetIO::extension()));
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this] (const juce::FileChooser& fc)
                          {
                              const auto f = fc.getResult();
                              if (! f.existsAsFile()) return;
                              PresetDef p;
                              if (proc.getPresets().importFrom (f, p))
                              {
                                  rebuildPresetList();
                                  applyPreset (p);
                              }
                          });
}

void BvrcoEditor::exportPreset()
{
    chooser = std::make_unique<juce::FileChooser> ("Export preset",
                                                   juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                                                       .getChildFile (juce::File::createLegalFileName (proc.currentPresetName) + PresetIO::extension()),
                                                   "*" + juce::String (PresetIO::extension()));
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
                          [this] (const juce::FileChooser& fc)
                          {
                              const auto f = fc.getResult();
                              if (f != juce::File()) proc.getPresets().exportTo (f, proc.currentPresetName);
                          });
}
} // namespace bvrco
