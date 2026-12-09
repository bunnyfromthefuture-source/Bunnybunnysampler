#include "PluginEditor.h"
#include <map>

using namespace juce;

static String noteName (int n) { return MidiMessage::getMidiNoteName (n, true, true, 3).toUpperCase(); }   // C3 = MIDI 60
static String U (const std::string& s) { return String::fromUTF8 (s.c_str()); }

//==============================================================================================
// Presets: one small XML file per preset, stored per instrument in the user's application-data folder.
struct PresetStore
{
    static File root()
    {
        return File::getSpecialLocation (File::userDocumentsDirectory).getChildFile ("Sample Player '94").getChildFile ("Presets");
    }
    static String folderName (const String& id) { return id.replaceCharacter ('/', '_'); }
    static File dirFor (const String& id) { return root().getChildFile (folderName (id)); }

    static Array<File> list (const String& id)
    {
        Array<File> r;
        if (id.isNotEmpty()) r = dirFor (id).findChildFiles (File::findFiles, false, "*.s94p");
        r.sort();
        return r;
    }
    static bool save (S94Processor& p, int slot, const String& name)
    {
        const String id = p.getInstrumentId (slot);
        if (id.isEmpty() || name.trim().isEmpty()) return false;
        auto dir = dirFor (id);
        if (! dir.createDirectory()) return false;
        XmlElement xml ("S94PRESET");
        xml.setAttribute ("inst", id);
        xml.setAttribute ("name", name.trim());
        for (auto* n : { "attack", "decay", "sustain", "release", "knee", "gain" })
            xml.setAttribute (n, (double) p.apvts.getRawParameterValue (S94Processor::pid (slot, n))->load());
        return xml.writeTo (dir.getChildFile (File::createLegalFileName (name.trim()) + ".s94p"));
    }

    static void apply (S94Processor& p, int slot, const XmlElement& xml)
    {
        for (auto* n : { "attack", "decay", "sustain", "release", "knee", "gain" })
            if (xml.hasAttribute (n))
                if (auto* prm = p.apvts.getParameter (S94Processor::pid (slot, n)))
                    prm->setValueNotifyingHost (prm->convertTo0to1 ((float) xml.getDoubleAttribute (n)));
    }

    static bool load (S94Processor& p, int slot, const File& f)
    {
        std::unique_ptr<XmlElement> xml (XmlDocument::parse (f));
        if (! xml || ! xml->hasTagName ("S94PRESET")) return false;
        apply (p, slot, *xml);
        p.setPresetName (slot, xml->getStringAttribute ("name", f.getFileNameWithoutExtension()).toUpperCase());
        return true;
    }

    static void init (S94Processor& p, int slot)
    {
        for (auto* n : { "attack", "decay", "sustain", "release", "knee", "gain" })
            if (auto* prm = p.apvts.getParameter (S94Processor::pid (slot, n)))
                prm->setValueNotifyingHost (prm->getDefaultValue());
        p.setPresetName (slot, "INIT");
    }
};

//==============================================================================================
// Full list of sampled notes (or the key-by-key sound list for percussion)
class MapOverlay : public Component, private ListBoxModel
{
public:
    MapOverlay (S94Processor& p) : proc (p),
        closeBtn ("CLOSE", PushButton::Orange), prev ("<", PushButton::ArrowLeft), next (">", PushButton::ArrowRight)
    {
        addAndMakeVisible (list); list.setModel (this); list.setRowHeight (24);
        list.setColour (ListBox::backgroundColourId, Colours::transparentBlack);
        addAndMakeVisible (closeBtn); addAndMakeVisible (prev); addAndMakeVisible (next);
        closeBtn.onClick = [this] { setVisible (false); };
        prev.onClick = [this] { step (-1); };
        next.onClick = [this] { step (1); };
        setInterceptsMouseClicks (true, true);
    }

    void open (int s)
    {
        slot = s;
        artic = proc.getArticulation (s);
        rebuild();
        setVisible (true); toFront (true);
    }

    void paint (Graphics& g) override
    {
        g.fillAll (Colours::black.withAlpha (0.6f));
        auto r = getLocalBounds().toFloat().reduced (60.0f, 40.0f);
        g.setColour (S94Colours::panel); g.fillRoundedRectangle (r, 10.0f);
        g.setColour (S94Colours::ink); g.drawRoundedRectangle (r, 10.0f, 2.0f);
        drawLcdBackground (g, listArea.expanded (6.0f, 6.0f));
        g.setFont (S94Fonts::label (20.0f)); g.setColour (S94Colours::ink);
        g.drawText (title, Rectangle<int> (90, 52, 700, 28), Justification::centredLeft, true);
        g.setFont (S94Fonts::lcd (15.0f));
        g.setColour (S94Colours::lcdText);
        g.drawText (header, listArea.toNearestInt().removeFromTop (22).reduced (8, 0), Justification::centredLeft, false);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (60, 40);
        closeBtn.setBounds (r.getRight() - 130, r.getY() + 12, 110, 32);
        next.setBounds (r.getRight() - 210, r.getY() + 12, 36, 32);
        prev.setBounds (r.getRight() - 252, r.getY() + 12, 36, 32);
        listArea = Rectangle<float> ((float) r.getX() + 30.0f, (float) r.getY() + 70.0f, (float) r.getWidth() - 60.0f, (float) r.getHeight() - 100.0f);
        list.setBounds (listArea.toNearestInt().withTrimmedTop (24).reduced (4, 2));
    }

    bool keyPressed (const KeyPress& k) override { if (k == KeyPress::escapeKey) { setVisible (false); return true; } return false; }

private:
    struct Row { String a, b, c, d, e; };

    void step (int d)
    {
        if (auto* in = proc.getInstrument (slot))
        {
            const int n = (int) in->artics.size();
            artic = (artic + d + n) % n; rebuild();
        }
    }

    void rebuild()
    {
        rows.clear();
        title = "SAMPLE MAP"; header = {};
        const auto* in = proc.getInstrument (slot);
        if (in == nullptr || in->artics.empty()) { title = "SAMPLE MAP - NO INSTRUMENT LOADED"; list.updateContent(); repaint(); return; }
        artic = jlimit (0, (int) in->artics.size() - 1, artic);
        auto& a = in->artics[(size_t) artic];
        title = U (in->name).toUpperCase() + "  /  " + U (a.name).toUpperCase();
        if (a.keyed)
        {
            header = "KEY        SOUND                                   LOOP";
            std::vector<const s94::Zone*> z; for (auto& q : a.zones) z.push_back (&q);
            std::sort (z.begin(), z.end(), [] (auto* x, auto* y) { return x->key < y->key; });
            for (auto* q : z)
                rows.push_back ({ noteName (q->key) + " (" + String (q->key) + ")", U (q->name), q->hasLoop ? "LOOPED" : "ONE-SHOT",
                                  q->choke ? "CHOKE " + String (q->choke) : String(), q->file2.empty() ? String() : "STEREO PAIR" });
        }
        else
        {
            header = "ROOT        PLAYS ON         LAYER  LOOP              SAMPLE";
            std::vector<const s94::Zone*> z; for (auto& q : a.zones) z.push_back (&q);
            std::sort (z.begin(), z.end(), [] (auto* x, auto* y) { return x->root != y->root ? x->root < y->root : x->layer < y->layer; });
            for (auto* q : z)
            {
                String loop = q->hasLoop ? String (q->loopS) + "-" + String (q->loopE) : String ("-");
                if (q->hasLoop && q->loopE < q->len - 2) loop += "+TAIL";
                if (q->hasRLoop) loop += "+RLOOP";
                rows.push_back ({ noteName (q->root) + " (" + String (q->root) + ")",
                                  noteName (q->klo) + "-" + noteName (q->khi),
                                  q->dyn.empty() ? String (q->layer + 1) : U (q->dyn),
                                  loop, U (q->name) });
            }
            for (auto& q : a.release)
                rows.push_back ({ noteName (q.root) + " (" + String (q.root) + ")", "RELEASE", "-", "NOTE-OFF", U (q.name) });
        }
        header = header + "      " + String ((int) rows.size()) + " ROWS";
        list.updateContent(); list.repaint(); repaint();
    }

    int getNumRows() override { return (int) rows.size(); }
    void paintListBoxItem (int row, Graphics& g, int w, int h, bool selected) override
    {
        if (row < 0 || row >= (int) rows.size()) return;
        auto& r = rows[(size_t) row];
        if (selected) { g.setColour (Colours::black.withAlpha (0.18f)); g.fillRect (0, 0, w, h); }
        else if (row % 2) { g.setColour (Colours::black.withAlpha (0.05f)); g.fillRect (0, 0, w, h); }
        g.setFont (S94Fonts::lcd (15.0f)); g.setColour (S94Colours::lcdText);
        const bool keyed = r.c == "ONE-SHOT" || r.c == "LOOPED";
        if (keyed)
        {
            g.drawText (r.a, 8, 0, 120, h, Justification::centredLeft, false);
            g.drawText (r.b, 130, 0, w - 400, h, Justification::centredLeft, true);
            g.drawText (r.c, w - 260, 0, 90, h, Justification::centredLeft, false);
            g.drawText (r.d + " " + r.e, w - 160, 0, 150, h, Justification::centredLeft, true);
        }
        else
        {
            g.drawText (r.a, 8, 0, 110, h, Justification::centredLeft, false);
            g.drawText (r.b, 125, 0, 150, h, Justification::centredLeft, false);
            g.drawText (r.c, 285, 0, 60, h, Justification::centredLeft, false);
            g.drawText (r.d, 350, 0, 190, h, Justification::centredLeft, true);
            g.drawText (r.e, 545, 0, w - 550, h, Justification::centredLeft, true);
        }
    }

    S94Processor& proc;
    int slot = 0, artic = 0;
    ListBox list;
    PushButton closeBtn, prev, next;
    std::vector<Row> rows;
    String title, header;
    Rectangle<float> listArea;
};

//==============================================================================================
// Shown over the whole plug-in while the Samples94 folder cannot be found.
class FolderWarning : public Component
{
public:
    FolderWarning (S94Processor& p, std::function<void()> onFound)
        : proc (p), found (std::move (onFound)), retry ("RETRY", PushButton::Orange)
    {
        addAndMakeVisible (retry);
        retry.onClick = [this]
        {
            if (proc.retryLocateLibrary()) { feedback = {}; if (found) found(); }
            else { feedback = "Still not found - check the folder name and location, then press RETRY again."; repaint(); }
        };
        setInterceptsMouseClicks (true, true);
    }

    void paint (Graphics& g) override
    {
        g.fillAll (Colours::black.withAlpha (0.65f));
        auto r = box().toFloat();
        g.setColour (Colours::black.withAlpha (0.4f)); g.fillRoundedRectangle (r.translated (0, 3.0f), 10.0f);
        g.setColour (S94Colours::panelLight); g.fillRoundedRectangle (r, 10.0f);
        g.setColour (S94Colours::ink); g.drawRoundedRectangle (r, 10.0f, 2.0f);
        Path band; band.addRoundedRectangle (r.getX(), r.getY(), r.getWidth(), 46.0f, 10.0f, 10.0f, true, true, false, false);
        g.setColour (S94Colours::orange); g.fillPath (band);
        g.setColour (S94Colours::teal); g.fillRect (r.getX() + 1.0f, r.getY() + 46.0f, r.getWidth() - 2.0f, 4.0f);
        g.setColour (S94Colours::ink);
        g.setFont (S94Fonts::label (21.0f));
        g.drawText ("SAMPLES94 FOLDER NOT FOUND", box().withHeight (46).reduced (24, 0), Justification::centredLeft, false);

        auto body = box().reduced (28, 0).withTrimmedTop (66);
        g.setFont (S94Fonts::label (15.0f));
        g.drawFittedText ("Sample Player '94 plays the sample files of the Samples94 library. They are not inside the plugin: "
                          "a folder named exactly  Samples94  must be placed right next to the plugin file, here:",
                          body.removeFromTop (60), Justification::topLeft, 3);
        auto path = body.removeFromTop (48).reduced (0, 4);
        drawLcdBackground (g, path.toFloat());
        g.setFont (S94Fonts::lcd (15.0f)); g.setColour (S94Colours::lcdText);
        g.drawFittedText (proc.getExpectedFolder().getFullPathName(), path.reduced (12, 4), Justification::centredLeft, 2);
        g.setColour (S94Colours::ink); g.setFont (S94Fonts::label (13.5f));
        body.removeFromTop (8);
        g.drawFittedText ("Inside it the instrument folders (BASS, BRASS, GUITARS, KEYBOARD, PERC, STRINGS, SYNTHS, VOICES, WOODWIND) must sit directly. "
                          "A folder called Samples is not used. On Windows the VST3 folder is inside Program Files, so copying there needs administrator permission. "
                          "Put the folder there and press RETRY.",
                          body.removeFromTop (76), Justification::topLeft, 5);
        if (feedback.isNotEmpty())
        {
            g.setColour (Colour (0xffb3261e));
            g.drawFittedText (feedback, body.removeFromTop (34), Justification::centredLeft, 2);
        }
    }

    void resized() override { auto b = box(); retry.setBounds (b.getRight() - 28 - 130, b.getBottom() - 22 - 40, 130, 40); }

private:
    Rectangle<int> box() const { return Rectangle<int> (0, 0, 720, 380).withCentre (getLocalBounds().getCentre()); }
    S94Processor& proc;
    std::function<void()> found;
    PushButton retry;
    String feedback;
};

//==============================================================================================
class InstrumentPanel : public Component, private Timer
{
public:
    InstrumentPanel (S94Editor& ed, S94Processor& p, int s)
        : editor (ed), proc (p), slot (s),
          instBtn ("inst"), artBtn ("artic"), presetBtn ("preset"),
          instPrev ("<", PushButton::ArrowLeft), instNext (">", PushButton::ArrowRight),
          artPrev ("<", PushButton::ArrowLeft), artNext (">", PushButton::ArrowRight),
          presPrev ("<", PushButton::ArrowLeft), presNext (">", PushButton::ArrowRight),
          saveBtn ("SAVE", PushButton::Orange), mapBtn ("MAP", PushButton::Orange), swBtn ("MAN", PushButton::Grey),
          kAttack (p.apvts, S94Processor::pid (s, "attack"), "ATTACK"),
          kDecay (p.apvts, S94Processor::pid (s, "decay"), "DECAY"),
          kSustain (p.apvts, S94Processor::pid (s, "sustain"), "SUSTAIN"),
          kRelease (p.apvts, S94Processor::pid (s, "release"), "RELEASE"),
          kKnee (p.apvts, S94Processor::pid (s, "knee"), "KNEE"),
          kGain (p.apvts, S94Processor::pid (s, "gain"), "GAIN"),
          env (kAttack.slider, kDecay.slider, kSustain.slider, kRelease.slider, kKnee.slider)
    {
        for (Component* c : std::initializer_list<Component*> { &instBtn, &artBtn, &presetBtn, &instPrev, &instNext, &artPrev, &artNext,
                                                                 &presPrev, &presNext, &saveBtn, &mapBtn, &swBtn, &kAttack, &kDecay, &kSustain,
                                                                 &kRelease, &kKnee, &kGain, &env, &mapLine })
            addAndMakeVisible (c);
        instBtn.setFontHeight (21.0f); artBtn.setFontHeight (17.0f); presetBtn.setFontHeight (17.0f);
        mapLine.setFontHeight (14.0f); mapLine.setCentred (true);

        instBtn.onClick = [this] { showInstrumentMenu(); };
        instPrev.onClick = [this] { stepInstrument (-1); };
        instNext.onClick = [this] { stepInstrument (1); };
        artBtn.onClick = [this] { showArticMenu(); };
        artPrev.onClick = [this] { stepArtic (-1); };
        artNext.onClick = [this] { stepArtic (1); };
        presetBtn.onClick = [this] { showPresetMenu(); };
        presPrev.onClick = [this] { stepPreset (-1); };
        presNext.onClick = [this] { stepPreset (1); };
        saveBtn.onClick = [this] { askSave(); };
        mapBtn.onClick = [this] { editor.showMap (slot); };
        swBtn.onClick = [this]
        {
            if (auto* prm = proc.apvts.getParameter (S94Processor::pid (slot, "swmode")))
            {
                const int cur = (int) proc.apvts.getRawParameterValue (S94Processor::pid (slot, "swmode"))->load();
                prm->beginChangeGesture();
                prm->setValueNotifyingHost (prm->convertTo0to1 ((float) ((cur + 1) % 3)));
                prm->endChangeGesture();
            }
        };
        for (Knob* k : { &kAttack, &kDecay, &kSustain, &kRelease, &kKnee, &kGain })
            k->onChange = [this] { env.refreshIfChanged(); };
        refresh();
        startTimerHz (10);
    }

    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (1.0f);
        g.setColour (Colours::black.withAlpha (0.3f)); g.fillRoundedRectangle (r.translated (0, 2.0f), 9.0f);
        g.setGradientFill (ColourGradient (S94Colours::panelLight, 0, 0, S94Colours::panel, 0, r.getHeight(), false));
        g.fillRoundedRectangle (r, 9.0f);
        g.setColour (S94Colours::ink); g.drawRoundedRectangle (r, 9.0f, 2.0f);
        // title strip
        auto strip = Rectangle<float> (r.getX(), r.getY(), r.getWidth(), 34.0f);
        Path sp; sp.addRoundedRectangle (strip.getX(), strip.getY(), strip.getWidth(), strip.getHeight(), 9.0f, 9.0f, true, true, false, false);
        g.setColour (S94Colours::panelDark); g.fillPath (sp);
        g.setColour (S94Colours::ink.withAlpha (0.6f)); g.drawLine (strip.getX(), strip.getBottom(), strip.getRight(), strip.getBottom(), 1.5f);
        g.setFont (S94Fonts::label (17.0f)); g.setColour (S94Colours::ink);
        g.drawText ("INSTRUMENT " + String (slot + 1), 22, 6, 200, 24, Justification::centredLeft, false);
        // LED + ACTIVE
        const bool ready = proc.getLoadState (slot) == S94Processor::Ready;
        const bool loading = proc.getLoadState (slot) == S94Processor::Loading;
        const float lx = 200.0f, ly = 17.0f;
        g.setColour (ready ? S94Colours::ledOn : (loading ? S94Colours::ledOn.withAlpha (0.45f) : S94Colours::ledOff));
        g.fillEllipse (lx - 6, ly - 6, 12, 12);
        g.setColour (Colours::black); g.drawEllipse (lx - 6, ly - 6, 12, 12, 1.5f);
        if (ready) { g.setColour (Colours::white.withAlpha (0.6f)); g.fillEllipse (lx - 3, ly - 4, 4, 3); }
        g.setFont (S94Fonts::label (13.0f)); g.setColour (S94Colours::ink);
        g.drawText (ready ? "ACTIVE" : (loading ? "LOADING" : "EMPTY"), 214, 6, 90, 24, Justification::centredLeft, false);
        // captions
        g.setFont (S94Fonts::label (11.5f));
        g.drawText ("INSTRUMENT", 24, 40, 200, 14, Justification::centredLeft, false);
        g.drawText ("ARTICULATION", 24, 112, 200, 14, Justification::centredLeft, false);
        g.drawText ("PRESET", 24, 184, 200, 14, Justification::centredLeft, false);
        g.drawText ("ENVELOPE", 372, 40, 200, 14, Justification::centredLeft, false);
        g.drawText ("OUTPUT", 764, 40, 80, 14, Justification::centredLeft, false);
        g.drawText ("ENVELOPE SHAPE", 856, 40, 200, 14, Justification::centredLeft, false);
        g.drawText ("SAMPLE MAP", 856, 184, 200, 14, Justification::centredLeft, false);
        // column dividers
        g.setColour (S94Colours::ink.withAlpha (0.35f));
        for (float x : { 358.0f, 846.0f }) g.drawLine (x, 44.0f, x, r.getBottom() - 12.0f, 1.2f);
        g.drawLine (752.0f, 44.0f, 752.0f, r.getBottom() - 12.0f, 1.2f);
    }

    void resized() override
    {
        instBtn.setBounds (20, 56, 250, 46);  instPrev.setBounds (276, 56, 36, 46); instNext.setBounds (316, 56, 36, 46);
        artBtn.setBounds (20, 128, 216, 42);  artPrev.setBounds (242, 128, 32, 42); artNext.setBounds (278, 128, 32, 42); swBtn.setBounds (314, 128, 38, 42);
        presetBtn.setBounds (20, 200, 216, 42); presPrev.setBounds (242, 200, 32, 42); presNext.setBounds (278, 200, 32, 42); saveBtn.setBounds (314, 200, 38, 42);
        const int kw = 70, kh = kw + 40; const int y = 58;
        kAttack.setBounds (372, y, kw, kh);  kDecay.setBounds (446, y, kw, kh);  kSustain.setBounds (520, y, kw, kh);
        kRelease.setBounds (594, y, kw, kh); kKnee.setBounds (668, y, kw, kh);   kGain.setBounds (766, y, kw, kh);
        env.setBounds (856, 58, 212, 118);
        mapLine.setBounds (856, 200, 212, 40);
        mapBtn.setBounds (968, 250, 100, 34);
    }

    String currentPresetFolderId() const { return proc.getInstrumentId (slot); }

private:
    // --------------------------------------------------------------------------------------
    void timerCallback() override { refresh(); }

    void refresh()
    {
        const auto st = proc.getLoadState (slot);
        const auto* in = proc.getInstrument (slot);
        String nm = in ? U (in->name).toUpperCase() : String ("(EMPTY)");
        if (st == S94Processor::Loading) nm = "LOADING " + nm;
        else if (st == S94Processor::Failed) nm = "NO SAMPLES: " + nm;
        instBtn.setText (nm);

        String art = "-", mline = in ? "" : "NO INSTRUMENT";
        if (in && ! in->artics.empty())
        {
            const int ai = jlimit (0, (int) in->artics.size() - 1, proc.getArticulation (slot));
            art = U (in->artics[(size_t) ai].name).toUpperCase();
            mline = mapLine_text (*in, in->artics[(size_t) ai]);
            artBtn.setText (art + "  [" + String (ai + 1) + "/" + String ((int) in->artics.size()) + "]");
        }
        else artBtn.setText (art);
        mapLine.setText (mline);
        presetBtn.setText (proc.getPresetName (slot));
        const int m = (int) proc.apvts.getRawParameterValue (S94Processor::pid (slot, "swmode"))->load();
        swBtn.setCaption (m == 0 ? "MAN" : (m == 1 ? "KEY" : "MOD"));
        env.refreshIfChanged();
        const int cs = (int) st;
        if (cs != lastState) { lastState = cs; repaint(); }
    }

    static String mapLine_text (const s94::Instrument& in, const s94::Artic& a)
    {
        if (a.zones.empty()) return "EMPTY";
        if (a.keyed)
        {
            int lo = 127, hi = 0; for (auto& z : a.zones) { lo = jmin (lo, z.key); hi = jmax (hi, z.key); }
            return String ((int) a.zones.size()) + " SOUNDS  " + noteName (lo) + "-" + noteName (hi);
        }
        int lo = 127, hi = 0, layers = 1;
        for (auto& z : a.zones) { lo = jmin (lo, z.root); hi = jmax (hi, z.root); layers = jmax (layers, z.layer + 1); }
        String s = String ((int) (a.zones.size() + a.release.size())) + " SMP " + noteName (lo) + "-" + noteName (hi) + " " + String (layers) + "V";
        if (! a.release.empty()) s += " R";
        if (in.octshift != 0) s += " " + String (in.octshift > 0 ? "+" : "") + String (in.octshift / 12) + "OCT";
        return s;
    }

    // --------------------------------------------------------------------------------------
    void choose (const String& id)
    {
        proc.loadInstrument (slot, id, 0);
        PresetStore::init (proc, slot);
        refresh(); repaint();
    }

    std::vector<String> flatIds() const
    {
        std::vector<String> v { String() };
        for (auto& c : proc.getLibrary().categories) for (auto& i : c.instruments) v.push_back (U (i.id));
        return v;
    }

    void stepInstrument (int d)
    {
        auto ids = flatIds(); const String cur = proc.getInstrumentId (slot);
        int idx = 0; for (size_t i = 0; i < ids.size(); ++i) if (ids[i] == cur) idx = (int) i;
        idx = (idx + d + (int) ids.size()) % (int) ids.size();
        choose (ids[(size_t) idx]);
    }

    void showInstrumentMenu()
    {
        PopupMenu menu;
        const String cur = proc.getInstrumentId (slot);
        Component::SafePointer<InstrumentPanel> sp (this);
        menu.addItem (PopupMenu::Item ("(empty)").setTicked (cur.isEmpty()).setAction ([sp] { if (sp) sp->choose ({}); }));
        menu.addSeparator();
        for (auto& cat : proc.getLibrary().categories)
        {
            PopupMenu sub;
            std::vector<std::pair<std::string, PopupMenu>> groups;
            auto add = [&] (PopupMenu& target, const s94::Instrument& in)
            {
                const String id = U (in.id);
                target.addItem (PopupMenu::Item (U (in.name)).setTicked (id == cur).setAction ([sp, id] { if (sp) sp->choose (id); }));
            };
            for (auto& in : cat.instruments) if (in.group.empty()) add (sub, in);
            for (auto& in : cat.instruments)
            {
                if (in.group.empty()) continue;
                PopupMenu* tgt = nullptr;
                for (auto& g : groups) if (g.first == in.group) tgt = &g.second;
                if (! tgt) { groups.emplace_back (in.group, PopupMenu()); tgt = &groups.back().second; }
                add (*tgt, in);
            }
            if (! groups.empty() && ! cat.instruments.empty() && sub.getNumItems() > 0) sub.addSeparator();
            for (auto& g : groups) sub.addSubMenu (U (g.first), g.second);
            menu.addSubMenu (U (cat.name), sub);
        }
        menu.showMenuAsync (PopupMenu::Options().withTargetComponent (&instBtn).withMinimumWidth (250).withMaximumNumColumns (1));
    }

    void stepArtic (int d)
    {
        if (auto* in = proc.getInstrument (slot))
        {
            const int n = (int) in->artics.size(); if (n < 1) return;
            proc.setArticulation (slot, (proc.getArticulation (slot) + d + n) % n);
            refresh();
        }
    }

    void showArticMenu()
    {
        auto* in = proc.getInstrument (slot); if (! in) return;
        PopupMenu m; Component::SafePointer<InstrumentPanel> sp (this);
        const int cur = proc.getArticulation (slot);
        for (int i = 0; i < (int) in->artics.size(); ++i)
            m.addItem (PopupMenu::Item (U (in->artics[(size_t) i].name) + "   (" + String ((int) in->artics[(size_t) i].zones.size()) + ")")
                           .setTicked (i == cur).setAction ([sp, i] { if (sp) { sp->proc.setArticulation (sp->slot, i); sp->refresh(); } }));
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (&artBtn).withMinimumWidth (240));
    }

    // ---- presets ---------------------------------------------------------------------------
    void stepPreset (int d)
    {
        auto files = PresetStore::list (proc.getInstrumentId (slot));
        if (files.isEmpty()) return;
        int idx = -1;
        for (int i = 0; i < files.size(); ++i) if (files[i].getFileNameWithoutExtension().toUpperCase() == proc.getPresetName (slot)) idx = i;
        idx = (idx < 0) ? (d > 0 ? 0 : files.size() - 1) : (idx + d + files.size()) % files.size();
        PresetStore::load (proc, slot, files[idx]); refresh();
    }

    void showPresetMenu()
    {
        const String id = proc.getInstrumentId (slot);
        PopupMenu m; Component::SafePointer<InstrumentPanel> sp (this);
        m.addItem ("INIT (default knobs)", [sp] { if (sp) { PresetStore::init (sp->proc, sp->slot); sp->refresh(); } });
        auto files = PresetStore::list (id);
        if (! files.isEmpty()) m.addSeparator();
        for (auto& f : files)
            m.addItem (PopupMenu::Item (f.getFileNameWithoutExtension()).setTicked (f.getFileNameWithoutExtension().toUpperCase() == proc.getPresetName (slot))
                           .setAction ([sp, f] { if (sp) { PresetStore::load (sp->proc, sp->slot, f); sp->refresh(); } }));
        // presets saved for other instruments
        PopupMenu others;
        for (auto& d : PresetStore::root().findChildFiles (File::findDirectories, false))
        {
            if (d == PresetStore::dirFor (id)) continue;
            auto pf = d.findChildFiles (File::findFiles, false, "*.s94p");
            if (pf.isEmpty()) continue;
            PopupMenu sub;
            for (auto& f : pf) sub.addItem (f.getFileNameWithoutExtension(), [sp, f] { if (sp) { PresetStore::load (sp->proc, sp->slot, f); sp->refresh(); } });
            others.addSubMenu (d.getFileName(), sub);
        }
        m.addSeparator();
        if (others.getNumItems() > 0) m.addSubMenu ("Presets of other instruments", others);
        if (! files.isEmpty())
        {
            PopupMenu del;
            for (auto& f : files) del.addItem (f.getFileNameWithoutExtension(), [sp, f] { f.deleteFile(); if (sp) sp->refresh(); });
            m.addSubMenu ("Delete preset", del);
        }
        m.addItem ("Open presets folder", [] { PresetStore::root().createDirectory(); PresetStore::root().revealToUser(); });
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (&presetBtn).withMinimumWidth (216));
    }

    void askSave()
    {
        if (proc.getInstrumentId (slot).isEmpty())
        {
            AlertWindow::showMessageBoxAsync (MessageBoxIconType::InfoIcon, "SAVE PRESET", "Load an instrument first - presets belong to an instrument.");
            return;
        }
        auto* aw = new AlertWindow ("SAVE PRESET", "Name for this preset (instrument " + String (slot + 1) + "):", MessageBoxIconType::NoIcon);
        aw->addTextEditor ("name", proc.getPresetName (slot) == "INIT" ? String() : proc.getPresetName (slot));
        aw->addButton ("Save", 1, KeyPress (KeyPress::returnKey));
        aw->addButton ("Cancel", 0, KeyPress (KeyPress::escapeKey));
        Component::SafePointer<InstrumentPanel> sp (this);
        aw->enterModalState (true, ModalCallbackFunction::create ([sp, aw] (int r)
        {
            if (r != 1 || sp == nullptr) return;
            const String name = aw->getTextEditorContents ("name").trim();
            if (PresetStore::save (sp->proc, sp->slot, name)) { sp->proc.setPresetName (sp->slot, name.toUpperCase()); sp->refresh(); }
            else AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "SAVE PRESET", "The preset could not be written.");
        }), true);
    }

    S94Editor& editor;
    S94Processor& proc;
    int slot;
    int lastState = -1;
    LcdButton instBtn, artBtn, presetBtn;
    PushButton instPrev, instNext, artPrev, artNext, presPrev, presNext, saveBtn, mapBtn, swBtn;
    Knob kAttack, kDecay, kSustain, kRelease, kKnee, kGain;
    EnvelopeDisplay env;
    LcdLabel mapLine;
};

//==============================================================================================
S94Editor::S94Editor (S94Processor& p)
    : AudioProcessorEditor (&p), proc (p), statusLcd ("status")
{
    setLookAndFeel (&look);
    logo = ImageCache::getFromMemory (BinaryData::logo_png, BinaryData::logo_pngSize);
    content.owner = this;
    addAndMakeVisible (content);
    content.addAndMakeVisible (statusLcd);
    content.addAndMakeVisible (voicesLcd);
    content.addAndMakeVisible (meter);
    statusLcd.setFontHeight (16.0f);
    statusLcd.onClick = [this] { showLibraryInfo(); };
    voicesLcd.setFontHeight (16.0f);
    for (int i = 0; i < 2; ++i)
    {
        panels[i] = std::make_unique<InstrumentPanel> (*this, proc, i);
        content.addAndMakeVisible (*panels[i]);
    }
    overlay = std::make_unique<MapOverlay> (proc);
    content.addChildComponent (*overlay);
    warning = std::make_unique<FolderWarning> (proc, [this] { warning->setVisible (false); });
    content.addChildComponent (*warning);

    setResizable (true, true);
    setResizeLimits (kDesignW / 2, kDesignH / 2, kDesignW * 2, kDesignH * 2);
    getConstrainer()->setFixedAspectRatio ((double) kDesignW / (double) kDesignH);
    setSize (kDesignW, kDesignH);
    startTimerHz (30);
    timerCallback();
}

S94Editor::~S94Editor() { setLookAndFeel (nullptr); }

void S94Editor::resized()
{
    content.setBounds (0, 0, kDesignW, kDesignH);
    content.setTransform (AffineTransform::scale ((float) getWidth() / (float) kDesignW));
    statusLcd.setBounds (196, 28, 760, 44);
    voicesLcd.setBounds (196, 86, 200, 44);
    meter.setBounds (985, 22, 78, 122);
    panels[0]->setBounds (8, 166, 1084, 300);
    panels[1]->setBounds (8, 474, 1084, 300);
    overlay->setBounds (0, 0, kDesignW, kDesignH);
    warning->setBounds (0, 0, kDesignW, kDesignH);
}

void S94Editor::paint (Graphics& g) { g.fillAll (S94Colours::body); }

void S94Editor::Content::paint (Graphics& g)
{
    g.fillAll (S94Colours::body);
    // header panel
    auto h = Rectangle<float> (8.0f, 8.0f, (float) kDesignW - 16.0f, 150.0f);
    g.setColour (Colours::black.withAlpha (0.3f)); g.fillRoundedRectangle (h.translated (0, 2.0f), 10.0f);
    g.setGradientFill (ColourGradient (S94Colours::panelLight, 0, h.getY(), S94Colours::panel, 0, h.getBottom(), false));
    g.fillRoundedRectangle (h, 10.0f);
    g.setColour (S94Colours::ink); g.drawRoundedRectangle (h, 10.0f, 2.0f);
    if (owner != nullptr && owner->logo.isValid())
    {
        const float lh = 138.0f, lw = lh * (float) owner->logo.getWidth() / (float) owner->logo.getHeight();
        g.drawImage (owner->logo, Rectangle<float> (16.0f, 14.0f, lw, lh), RectanglePlacement::centred);
    }
    // MIDI LED
    const bool on = owner != nullptr && owner->midiLed > 0;
    g.setColour (on ? S94Colours::ledOn : S94Colours::ledOff); g.fillEllipse (416.0f, 101.0f, 14.0f, 14.0f);
    g.setColour (Colours::black); g.drawEllipse (416.0f, 101.0f, 14.0f, 14.0f, 1.5f);
    g.setFont (S94Fonts::label (13.0f)); g.setColour (S94Colours::ink);
    g.drawText ("MIDI", 438, 97, 60, 22, Justification::centredLeft, false);
    // footer
    g.setFont (S94Fonts::label (11.5f)); g.setColour (S94Colours::ink.withAlpha (0.75f));
    g.drawText ("C3 = MIDI NOTE 60   |   KEY-SWITCH MODE: NOTES C-2 ... B-1 SELECT ARTICULATIONS   |   MOD-WHEEL MODE: CC1 SELECTS ARTICULATIONS   |   SUSTAIN PEDAL & PITCH BEND SUPPORTED",
                0, kDesignH - 24, kDesignW, 18, Justification::centred, false);
}

void S94Editor::showMap (int slot) { overlay->open (slot); }

void S94Editor::timerCallback()
{
    statusLcd.setText (proc.getLibraryStatus());
    voicesLcd.setText ("VOICES " + String (proc.getActiveVoices()).paddedLeft ('0', 2));
    if (proc.getMidiActivity() != 0) midiLed = 6; else if (midiLed > 0) --midiLed;
    // output meter: instant attack, about 24 dB per second fall-back
    const float fall = 0.912f;
    dispL = jmax (proc.takePeak (0), dispL * fall);
    dispR = jmax (proc.takePeak (1), dispR * fall);
    meter.setLevels (dispL, dispR);
    content.repaint (Rectangle<int> (410, 95, 100, 30));
    const bool missing = ! proc.samplesFolderFound();
    if (missing != warning->isVisible())
    {
        warning->setVisible (missing);
        if (missing) warning->toFront (false);
    }
}

void S94Editor::showLibraryInfo()
{
    if (proc.samplesFolderFound())
        AlertWindow::showMessageBoxAsync (MessageBoxIconType::InfoIcon, "SAMPLE LIBRARY",
            "Sample folder found:\n" + proc.getSamplesFolder().getFullPathName() + "\n\n" + String (proc.getLibrary().totalInstruments()) + " instruments in the map.");
}
