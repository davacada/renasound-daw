#include "../Devices.h"
#include "DeviceWindow.h"
#include "../RecordedInstruments.h"
#include "../FactoryPresets.h"
#include "../SynthFx.h"
#include "../MultiSampler.h"
#include "../Drums.h"

namespace rs
{

static void showLoadError (const juce::String& what, const juce::String& error)
{
    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Couldn't load " + what,
                                            error.isNotEmpty() ? error : juce::String ("The plugin failed to open."));
}

// Groups plugins by manufacturer into a menu.
static void addPluginsToMenu (juce::PopupMenu& menu, const juce::Array<juce::PluginDescription>& plugins,
                              std::function<void (const juce::PluginDescription&)> chosen)
{
    std::map<juce::String, juce::PopupMenu> byMaker;
    for (auto& d : plugins)
    {
        const auto maker = d.manufacturerName.isNotEmpty() ? d.manufacturerName : juce::String ("Other");
        byMaker[maker].addItem (d.name + "  (" + d.pluginFormatName + ")", [d, chosen] { chosen (d); });
    }
    for (auto& [maker, sub] : byMaker)
        menu.addSubMenu (maker, sub);
}


// =============================================================================
//  Search: every choice in an instrument / effect menu as one filterable list
// =============================================================================
namespace
{
struct PickEntry
{
    juce::String name, where, key;
    std::function<void()> action;
    bool ticked = false;
};

juce::String plainText (juce::String s)
{
    s = s.toLowerCase();
    const char* from[] = { "á","à","â","ä","ã","å","é","è","ê","ë","í","ì","î","ï","ó","ò","ô","ö","õ","ú","ù","û","ü","ñ","ç","č","š","ž","ć","đ" };
    const char* to[]   = { "a","a","a","a","a","a","e","e","e","e","i","i","i","i","o","o","o","o","o","u","u","u","u","n","c","c","s","z","c","d" };
    for (size_t i = 0; i < std::size (from); ++i) s = s.replace (juce::CharPointer_UTF8 (from[i]), to[i]);
    return s;
}

juce::String niceHeading (const juce::String& h)
{
    // "RENASOUND DRUMS" reads better as "Renasound Drums" in the list
    juce::StringArray w; w.addTokens (h, " ", "");
    for (auto& x : w) if (x.length() > 1 && x == x.toUpperCase()) x = x.substring (0, 1) + x.substring (1).toLowerCase();
    return w.joinIntoString (" ").replace ("Renasynth", "RENASYNTH").replace ("Renasound", "RENASOUND");
}

void collectEntries (const juce::PopupMenu& m, const juce::String& where, std::vector<PickEntry>& out)
{
    juce::String section = where;
    for (juce::PopupMenu::MenuItemIterator it (m); it.next();)
    {
        auto& item = it.getItem();
        if (item.isSectionHeader) { section = niceHeading (item.text); continue; }
        if (item.isSeparator) continue;
        if (item.subMenu != nullptr)
        {
            collectEntries (*item.subMenu, section.isEmpty() ? item.text : section + "  >  " + item.text, out);
            continue;
        }
        if (! item.isEnabled || item.action == nullptr || item.text.endsWith ("...") || item.text.startsWith ("Open ")) continue;
        PickEntry e { item.text, section, {}, item.action, item.isTicked };
        // built-in effects and instruments: their descriptions count too ("stutter" finds Glitch)
        juce::String extra;
        for (auto* list : { &getBuiltinFxList(), &getBuiltinInstrumentList() })
            for (auto& info : *list)
                if (info.name == item.text || where.endsWith ("> " + info.name)) extra << " " << info.description;
        e.key = plainText (e.name + " " + e.where + extra);
        out.push_back (std::move (e));
    }
}

class SearchPicker : public juce::Component, private juce::ListBoxModel
{
public:
    SearchPicker (std::vector<PickEntry> all, const juce::String& hint) : entries (std::move (all))
    {
        field.setTextToShowWhenEmpty (hint, theme::textDim);
        field.setFont (theme::font (15.0f));
        field.setColour (juce::TextEditor::backgroundColourId, theme::panelHi);
        field.setColour (juce::TextEditor::outlineColourId, theme::grid);
        field.setColour (juce::TextEditor::focusedOutlineColourId, theme::accent);
        field.setIndents (30, 7);
        field.onTextChange = [this] { filter(); };
        field.onReturnKey = [this] { choose (list.getSelectedRow()); };
        field.onEscapeKey = [this] { close(); };
        field.keys = [this] (const juce::KeyPress& k)
        {
            if (k == juce::KeyPress::returnKey) { choose (list.getSelectedRow()); return true; }
            if (k == juce::KeyPress::escapeKey) { close(); return true; }
            const int n = (int) shown.size();
            if (n == 0) return false;
            int row = list.getSelectedRow();
            if (k == juce::KeyPress::downKey)     row = juce::jmin (n - 1, row + 1);
            else if (k == juce::KeyPress::upKey)  row = juce::jmax (0, row - 1);
            else if (k == juce::KeyPress::pageDownKey) row = juce::jmin (n - 1, row + 10);
            else if (k == juce::KeyPress::pageUpKey)   row = juce::jmax (0, row - 10);
            else return false;
            list.selectRow (row);
            return true;
        };
        addAndMakeVisible (field);

        list.setModel (this);
        list.setRowHeight (38);
        list.setColour (juce::ListBox::backgroundColourId, theme::panel);
        addAndMakeVisible (list);
        filter();
        setSize (440, 480);
    }

    void visibilityChanged() override { if (isShowing()) field.grabKeyboardFocus(); }
    void parentHierarchyChanged() override { juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<SearchPicker> (this)] { if (sp) sp->field.grabKeyboardFocus(); }); }

    void paint (juce::Graphics& g) override { g.fillAll (theme::panel); }

    void paintOverChildren (juce::Graphics& g) override
    {
        // magnifier in the field
        auto r = field.getBounds().toFloat().removeFromLeft (30).withSizeKeepingCentre (14, 14).translated (2, 0);
        g.setColour (theme::textDim);
        g.drawEllipse (r.withSize (10, 10).translated (0, 0), 1.6f);
        g.drawLine (r.getX() + 8.5f, r.getY() + 8.5f, r.getRight(), r.getBottom(), 1.8f);
        if (shown.empty())
        {
            g.setFont (theme::font (13.5f));
            g.drawText ("Nothing matches \"" + field.getText() + "\"", list.getBounds().withHeight (60), juce::Justification::centred);
            g.setFont (theme::font (12.0f));
            g.drawText ("Try fewer letters, or a type like \"pad\", \"bass\", \"reverb\"", list.getBounds().withHeight (60).translated (0, 22), juce::Justification::centred);
        }
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (10);
        field.setBounds (r.removeFromTop (34));
        r.removeFromTop (8);
        list.setBounds (r);
    }

private:
    struct Field : juce::TextEditor
    {
        std::function<bool (const juce::KeyPress&)> keys;
        bool keyPressed (const juce::KeyPress& k) override { return (keys && keys (k)) || juce::TextEditor::keyPressed (k); }
    };

    void filter()
    {
        juce::StringArray words;
        words.addTokens (plainText (field.getText().trim()), " ", "");
        words.removeEmptyStrings();
        shown.clear();
        std::vector<std::pair<int, int>> scored;   // (rank, index)
        for (int i = 0; i < (int) entries.size(); ++i)
        {
            const auto& e = entries[(size_t) i];
            bool all = true;
            for (auto& w : words) all = all && e.key.contains (w);
            if (! all) continue;
            int rank = 3;
            if (! words.isEmpty())
            {
                const auto nm = plainText (e.name);
                const auto q = words.joinIntoString (" ");
                if (nm.startsWith (q)) rank = 0;
                else if (nm.contains (" " + words[0]) || nm.contains ("(" + words[0])) rank = 1;
                else if (nm.contains (words[0])) rank = 2;
            }
            scored.push_back ({ rank, i });
        }
        std::stable_sort (scored.begin(), scored.end(), [] (auto& a, auto& b) { return a.first < b.first; });
        for (auto& s : scored) shown.push_back (s.second);
        list.updateContent();
        list.selectRow (shown.empty() ? -1 : 0);
        list.scrollToEnsureRowIsOnscreen (0);
        repaint();
    }

    int getNumRows() override { return (int) shown.size(); }

    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
    {
        if (row < 0 || row >= (int) shown.size()) return;
        const auto& e = entries[(size_t) shown[(size_t) row]];
        if (selected) { g.setColour (theme::accent.withAlpha (0.22f)); g.fillRoundedRectangle (2.0f, 1.0f, (float) w - 4, (float) h - 2, 4.0f); }
        int x = 12;
        if (e.ticked)
        {
            g.setColour (theme::accent);
            juce::Path tick; tick.startNewSubPath (12, h * 0.5f); tick.lineTo (16, h * 0.5f + 4); tick.lineTo (23, h * 0.5f - 5);
            g.strokePath (tick, juce::PathStrokeType (2.0f));
            x = 30;
        }
        g.setColour (theme::text);
        g.setFont (theme::font (14.5f));
        g.drawText (e.name, x, 3, w - x - 8, h / 2, juce::Justification::bottomLeft, true);
        g.setColour (theme::textDim);
        g.setFont (theme::font (11.5f));
        g.drawText (e.where, x, h / 2 + 1, w - x - 8, h / 2 - 4, juce::Justification::topLeft, true);
    }

    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override { choose (row); }
    void listBoxItemClicked (int row, const juce::MouseEvent& m) override { if (! m.mods.isPopupMenu()) choose (row); }

    void choose (int row)
    {
        if (row < 0 || row >= (int) shown.size()) return;
        auto action = entries[(size_t) shown[(size_t) row]].action;
        close();
        if (action) juce::MessageManager::callAsync (action);
    }

    void close()
    {
        if (auto* box = findParentComponentOfClass<juce::CallOutBox>()) box->dismiss();
    }

    std::vector<PickEntry> entries;
    std::vector<int> shown;
    Field field;
    juce::ListBox list;
};

// Puts "Search..." at the top of the menu; it opens the whole menu as a searchable list.
juce::PopupMenu withSearch (const juce::PopupMenu& body, const juce::String& label, const juce::String& hint, juce::Component* target)
{
    std::vector<PickEntry> entries;
    collectEntries (body, {}, entries);
    juce::Component::SafePointer<juce::Component> safeTarget (target);
    juce::PopupMenu menu;
    menu.addItem (label, [entries, hint, safeTarget]
    {
        auto picker = std::make_unique<SearchPicker> (entries, hint);
        juce::Rectangle<int> area;
        if (safeTarget != nullptr && safeTarget->isShowing()) area = safeTarget->getScreenBounds();
        else if (auto* w = juce::TopLevelWindow::getActiveTopLevelWindow()) area = w->getScreenBounds().withSizeKeepingCentre (2, 2);
        juce::CallOutBox::launchAsynchronously (std::move (picker), area, nullptr);
    });
    menu.addSeparator();
    for (juce::PopupMenu::MenuItemIterator it (body); it.next();)
        menu.addItem (juce::PopupMenu::Item (it.getItem()));
    return menu;
}
} // namespace

void devicemenus::showAddEffectMenu (AppContext& ctx, int trackId, juce::Component* target, std::function<void (FxPtr)> added)
{
    auto add = [&ctx, trackId, added] (const juce::String& type, const juce::PluginDescription* d, const juce::String& name)
    {
        juce::String error;
        auto slot = ctx.engine.createFx (type, d, error);
        if (slot == nullptr) { showLoadError (name, error); return; }
        ctx.project.beginEdit();
        ctx.project.addFx (trackId, slot);
        if (added) added (slot);
    };

    juce::PopupMenu menu;
    menu.addSectionHeader ("RENASOUND EFFECTS");
    juce::StringArray cats;
    for (auto& fx : getBuiltinFxList()) cats.addIfNotAlreadyThere (fx.category);
    for (auto& cat : cats)
    {
        juce::PopupMenu sub;
        for (auto& fx : getBuiltinFxList())
            if (fx.category == cat)
                sub.addItem (fx.name, [add, fx] { add ("builtin:" + fx.id, nullptr, fx.name); });
        menu.addSubMenu (cat, sub);
    }

    menu.addSectionHeader ("PLUGINS");
    const auto plugins = ctx.engine.pluginHost.getEffects();
    if (plugins.isEmpty())
        menu.addItem ("No plugins found yet", false, false, [] {});
    else
        addPluginsToMenu (menu, plugins, [add] (const juce::PluginDescription& d) { add ("plugin", &d, d.name); });
    menu.addSeparator();
    menu.addItem ("Scan for plugins...", [&ctx] { if (ctx.openPluginManager) ctx.openPluginManager(); });

    withSearch (menu, "Search effects...", "Search effects and plugins", target)
        .showMenuAsync (juce::PopupMenu::Options().withTargetComponent (target));
}

void devicemenus::chooseSynthSound (AppContext& ctx, int trackId, int patchIndex)
{
    auto track = ctx.project.findTrack (trackId);
    if (track == nullptr || track->type != Track::Type::Instrument) return;
    ctx.project.beginEdit();
    if (track->instrument != nullptr && track->instrument->type == "builtin:synth")
    {
        loadSynthPatch (track->instrument->processor.get(), patchIndex);
        ctx.project.changed();
        return;
    }
    juce::String error;
    auto slot = ctx.engine.createFx ("builtin:synth", nullptr, error);
    if (slot == nullptr) { showLoadError ("RENASYNTH", error); return; }
    loadSynthPatch (slot->processor.get(), patchIndex);
    ctx.project.setInstrument (trackId, slot);
}

void devicemenus::showInstrumentMenu (AppContext& ctx, int trackId, juce::Component* target)
{
    auto track = ctx.project.findTrack (trackId);
    if (track == nullptr || track->type != Track::Type::Instrument) return;

    juce::PopupMenu menu;
    menu.addItem ("Open " + AppContext::instrumentName (*track) + " window", [&ctx, track]
    {
        if (ctx.openDevice) ctx.openDevice (track->id, track->instrument, true);
    });
    menu.addSeparator();

    menu.addSectionHeader ("RENASOUND DRUMS");
    const auto kits = DrumMachine::getKitNames();
    for (int k = 0; k < kits.size(); ++k)
        menu.addItem ("Drums: " + kits[k], [&ctx, trackId, k]
        {
            juce::String error;
            auto slot = ctx.engine.createFx ("builtin:drums", nullptr, error);
            if (slot == nullptr) { showLoadError ("RENASOUND Drums", error); return; }
            if (auto* d = dynamic_cast<DrumMachine*> (slot->processor.get())) d->loadKit (k);
            ctx.project.beginEdit();
            ctx.project.setInstrument (trackId, slot);
            if (ctx.openDevice) ctx.openDevice (trackId, slot, true);
        });

    for (auto& kitFile : DrumMachine::findKitFiles())
        menu.addItem ("Drums: " + kitFile.getFileNameWithoutExtension(), [&ctx, trackId, kitFile]
        {
            juce::String error;
            auto slot = ctx.engine.createFx ("builtin:drums", nullptr, error);
            if (slot == nullptr) { showLoadError ("RENASOUND Drums", error); return; }
            if (auto* d = dynamic_cast<DrumMachine*> (slot->processor.get()); d != nullptr && ! d->loadKitFile (kitFile))
                showLoadError (kitFile.getFileNameWithoutExtension(), "The kit's samples weren't found next to the kit file.");
            ctx.project.beginEdit();
            ctx.project.setInstrument (trackId, slot);
            if (ctx.openDevice) ctx.openDevice (trackId, slot, true);
        });

    // the recorded ones RENASOUND ships (Piano, Marimba) sit with its other instruments; the ones you made stay below
    const auto recordedNow = track->instrument != nullptr && track->instrument->type == "builtin:multisampler"
                                 ? multiSamplerSource (track->instrument->processor.get()) : juce::File();
    const auto recordedList = recorded::list();
    menu.addSectionHeader ("YOUR RECORDED INSTRUMENTS");
    {
        for (auto& inst : recordedList)
        {
            if (inst.builtIn) continue;
            menu.addItem (juce::PopupMenu::Item (inst.name).setTicked (recordedNow == inst.sfz).setAction ([&ctx, trackId, inst]
            {
                if (ctx.loadRecordedInstrument) ctx.loadRecordedInstrument (trackId, inst.sfz, inst.name);
            }));
        }
        menu.addItem ("Make one from a sound...", [&ctx] { if (ctx.makeInstrumentFromFile) ctx.makeInstrumentFromFile(); });
    }

    menu.addSectionHeader ("RENASOUND INSTRUMENTS");
    {
        // RENASYNTH sits in the list with the others: its sounds by category
        const bool hasSynth = track->instrument != nullptr && track->instrument->type == "builtin:synth";
        const auto current = hasSynth ? getSynthPatchName (track->instrument->processor.get()) : juce::String();
        const auto& patches = getSynthPatches();
        juce::PopupMenu synthMenu;
        for (auto& cat : getSynthCategories())
        {
            juce::PopupMenu sub;
            bool any = false;
            for (int i = 0; i < (int) patches.size(); ++i)
                if (patches[(size_t) i].category == cat)
                {
                    const bool on = hasSynth && current == patches[(size_t) i].name;
                    any = any || on;
                    sub.addItem (patches[(size_t) i].name, true, on, [&ctx, trackId, i] { chooseSynthSound (ctx, trackId, i); });
                }
            synthMenu.addSubMenu (cat, sub, true, nullptr, any);
        }
        menu.addSubMenu ("RENASYNTH", synthMenu, true, nullptr, hasSynth);
    }
    // every RENASOUND instrument together: the recorded Piano and Marimba, then the built-in devices
    std::vector<std::pair<juce::String, std::function<void()>>> entries;
    for (auto& inst : recordedList)
        if (inst.builtIn)
            entries.push_back ({ inst.name, [&menu, &ctx, trackId, inst, ticked = recordedNow == inst.sfz]
            {
                menu.addItem (juce::PopupMenu::Item (inst.name).setTicked (ticked).setAction ([&ctx, trackId, inst]
                {
                    if (ctx.loadRecordedInstrument) ctx.loadRecordedInstrument (trackId, inst.sfz, inst.name);
                }));
            } });
    for (auto& info : getBuiltinInstrumentList())
        entries.push_back ({ info.name, [&menu, &ctx, trackId, track, info]
    {
        const auto type = "builtin:" + info.id;
        const bool current = track->instrument != nullptr && track->instrument->type == type;
        // presetIndex -1 = the default sound
        auto choose = [&ctx, trackId, type, name = info.name, id = info.id] (int presetIndex)
        {
            auto tr = ctx.project.findTrack (trackId);
            if (tr == nullptr) return;
            ctx.project.beginEdit();
            if (tr->instrument != nullptr && tr->instrument->type == type && tr->instrument->processor != nullptr && presetIndex >= 0)
            {
                applyFactoryPreset (*tr->instrument->processor, factoryPresets (id)[(size_t) presetIndex]);
                ctx.project.changed();
                return;
            }
            juce::String error;
            auto slot = ctx.engine.createFx (type, nullptr, error);
            if (slot == nullptr) { showLoadError (name, error); return; }
            if (presetIndex >= 0) applyFactoryPreset (*slot->processor, factoryPresets (id)[(size_t) presetIndex]);
            ctx.project.setInstrument (trackId, slot);
            if (ctx.openDevice) ctx.openDevice (trackId, slot, true);
        };
        const auto& presets = factoryPresets (info.id);
        if (presets.empty())
            menu.addItem (juce::PopupMenu::Item (info.name).setTicked (current).setAction ([choose] { choose (-1); }));
        else
        {
            juce::PopupMenu sub;
            sub.addItem ("Default", [choose] { choose (-1); });
            sub.addSeparator();
            for (int i = 0; i < (int) presets.size(); ++i) sub.addItem (presets[(size_t) i].name, [choose, i] { choose (i); });
            menu.addSubMenu (info.name, sub, true, nullptr, current);
        }
    } });
    for (auto& e : entries) e.second();   // Piano and Marimba first, under RENASYNTH, then the devices in their usual order

    menu.addSectionHeader ("PLUGIN INSTRUMENTS");
    const auto plugins = ctx.engine.pluginHost.getInstruments();
    if (plugins.isEmpty())
        menu.addItem ("No plugin instruments found yet", false, false, [] {});
    else
        addPluginsToMenu (menu, plugins, [&ctx, trackId] (const juce::PluginDescription& d)
        {
            juce::String error;
            auto slot = ctx.engine.createFx ("plugin", &d, error);
            if (slot == nullptr) { showLoadError (d.name, error); return; }
            ctx.project.beginEdit();
            ctx.project.setInstrument (trackId, slot);
            if (ctx.openDevice) ctx.openDevice (trackId, slot, true);
        });
    menu.addSeparator();
    menu.addItem ("Scan for plugins...", [&ctx] { if (ctx.openPluginManager) ctx.openPluginManager(); });

    withSearch (menu, "Search instruments...", "Search sounds, kits, presets and plugins", target)
        .showMenuAsync (juce::PopupMenu::Options().withTargetComponent (target));
}

// =============================================================================
//  Built-in synth "editor": a grid of preset buttons
// =============================================================================
class SynthPresetPanel : public juce::Component
{
public:
    SynthPresetPanel (AppContext& c, TrackPtr t) : ctx (c), track (std::move (t))
    {
        const auto& presets = getSynthPresets();
        for (int i = 0; i < (int) presets.size(); ++i)
        {
            auto* b = buttons.add (new juce::TextButton (presets[(size_t) i].name));
            b->setClickingTogglesState (true);
            b->setRadioGroupId (1);
            b->setToggleState (track->synth->presetIndex == i, juce::dontSendNotification);
            b->onClick = [this, i] { track->synth->presetIndex = i; ctx.project.dirty = true; ctx.project.sendChangeMessage(); };
            addAndMakeVisible (b);
        }
        setSize (420, 80 + ((int) presets.size() + 2) / 3 * 46);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (theme::panel);
        g.setColour (theme::text);
        g.setFont (theme::font (17.0f, true));
        g.drawText ("RENASOUND SYNTH", 20, 8, getWidth() - 40, 34, juce::Justification::centredLeft);
        g.setColour (theme::textDim);
        g.setFont (theme::font (12.5f));
        g.drawText ("Pick a sound, or load a plugin instrument with Change.", 20, 38, getWidth() - 40, 18, juce::Justification::centredLeft);
    }

    void resized() override
    {
        for (int i = 0; i < buttons.size(); ++i)
            buttons[i]->setBounds (20 + (i % 3) * 130, 70 + (i / 3) * 46, 122, 38);
    }

private:
    AppContext& ctx;
    TrackPtr track;
    juce::OwnedArray<juce::TextButton> buttons;
};

// =============================================================================
//  One device's editor in a floating window
// =============================================================================
// =============================================================================
//  Preset bar: on top of every RENASOUND device. Presets are small files in
//  Music/RENASOUND/Presets/<device>/, holding the device's full settings.
// =============================================================================
class PresetBar : public juce::Component
{
public:
    PresetBar (AppContext& c, juce::AudioProcessor& p, const juce::String& deviceName) : ctx (c), proc (p), name (deviceName)
    {
        for (auto* b : { &prev, &next, &save, &remove })
        {
            addAndMakeVisible (*b);
            b->getProperties().set ("compact", true);
        }
        addAndMakeVisible (box);
        box.setTextWhenNothingSelected ("Default");
        box.onChange = [this] { boxChanged(); };
        prev.onClick = [this] { step (-1); };
        next.onClick = [this] { step (1); };
        save.onClick = [this] { askToSave(); };
        remove.onClick = [this] { deleteCurrent(); };
        prev.setTooltip ("Previous preset");
        next.setTooltip ("Next preset");
        save.setTooltip ("Save these settings as a preset");
        remove.setTooltip ("Delete this preset");
        refresh();
        setSize (400, 38);
    }

    juce::File folder() const
    {
        return juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("RENASOUND").getChildFile ("Presets")
                   .getChildFile (juce::File::createLegalFileName (name));
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (theme::bg);
        g.setColour (theme::textDim);
        g.setFont (theme::font (10.5f, true));
        g.drawText ("PRESET", 12, 0, 60, getHeight(), juce::Justification::centredLeft);
        g.setColour (theme::grid);
        g.drawHorizontalLine (getHeight() - 1, 0, (float) getWidth());
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (8, 5).withTrimmedLeft (54);
        remove.setBounds (r.removeFromRight (64)); r.removeFromRight (2);
        save.setBounds (r.removeFromRight (64));   r.removeFromRight (8);
        next.setBounds (r.removeFromRight (28));
        prev.setBounds (r.removeFromRight (28));   r.removeFromRight (4);
        box.setBounds (r.removeFromLeft (juce::jmin (r.getWidth(), 260)));
    }

private:
    AppContext& ctx;
    juce::AudioProcessor& proc;
    juce::String name;
    juce::ComboBox box;
    juce::TextButton prev { juce::String::fromUTF8 ("\xe2\x97\x80") }, next { juce::String::fromUTF8 ("\xe2\x96\xb6") },
                     save { "Save..." }, remove { "Delete" };
    juce::Array<juce::File> files;
    juce::String current;
    int currentFactory = -1;        // a factory preset is loaded (its index)

    const std::vector<FactoryPreset>& factory() const
    {
        static const std::vector<FactoryPreset> none;
        if (isSynth())
        {
            // RENASYNTH's sounds, by name (they load through the synth itself)
            static const std::vector<FactoryPreset> sounds = []
            {
                std::vector<FactoryPreset> v;
                for (auto& pi : getSynthPatches()) v.push_back ({ pi.category + ": " + pi.name, {} });
                return v;
            }();
            return sounds;
        }
        if (auto* fx = dynamic_cast<BuiltinFx*> (&proc)) return factoryPresets (fx->getFxId());
        return none;
    }
    bool isSynth() const { auto* fx = dynamic_cast<BuiltinFx*> (&proc); return fx != nullptr && fx->getFxId() == "synth"; }
    std::unique_ptr<juce::AlertWindow> prompt;

    void refresh()
    {
        files.clear();
        for (const auto& e : juce::RangedDirectoryIterator (folder(), false, "*.rspreset", juce::File::findFiles)) files.add (e.getFile());
        struct ByName { static int compareElements (const juce::File& a, const juce::File& b) { return a.getFileName().compareNatural (b.getFileName()); } } cmp;
        files.sort (cmp);
        box.clear (juce::dontSendNotification);
        box.addItem ("Default", 1);
        const auto& fac = factory();
        if (! fac.empty()) box.addSectionHeading ("RENASOUND PRESETS");
        for (int i = 0; i < (int) fac.size(); ++i) box.addItem (fac[(size_t) i].name, 1000 + i);
        if (! files.isEmpty()) { if (fac.empty()) box.addSeparator(); else box.addSectionHeading ("YOUR PRESETS"); }
        for (int i = 0; i < files.size(); ++i) box.addItem (files[i].getFileNameWithoutExtension(), 100 + i);
        box.addSeparator();
        box.addItem ("Show presets folder", 2);
        int sel = 0;
        if (currentFactory >= 0) sel = 1000 + currentFactory;
        else for (int i = 0; i < files.size(); ++i) if (files[i].getFileNameWithoutExtension() == current) sel = 100 + i;
        if (sel > 0) box.setSelectedId (sel, juce::dontSendNotification); else box.setText (current.isEmpty() ? juce::String ("Default") : current, juce::dontSendNotification);
        remove.setEnabled (sel >= 100 && sel < 1000);
    }

    void boxChanged()
    {
        const int id = box.getSelectedId();
        if (id == 1) { loadDefault(); return; }
        if (id == 2) { folder().createDirectory(); folder().revealToUser(); refresh(); return; }
        if (id >= 1000 && id - 1000 < (int) factory().size()) { loadFactory (id - 1000); return; }
        if (id >= 100 && id - 100 < files.size()) load (files[id - 100]);
    }

    void loadFactory (int index)
    {
        ctx.project.beginEdit();
        if (isSynth()) loadSynthPatch (&proc, index);
        else applyFactoryPreset (proc, factory()[(size_t) index]);
        ctx.project.dirty = true;
        current = factory()[(size_t) index].name;
        currentFactory = index;
        refresh();
    }

    // through the factory presets, then yours
    void step (int dir)
    {
        const int nf = (int) factory().size(), total = nf + files.size();
        if (total == 0) return;
        int idx = -1;
        if (currentFactory >= 0) idx = currentFactory;
        else for (int i = 0; i < files.size(); ++i) if (files[i].getFileNameWithoutExtension() == current) idx = nf + i;
        idx = idx < 0 ? (dir > 0 ? 0 : total - 1) : (idx + dir + total) % total;
        if (idx < nf) loadFactory (idx);
        else load (files[idx - nf]);
    }

    void load (const juce::File& f)
    {
        auto xml = juce::XmlDocument::parse (f);
        if (xml == nullptr || ! xml->hasTagName ("RENASOUND_PRESET")) return;
        juce::MemoryBlock mb;
        if (! mb.fromBase64Encoding (xml->getStringAttribute ("state"))) return;
        ctx.project.beginEdit();
        proc.setStateInformation (mb.getData(), (int) mb.getSize());
        ctx.project.dirty = true;
        current = f.getFileNameWithoutExtension();
        currentFactory = -1;
        refresh();
    }

    void loadDefault()
    {
        ctx.project.beginEdit();
        for (auto* prm : proc.getParameters()) prm->setValueNotifyingHost (prm->getDefaultValue());
        ctx.project.dirty = true;
        current.clear();
        currentFactory = -1;
        refresh();
    }

    void askToSave()
    {
        prompt = std::make_unique<juce::AlertWindow> ("Save preset", "A name for these " + name + " settings:", juce::MessageBoxIconType::NoIcon);
        prompt->addTextEditor ("name", current.isNotEmpty() ? current : juce::String ("My " + name), juce::String());
        prompt->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
        prompt->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        if (auto* te = prompt->getTextEditor ("name"))
        {
            te->setSelectAllWhenFocused (true);
            juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<juce::TextEditor> (te)] { if (sp != nullptr) sp->grabKeyboardFocus(); });
        }
        prompt->enterModalState (true, juce::ModalCallbackFunction::create ([this] (int result)
        {
            if (result != 1 || prompt == nullptr) return;
            const auto presetName = juce::File::createLegalFileName (prompt->getTextEditorContents ("name").trim());
            if (presetName.isEmpty()) return;
            juce::MemoryBlock mb;
            proc.getStateInformation (mb);
            juce::XmlElement xml ("RENASOUND_PRESET");
            xml.setAttribute ("device", name);
            xml.setAttribute ("state", mb.toBase64Encoding());
            folder().createDirectory();
            xml.writeTo (folder().getChildFile (presetName + ".rspreset"));
            current = presetName;
            currentFactory = -1;
            refresh();
        }), false);
    }

    void deleteCurrent()
    {
        for (auto& f : files)
            if (f.getFileNameWithoutExtension() == current)
            {
                f.moveToTrash();
                current.clear();
                refresh();
                return;
            }
    }
};

class DeviceWindow::Content : public juce::Component
{
public:
    Content (AppContext& ctx, int trackId, FxPtr slot, bool instrument)
    {
        auto track = ctx.project.findTrack (trackId);
        if (instrument && slot == nullptr && track != nullptr && track->synth != nullptr)
            editor = std::make_unique<SynthPresetPanel> (ctx, track);
        else if (slot != nullptr && slot->processor != nullptr)
        {
            juce::Component* ed = slot->processor->hasEditor() ? slot->processor->createEditorAndMakeActive() : nullptr;
            if (ed == nullptr) ed = new juce::GenericAudioProcessorEditor (*slot->processor);
            editor.reset (ed);
        }
        else
            editor = std::make_unique<juce::Label> ("", slot != nullptr ? "\"" + slot->plugin.name + "\" isn't installed on this computer."
                                                                         : juce::String ("Nothing to show."));
        if (editor->getWidth() == 0) editor->setSize (420, 200);
        addAndMakeVisible (*editor);
        // every device gets the preset bar: RENASOUND's own and third-party plugins
        if (slot != nullptr && slot->processor != nullptr)
        {
            presets = std::make_unique<PresetBar> (ctx, *slot->processor, slot->processor->getName().upToFirstOccurrenceOf (":", false, false).trim());
            addAndMakeVisible (*presets);
        }
        layout();
    }

    int barHeight() const { return presets != nullptr ? 38 : 0; }
    void layout()
    {
        setSize (juce::jmax (editor->getWidth(), 420), editor->getHeight() + barHeight());
    }
    void resized() override
    {
        if (presets != nullptr) presets->setBounds (0, 0, getWidth(), barHeight());
        editor->setTopLeftPosition (0, barHeight());
    }

    ~Content() override
    {
        presets.reset();
        // the processor must be told its editor is going, or it keeps thinking one is open
        // (and the next window would only get the plain list of controls)
        if (auto* ed = dynamic_cast<juce::AudioProcessorEditor*> (editor.get())) ed->processor.editorBeingDeleted (ed);
        editor.reset();   // editor goes before its processor
    }   // editor goes before its processor

    void childBoundsChanged (juce::Component* c) override
    {
        if (c == editor.get()) layout();
    }

    std::unique_ptr<juce::Component> editor;
    std::unique_ptr<PresetBar> presets;
};

DeviceWindow::DeviceWindow (AppContext& c, int track, FxPtr s, bool instrument)
    : DocumentWindow ("", theme::bg, DocumentWindow::closeButton | DocumentWindow::minimiseButton),
      trackId (track), slot (std::move (s)), isInstrument (instrument), ctx (c)
{
    updateTitle();
    setUsingNativeTitleBar (true);
    setContentOwned (new Content (ctx, trackId, slot, isInstrument), true);
    setResizable (false, false);
    centreWithSize (getWidth(), getHeight());
    setVisible (true);
    ctx.project.addChangeListener (this);
    for (auto* l : ctx.keyListeners) addKeyListener (l);   // play the keyboard and use shortcuts from here too
    timerCallback();
    startTimerHz (4);
}

void DeviceWindow::timerCallback()
{
    // stays above the RENASOUND window, but not above other apps
    const bool front = juce::Process::isForegroundProcess();
    if (isAlwaysOnTop() != front) setAlwaysOnTop (front);
}

DeviceWindow::~DeviceWindow()
{
    stopTimer();
    for (auto* l : ctx.keyListeners) removeKeyListener (l);
    ctx.project.removeChangeListener (this);
    clearContentComponent();
}

void DeviceWindow::updateTitle()
{
    auto track = ctx.project.findTrack (trackId);
    const auto owner = track != nullptr ? track->name : juce::String ("Master");
    juce::String device = slot != nullptr ? slot->getName() : juce::String ("RENASOUND Synth");
    if (slot != nullptr && slot->processor != nullptr)
        if (auto n = getSynthPatchName (slot->processor.get()); n.isNotEmpty()) device = "RENASYNTH  /  " + n;
    setName (owner + " - " + device);
}

bool DeviceWindow::stillExists() const
{
    if (trackId >= 0 && ctx.project.findTrack (trackId) == nullptr) return false;
    if (isInstrument)
    {
        auto t = ctx.project.findTrack (trackId);
        return t != nullptr && t->instrument == slot;
    }
    auto* chain = ctx.project.getFxChain (trackId);
    return chain != nullptr && std::find (chain->begin(), chain->end(), slot) != chain->end();
}

void DeviceWindow::changeListenerCallback (juce::ChangeBroadcaster*)
{
    if (! stillExists()) { if (onClose) onClose(); return; }
    updateTitle();
}

// =============================================================================
PluginManagerWindow::PluginManagerWindow (AppContext& c)
    : DocumentWindow ("Plugins", theme::bg, DocumentWindow::closeButton), ctx (c)
{
    auto& host = ctx.engine.pluginHost;
    auto* list = new juce::PluginListComponent (host.formats, host.knownPlugins, host.getDeadMansPedalFile(),
                                                host.settings.get(), false);
    list->setOptionsButtonText ("Scan / options...");
    list->setSize (720, 520);
    setUsingNativeTitleBar (true);
    setContentOwned (list, true);
    setResizable (true, false);
    centreWithSize (getWidth(), getHeight());
    setVisible (true);
}

void PluginManagerWindow::closeButtonPressed()
{
    ctx.engine.pluginHost.save();
    if (onClose) onClose();
}

} // namespace rs
