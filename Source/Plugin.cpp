#include <juce_audio_utils/juce_audio_utils.h>
#include "BinaryData.h"
#include "Engine.h"
using namespace juce;
static String U (const char* s) { return String::fromUTF8 (s); }

struct Knob { const char *id, *name; float def; };
static const Knob knobs[] = { {"density","Densidad",.5f},{"length","Largo de nota",.7f},{"repeat","Repetición",.5f},{"rhythm","Variación rítmica",.3f},
                              {"swing","Swing",0},{"human","Humanize",.2f},{"vel","Velocity",.75f} };
static const char* choiceIds[] = { "key","scale","genre","bars","complexity","octaves" };

// 32 presets: genero, tonalidad, escala, complejidad, densidad
struct Preset { const char* name; int genre, key, scale, cx; float dens; };
static const Preset presets[] = {
 {"Dark Trap Melody",0,1,2,1,.4f},{"Hard Trap",0,6,4,2,.7f},{"Fire Drill",1,0,1,2,.6f},{"Melodic Drill",1,8,2,1,.45f},
 {"Reggaeton Night",2,9,1,1,.5f},{"Perreo Suave",2,4,1,0,.35f},{"Dominican Dembow",3,7,1,1,.7f},{"Dembow Callejero",3,5,4,2,.8f},
 {"Boom Bap",4,2,5,1,.4f},{"Lo-Fi Fire",4,5,5,2,.3f},{"Future R&B",5,3,5,3,.45f},{"Slow Jam",5,10,0,2,.3f},
 {"Afrobeat Melody",6,9,8,1,.55f},{"Lagos Sunset",6,0,0,1,.45f},{"Dancehall Heat",7,7,7,1,.55f},{"Island Flame",7,2,0,0,.5f},
 {"EDM Festival",8,9,1,1,.8f},{"Big Room",8,5,1,0,.65f},{"Deep House",9,0,5,1,.45f},{"Piano House",9,7,0,2,.6f},
 {"Acid Techno",10,9,4,3,.8f},{"Warehouse",10,2,4,1,.6f},{"Pop Radio",11,0,0,0,.45f},{"Pop Nostalgia",11,4,1,1,.4f},
 {"Cinematic Dragon",12,2,2,2,.25f},{"Epic Rise",12,0,1,1,.3f},{"Orquesta de Fuego",13,7,3,3,.45f},{"Royal Strings",13,5,6,2,.4f},
 {"Emotional Piano",14,9,1,1,.4f},{"Sueño Dorado",14,4,6,1,.35f},{"Caos del Dragón",15,6,9,4,.65f},{"Alien Scales",15,11,4,4,.5f} };

class Processor : public AudioProcessor
{
public:
    AudioProcessorValueTreeState params;
    std::vector<Note> notes;                       // protegido por lock
    std::vector<std::vector<Note>> undoList, redoList;
    SpinLock lock;
    std::atomic<bool> playing { false }, stopRequest { false };
    double pos = 0, rate = 44100;                  // posicion en negras

    static AudioProcessorValueTreeState::ParameterLayout layout()
    {
        AudioProcessorValueTreeState::ParameterLayout l;
        auto choice = [&] (const char* id, const char* name, StringArray items, int def) {
            l.add (std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name, items, def)); };
        StringArray g; for (auto& x : genres) g.add (U (x.name));
        choice ("key", "Tonalidad", { "C","C#","D","D#","E","F","F#","G","G#","A","A#","B" }, 0);
        choice ("scale", "Escala", { "Major","Minor","Harmonic Minor","Melodic Minor","Phrygian","Dorian","Lydian","Mixolydian","Pentatonic","Blues" }, 1);
        choice ("genre", "Genero", g, 0);
        choice ("bars", "Compases", { "4","8","16","32" }, 1);
        choice ("complexity", "Complejidad", { "Simple","Normal","Avanzada","Profesional","Experimental" }, 1);
        choice ("octaves", "Octavas", { "1","2","3" }, 1);
        l.add (std::make_unique<AudioParameterInt> (ParameterID { "bpm", 1 }, "Tempo", 40, 220, 140));
        for (auto& k : knobs)
            l.add (std::make_unique<AudioParameterFloat> (ParameterID { k.id, 1 }, U (k.name), 0.f, 1.f, k.def));
        return l;
    }
    Processor() : AudioProcessor (BusesProperties().withOutput ("Out", AudioChannelSet::stereo(), true)),
                  params (*this, nullptr, "state", layout()) {}

    float value (const char* id) const { return params.getRawParameterValue (id)->load(); }
    void set (const char* id, float v) { auto* p = params.getParameter (id); p->setValueNotifyingHost (p->convertTo0to1 (v)); }

    void edit (std::vector<Note> n)   // cambia las notas guardando el paso anterior
    {
        undoList.push_back (notes);
        if (undoList.size() > 50) undoList.erase (undoList.begin());
        redoList.clear();
        const SpinLock::ScopedLockType l (lock); notes = std::move (n);
    }
    void history (std::vector<std::vector<Note>>& from, std::vector<std::vector<Note>>& to)
    {
        if (from.empty()) return;
        to.push_back (notes);
        { const SpinLock::ScopedLockType l (lock); notes = from.back(); }
        from.pop_back();
    }
    std::vector<Note> make()
    {
        auto i = [&] (const char* id) { return (int) value (id); };
        Settings s { i("key"), i("scale"), i("genre"), 4 << i("bars"), i("complexity"), i("octaves") + 1,
                     value("density"), value("swing"), value("human"), value("vel"), value("rhythm"), value("length"), value("repeat") };
        return compose (s, (unsigned) Random::getSystemRandom().nextInt());
    }
    void vary (int part)   // Smart Variation: mueve ~25 % de las notas dentro de la escala
    {
        auto n = notes; auto& r = Random::getSystemRandom();
        const auto& sc = scales[(int) value ("scale")];
        const int key = (int) value ("key");
        for (auto& x : n)
            if (x.part == part && r.nextFloat() < .25f)
                for (int p = x.pitch + (r.nextBool() ? 1 : -1), step = p - x.pitch; ; p += step)
                    if (std::find (sc.begin(), sc.end(), ((p - key) % 12 + 12) % 12) != sc.end()) { x.pitch = p; break; }
        edit (n);
    }
    // part = -1 exporta todas las pistas
    File writeMidi (File f, int part)
    {
        MidiFile mf; mf.setTicksPerQuarterNote (960);
        MidiMessageSequence tempo;
        tempo.addEvent (MidiMessage::tempoMetaEvent ((int) (60000000.0 / value ("bpm"))));
        mf.addTrack (tempo);
        for (int p = 0; p < 4; ++p)
        {
            if (part >= 0 && p != part) continue;
            MidiMessageSequence seq;
            for (auto& n : notes)
                if (n.part == p)
                {
                    seq.addEvent (MidiMessage::noteOn (p + 1, n.pitch, (uint8) n.vel), n.start * 960);
                    seq.addEvent (MidiMessage::noteOff (p + 1, n.pitch), (n.start + n.len) * 960);
                }
            seq.sort(); seq.updateMatchedPairs();
            mf.addTrack (seq);
        }
        f.deleteFile();
        FileOutputStream os (f);
        if (os.openedOk()) mf.writeTo (os);
        return f;
    }

    // vista previa: envia MIDI y suena con un sinte simple
    void prepareToPlay (double sr, int) override { rate = sr; }
    void releaseResources() override {}
    void processBlock (AudioBuffer<float>& buf, MidiBuffer& midi) override
    {
        ScopedNoDenormals nd;
        buf.clear(); midi.clear();
        if (stopRequest.exchange (false))
        {
            playing = false; pos = 0;
            for (int c = 1; c <= 4; ++c) midi.addEvent (MidiMessage::allNotesOff (c), 0);
            return;
        }
        if (! playing) return;
        const SpinLock::ScopedTryLockType l (lock);
        if (! l.isLocked()) return;
        const double bps = value ("bpm") / 60.0, end = pos + buf.getNumSamples() * bps / rate;
        const double total = 4.0 * (4 << (int) value ("bars"));
        for (auto& n : notes)
        {
            auto offset = [&] (double t) { return jlimit (0, buf.getNumSamples() - 1, (int) ((t - pos) / bps * rate)); };
            if (n.start >= pos && n.start < end) midi.addEvent (MidiMessage::noteOn (n.part + 1, n.pitch, (uint8) n.vel), offset (n.start));
            const double off = n.start + n.len;
            if (off >= pos && off < end) midi.addEvent (MidiMessage::noteOff (n.part + 1, n.pitch), offset (off));
            if (end <= n.start || pos >= off) continue;
            const double hz = MidiMessage::getMidiNoteInHertz (n.pitch);
            for (int i = 0; i < buf.getNumSamples(); ++i)
            {
                const double t = (pos - n.start) / bps + i / rate;          // segundos desde el inicio
                const double left = n.len / bps - t;
                if (t < 0 || left <= 0) continue;
                const float env = (float) (jmin (1.0, t * 200.0, left * 50.0) * std::exp (-t * 1.5));
                const float ph = (float) std::fmod (t * hz, 1.0);
                const float s = (std::sin (ph * MathConstants<float>::twoPi) + 0.2f * (2.f * ph - 1.f)) * env * (float) n.vel / 127.f * 0.12f;
                for (int c = 0; c < buf.getNumChannels(); ++c) buf.addSample (c, i, s);
            }
        }
        pos = end;
        if (pos >= total)   // bucle
        {
            pos = 0;
            for (int c = 1; c <= 4; ++c) midi.addEvent (MidiMessage::allNotesOff (c), buf.getNumSamples() - 1);
        }
    }

    // estado: parametros + notas (se guarda con el proyecto de FL y en presets .tdf)
    std::unique_ptr<XmlElement> toXml()
    {
        auto xml = params.copyState().createXml();
        auto* list = xml->createNewChildElement ("NOTES");
        for (auto& n : notes)
        {
            auto* e = list->createNewChildElement ("N");
            e->setAttribute ("t", n.part); e->setAttribute ("p", n.pitch); e->setAttribute ("s", n.start);
            e->setAttribute ("l", n.len); e->setAttribute ("v", n.vel);
        }
        return xml;
    }
    void fromXml (XmlElement& xml)
    {
        std::vector<Note> n;
        if (auto* list = xml.getChildByName ("NOTES"))
        {
            for (auto* e : list->getChildIterator())
                n.push_back ({ e->getIntAttribute ("t"), e->getIntAttribute ("p"), e->getDoubleAttribute ("s"),
                               e->getDoubleAttribute ("l"), e->getIntAttribute ("v") });
            xml.removeChildElement (list, true);
        }
        params.replaceState (ValueTree::fromXml (xml));
        const SpinLock::ScopedLockType l (lock); notes = n;
    }
    void getStateInformation (MemoryBlock& d) override { copyXmlToBinary (*toXml(), d); }
    void setStateInformation (const void* d, int size) override { if (auto x = getXmlFromBinary (d, size)) fromXml (*x); }

    AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const String getName() const override { return "TEN DRAGON FIRE"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    double getTailLengthSeconds() const override { return 0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const String getProgramName (int) override { return {}; }
    void changeProgramName (int, const String&) override {}
};

// Piano roll: clic = crear, arrastrar = mover, clic derecho = borrar
struct Roll : Component
{
    Processor& p; int part = 0, drag = -1; std::vector<Note> work;
    static constexpr int low = 24, high = 96;
    Roll (Processor& pr) : p (pr) {}
    float beats() const { return 4.f * (float) (4 << (int) p.value ("bars")); }
    float rowH() const { return (float) getHeight() / (high - low); }
    Rectangle<float> box (const Note& n) const
    { return { (float) n.start / beats() * getWidth(), (high - 1 - n.pitch) * rowH(), jmax (3.f, (float) n.len / beats() * getWidth()), jmax (3.f, rowH()) }; }
    int pitchAt (float y) const { return jlimit (low, high - 1, high - 1 - (int) (y / rowH())); }
    double timeAt (float x) const { return jlimit (0.0, beats() - 0.25, std::floor (x / getWidth() * beats() * 4) / 4.0); }
    void paint (Graphics& g) override
    {
        g.fillAll (Colour (0xff100606));
        for (int n = low; n < high; ++n)
            if (MidiMessage::isMidiNoteBlack (n)) { g.setColour (Colour (0xff1c0b0b)); g.fillRect (0.f, (high - 1 - n) * rowH(), (float) getWidth(), rowH()); }
        for (int b = 0; b < (int) beats(); ++b)
        {
            g.setColour (Colour (b % 4 == 0 ? 0xffb8862b : 0xff3a1a12));
            g.drawVerticalLine ((int) (b / beats() * getWidth()), 0.f, (float) getHeight());
        }
        for (auto& n : p.notes)
            if (n.part == part) { g.setColour (Colour (0xffffc030).interpolatedWith (Colour (0xffd01808), n.vel / 127.f)); g.fillRect (box (n)); }
        if (p.playing) { g.setColour (Colours::white); g.drawVerticalLine ((int) (p.pos / beats() * getWidth()), 0.f, (float) getHeight()); }
    }
    void mouseDown (const MouseEvent& e) override
    {
        work = p.notes; drag = -1;
        for (int i = 0; i < (int) work.size(); ++i)
            if (work[(size_t) i].part == part && box (work[(size_t) i]).contains (e.position)) drag = i;
        if (e.mods.isPopupMenu())
        {
            if (drag >= 0) { work.erase (work.begin() + drag); p.edit (work); }
            drag = -1;
        }
        else
        {
            if (drag < 0) { drag = (int) work.size(); work.push_back ({ part, pitchAt (e.position.y), timeAt (e.position.x), 0.5, 100 }); }
            p.edit (work);
        }
        repaint();
    }
    void mouseDrag (const MouseEvent& e) override
    {
        if (drag < 0 || e.getDistanceFromDragStart() < 4) return;
        const SpinLock::ScopedLockType l (p.lock);
        if (drag < (int) p.notes.size()) { p.notes[(size_t) drag].pitch = pitchAt (e.position.y); p.notes[(size_t) drag].start = timeAt (e.position.x); }
        repaint();
    }
};

struct DragButton : TextButton
{
    std::function<File()> file; bool busy = false;
    void mouseDrag (const MouseEvent&) override
    {
        if (busy) return;
        busy = true;
        DragAndDropContainer::performExternalDragDropOfFiles ({ file().getFullPathName() }, false, this, [this] { busy = false; });
    }
    void mouseUp (const MouseEvent& e) override { busy = false; TextButton::mouseUp (e); }
};

class Editor : public AudioProcessorEditor, private Timer
{
    Processor& p; Roll roll { p };
    Image art = ImageCache::getFromMemory (BinaryData::fondo_jpg, BinaryData::fondo_jpgSize);
    TextButton tabs[5], buttons[11]; DragButton dragMidi;
    ComboBox combos[6], presetBox; Slider bpm, sliders[7];
    Label comboNames[6], sliderNames[7], bpmName;
    std::unique_ptr<AudioProcessorValueTreeState::ComboBoxAttachment> ca[6];
    std::unique_ptr<AudioProcessorValueTreeState::SliderAttachment> sa[7], bpmA;
    std::unique_ptr<FileChooser> chooser;
    int tab = 0; float flicker = 0;

    void choose (const String& title, const String& pattern, bool save, std::function<void (File)> done)
    {
        chooser = std::make_unique<FileChooser> (title, File::getSpecialLocation (File::userDocumentsDirectory), pattern);
        chooser->launchAsync (save ? FileBrowserComponent::saveMode | FileBrowserComponent::warnAboutOverwriting
                                   : FileBrowserComponent::openMode, [done] (const FileChooser& c) {
            if (c.getResult() != File()) done (c.getResult()); });
    }
    void showTab (int t)
    {
        tab = t; if (t < 4) roll.part = t;
        for (int i = 0; i < 5; ++i) tabs[i].setToggleState (i == t, dontSendNotification);
        for (int i = 0; i < 7; ++i) { sliders[i].setVisible (t == 4); sliderNames[i].setVisible (t == 4); }
        roll.setVisible (t != 4); repaint();
    }
    void act (int i)
    {
        auto& r = Random::getSystemRandom();
        if (i == 0)      // GENERAR: solo la pista de la pestaña activa
        {
            auto n = p.notes, fresh = p.make();
            const int part = roll.part;
            n.erase (std::remove_if (n.begin(), n.end(), [part] (const Note& x) { return x.part == part; }), n.end());
            for (auto& x : fresh) if (x.part == part) n.push_back (x);
            p.edit (n);
        }
        if (i == 1) p.edit (p.make());                         // NUEVA: todas las pistas
        if (i == 2) p.vary (roll.part);
        if (i == 3) p.history (p.redoList, p.undoList);
        if (i == 4) p.history (p.undoList, p.redoList);
        if (i == 5) p.playing = true;
        if (i == 6) p.stopRequest = true;
        if (i == 7) choose ("Exportar MIDI", "*.mid", true, [this] (File f) { p.writeMidi (f.withFileExtension ("mid"), -1); });
        if (i == 8)      // DRAGON RANDOM
        {
            p.set ("key", (float) r.nextInt (12)); p.set ("scale", (float) r.nextInt (10)); p.set ("genre", (float) r.nextInt (16));
            p.set ("density", .25f + r.nextFloat() * .6f); p.edit (p.make());
        }
        if (i == 9) choose ("Guardar preset", "*.tdf", true, [this] (File f) { p.toXml()->writeTo (f.withFileExtension ("tdf")); });
        if (i == 10) choose ("Cargar preset", "*.tdf", false, [this] (File f) { if (auto x = parseXML (f)) { p.undoList.clear(); p.redoList.clear(); p.fromXml (*x); roll.repaint(); } });
        roll.repaint();
    }
public:
    Editor (Processor& pr) : AudioProcessorEditor (pr), p (pr)
    {
        auto& lf = getLookAndFeel();
        lf.setColour (TextButton::buttonColourId, Colour (0xff2a0c08));
        lf.setColour (TextButton::buttonOnColourId, Colour (0xffb81c08));
        lf.setColour (TextButton::textColourOffId, Colour (0xffffd060));
        lf.setColour (ComboBox::backgroundColourId, Colour (0xff1a0806));
        lf.setColour (ComboBox::outlineColourId, Colour (0xffb8862b));
        lf.setColour (Slider::rotarySliderFillColourId, Colour (0xffff5a10));
        lf.setColour (Slider::thumbColourId, Colour (0xffffd060));
        const char* tabNames[] = { "MELODÍA","ACORDES","BAJO","ARMONÍA","AJUSTES" };
        for (int i = 0; i < 5; ++i) { tabs[i].setButtonText (U (tabNames[i])); tabs[i].onClick = [this, i] { showTab (i); }; addAndMakeVisible (tabs[i]); }
        const char* names[] = { "GENERAR","NUEVA MELODÍA","VARIAR","REHACER","DESHACER","REPRODUCIR","DETENER","EXPORTAR MIDI","DRAGON RANDOM","GUARDAR","CARGAR" };
        for (int i = 0; i < 11; ++i) { buttons[i].setButtonText (U (names[i])); buttons[i].onClick = [this, i] { act (i); }; addAndMakeVisible (buttons[i]); }
        const char* cn[] = { "Tonalidad","Escala","Género","Compases","Complejidad","Octavas" };
        for (int i = 0; i < 6; ++i)
        {
            auto* c = dynamic_cast<AudioParameterChoice*> (p.params.getParameter (choiceIds[i]));
            combos[i].addItemList (c->choices, 1); addAndMakeVisible (combos[i]);
            ca[i] = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (p.params, choiceIds[i], combos[i]);
            comboNames[i].setText (U (cn[i]), dontSendNotification); addAndMakeVisible (comboNames[i]);
        }
        for (int i = 0; i < 7; ++i)
        {
            sliders[i].setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
            sliders[i].setTextBoxStyle (Slider::TextBoxBelow, false, 60, 18);
            addChildComponent (sliders[i]);
            sa[i] = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (p.params, knobs[i].id, sliders[i]);
            sliderNames[i].setText (U (knobs[i].name), dontSendNotification);
            sliderNames[i].setJustificationType (Justification::centred); addChildComponent (sliderNames[i]);
        }
        bpm.setSliderStyle (Slider::LinearBar); addAndMakeVisible (bpm);
        bpmA = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (p.params, "bpm", bpm);
        bpmName.setText ("Tempo (BPM)", dontSendNotification); addAndMakeVisible (bpmName);
        presetBox.setTextWhenNothingSelected ("Presets...");
        for (int i = 0; i < (int) std::size (presets); ++i) presetBox.addItem (U (presets[i].name), i + 1);
        presetBox.onChange = [this] {
            const int i = presetBox.getSelectedId() - 1; if (i < 0) return;
            auto& x = presets[i];
            p.set ("genre", (float) x.genre); p.set ("key", (float) x.key); p.set ("scale", (float) x.scale);
            p.set ("complexity", (float) x.cx); p.set ("density", x.dens); p.set ("bpm", (float) genres[x.genre].bpm);
            p.edit (p.make()); roll.repaint(); };
        addAndMakeVisible (presetBox);
        dragMidi.setButtonText (U ("ARRASTRAR MIDI ➜ FL"));
        dragMidi.file = [this] { return p.writeMidi (File::getSpecialLocation (File::tempDirectory).getChildFile ("TenDragonFire.mid"), roll.part); };
        addAndMakeVisible (dragMidi); addAndMakeVisible (roll);
        setSize (1000, 760); showTab (0); startTimerHz (20);
    }
    void timerCallback() override
    {
        flicker = Random::getSystemRandom().nextFloat();
        repaint (0, 170, getWidth(), 40); roll.repaint();
    }
    void paint (Graphics& g) override
    {
        g.fillAll (Colour (0xff0b0404));
        g.drawImage (art, Rectangle<float> (0, 0, 1000, 210), RectanglePlacement::fillDestination);
        g.setGradientFill (ColourGradient (Colour (0x00ff5000), 0, 170, Colour (0xffff5000).withAlpha (.25f + .2f * flicker), 0, 210, false));
        g.fillRect (0, 170, 1000, 40);
        g.setColour (Colours::black.withAlpha (.7f)); g.fillRect (0, 0, 1000, 34);
        g.setColour (Colour (0xffffd060)); g.setFont (FontOptions (24.f, Font::bold));
        g.drawText (U ("TEN TEAM  –  TEN DRAGON FIRE"), 0, 0, 1000, 34, Justification::centred);
        g.setColour (Colour (0xffb8862b)); g.drawRect (getLocalBounds(), 2); g.drawLine (0, 210, 1000, 210, 2.f);
    }
    void resized() override
    {
        for (int i = 0; i < 5; ++i) tabs[i].setBounds (10 + i * 196, 218, 192, 30);
        for (int i = 0; i < 6; ++i) { comboNames[i].setBounds (10 + i * 164, 254, 158, 18); combos[i].setBounds (10 + i * 164, 272, 158, 28); }
        bpmName.setBounds (10, 308, 100, 26); bpm.setBounds (112, 308, 300, 26);
        presetBox.setBounds (422, 308, 240, 26); buttons[9].setBounds (672, 308, 150, 26); buttons[10].setBounds (830, 308, 160, 26);
        roll.setBounds (10, 344, 980, 320);
        for (int i = 0; i < 7; ++i) { sliderNames[i].setBounds (10 + i * 140, 420, 140, 20); sliders[i].setBounds (30 + i * 140, 445, 100, 120); }
        for (int i = 0; i < 9; ++i) buttons[i].setBounds (10 + (i % 5) * 196, 674 + (i / 5) * 40, 192, 34);
        dragMidi.setBounds (794, 714, 196, 34);
    }
};
AudioProcessorEditor* Processor::createEditor() { return new Editor (*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Processor(); }
