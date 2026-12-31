#include "LcsWindow.h"
#include "LcsLook.h"
#include "LcsSession.h"
#include "LcsPerformance.h"
#include "LcsProvider.h"
#include "LcsIntent.h"
#include "LcsMusic.h"
#include "LcsCredentials.h"
#include "../Sugar/SugarSandbox.h"
#include "../UI/AppContext.h"

namespace rs::lcs::ui
{

static juce::String u8s (const char* t) { return juce::String::fromUTF8 (t); }   // literals with accents (the source is UTF-8)

// What the LED says. Each one is a real state of the job or the proposal, never decoration.
enum class Status { Ready, Analysing, Groove, Composing, PreviewReady, Added, Cancelled, Error };

static const char* statusText (Status s)
{
    switch (s)
    {
        case Status::Ready:        return "READY TO PLAY";
        case Status::Analysing:    return "ANALYSING SESSION";
        case Status::Groove:       return "FINDING THE GROOVE";
        case Status::Composing:    return "COMPOSING";
        case Status::PreviewReady: return "PREVIEW READY";
        case Status::Added:        return "PERFORMANCE ADDED";
        case Status::Cancelled:    return "CANCELLED";
        case Status::Error:        return "ERROR";
    }
    return "";
}

// Each mode is switched on only once it has been built and tested end to end (Tests/LcsTest.cpp, --lcs <project> <mode>).
static bool modeVerified (Mode) { return true; }

static bool usesSource (Mode m)  { return m == Mode::Humanise || m == Mode::Variations; }
static bool usesLyrics (Mode m)  { return m == Mode::Interpret; }
static bool usesEmotion (Mode m) { return m == Mode::Compose || m == Mode::Interpret || m == Mode::Arrange; }

// =============================================================================
//  The job: a private copy of the song (Sugar's sandbox) is listened to, the
//  musician (a Provider) is asked, its answer is checked, and the before / after
//  previews are rendered from the copy. The real project is never touched here.
// =============================================================================
class Job : public juce::Thread
{
public:
    struct Input
    {
        std::shared_ptr<const Session> session;   // reused when the song hasn't changed since
        bool analyseOnly = false, renderOnly = false, imported = false;
        Request request;
        Performance performance;                   // imported / edited (renderOnly)
        AudioDataPtr keepA;                        // renderOnly: the "without" preview is still right
    };

    Job (Project& live, double rate, std::unique_ptr<Provider> p, Input i)
        : juce::Thread ("limon con sal"), box (std::make_unique<sugar::Sandbox> (live, rate)), providerOwned (std::move (p)), provider (*providerOwned), in (std::move (i)), sampleRate (rate),
          liveFingerprint (sugar::fingerprint (live))
    {
        provider.shouldStop = [this] { return threadShouldExit(); };
    }
    ~Job() override { stopThread (60000); }

    std::atomic<double> progress { 0 };
    std::atomic<Status> status { Status::Analysing };
    juce::String getDetail() const { const juce::ScopedLock sl (lock); return detail; }

    // results (read on the message thread after onDone)
    std::shared_ptr<const Session> session;
    Performance perf;
    juce::StringArray notes;
    AudioDataPtr a;
    std::vector<AudioDataPtr> b;      // one per alternative (one when there are none)
    double fromBeat = 0, toBeat = 0;
    bool ok = false, cancelled = false;
    juce::String error;
    std::function<void()> onDone;
    const Input& input() const { return in; }

    void run() override
    {
        work();
        if (threadShouldExit() || error.startsWith ("Cancel")) cancelled = true;
        juce::MessageManager::callAsync ([cb = onDone] { if (cb) cb(); });
    }

private:
    void setStage (Status s, const juce::String& d) { status = s; const juce::ScopedLock sl (lock); detail = d; }

    void work()
    {
        session = in.session;
        if (! in.renderOnly)
        {
            if (session == nullptr)
            {
                auto s = std::make_shared<Session>();
                setStage (Status::Analysing, "Listening to harmony, parts and structure");
                const double share = in.analyseOnly ? 1.0 : 0.55;
                if (! analyseSession (box->getEngine(), box->getProject(), *s, [this, share] (double x, const juce::String& st)
                    {
                        progress = x * share;
                        setStage (st.containsIgnoreCase ("GROOVE") ? Status::Groove : Status::Analysing,
                                  st.containsIgnoreCase ("GROOVE") ? "Kick, snare, hats and swing" : "Listening to harmony, parts and structure");
                        return ! threadShouldExit();
                    }, error))
                    return;
                // what the song is, by the real project's fingerprint (a copy can serialise a little differently)
                s->fingerprint = liveFingerprint;
                session = s;
                box->reset();
            }
            if (in.analyseOnly) { ok = true; return; }
            if (threadShouldExit()) return;

            if (in.imported) perf = in.performance;
            else
            {
                setStage (Status::Composing, "The musician is writing the part");
                progress = 0.58;
                auto json = provider.perform (session->toJson(), juce::JSON::toString (in.request.toVar()), error);
                if (threadShouldExit()) return;
                if (json.isEmpty() && ! provider.isLocal())
                {
                    // the external musician couldn't answer: the local one plays, and says why
                    notes.add (provider.getName() + " didn't answer (" + error + "), so the local musician played.");
                    error.clear();
                    setStage (Status::Composing, "The local musician is writing the part");
                    json = createLocalProvider()->perform (session->toJson(), juce::JSON::toString (in.request.toVar()), error);
                }
                if (json.isEmpty()) { if (error.isEmpty()) error = "The musician didn't answer."; return; }
                juce::StringArray problems;
                perf = Performance::fromJson (json, problems);
                notes.addArray (problems);
            }
            auto v = validate (perf, box->getProject(), liveFingerprint);
            perf = v.accepted;
            notes.addArray (v.rejected);
            if (perf.empty()) { error = "Nothing playable came back" + (notes.isEmpty() ? juce::String (".") : ": " + notes[0]); return; }
            listenBack();
        }
        else perf = in.performance;

        // the stretch both previews cover
        fromBeat = 1.0e9; toBeat = 0;
        for (auto& p : perf.parts) { fromBeat = juce::jmin (fromBeat, p.startBeat); toBeat = juce::jmax (toBeat, p.endBeat); }
        const double bar = juce::jmax (1, box->getProject().beatsPerBar);
        if (fromBeat > toBeat) fromBeat = 0;
        fromBeat = std::floor (fromBeat / bar) * bar;
        if (toBeat <= fromBeat) toBeat = fromBeat + 4 * bar;

        const int n = juce::jmax (1, perf.numAlternatives());
        const double renders = (in.keepA != nullptr ? 0 : 1) + n;
        double done = 0;
        const double p0 = in.renderOnly ? 0.0 : 0.7;
        auto slice = [&] (double k) { return p0 + (1.0 - p0) * k / renders; };
        setStage (Status::Composing, "Rendering the preview");
        if (in.keepA != nullptr) a = in.keepA;
        else
        {
            box->reset();
            if (! render (a, slice (done), slice (done + 1))) return;
            done += 1;
        }
        for (int k = 0; k < n; ++k)
        {
            const int alt = perf.numAlternatives() > 0 ? k : -1;
            box->reset();
            juce::String e;
            if (! addToProject (perf, alt, box->getProject(), box->getEngine(), e)) { error = e; return; }
            box->getEngine().prepareAllOffline();
            AudioDataPtr out;
            if (! render (out, slice (done), slice (done + 1))) return;
            b.push_back (out);
            done += 1;
        }
        ok = true;
    }

    // every answer, from any provider, is listened back to; an external provider gets one chance to refine its answer
    void listenBack()
    {
        const auto extra = Intent::fromVar (in.request.intent);
        const auto dir = readDirection (in.request.direction, extra.empty() ? nullptr : &extra);
        const bool improvise = in.request.improvise || dir.improvise;
        auto check = [&] (Performance& p, juce::StringArray& report) -> float
        {
            float sum = 0;
            for (auto& part : p.parts)
            {
                if (! part.evaluation.isVoid()) { sum += (float) (double) part.evaluation["overall"]; continue; }   // the local musician checked it already
                juce::StringArray fixes;
                refineInPlace (*session, dir.intent, part, improvise, fixes);
                const auto ev = evaluate (*session, dir.intent, part, improvise, in.request.mode == Mode::Humanise || in.request.mode == Mode::Variations);
                part.evaluation = ev.toVar();
                for (auto& f : fixes) report.add ("Refined " + part.name + ": " + f + ".");
                report.add ("Listened back to " + part.name + ": " + ev.summary() + (ev.problems.isEmpty() ? juce::String (".") : ". Still: " + ev.problems.joinIntoString ("; ") + "."));
                sum += ev.overall;
            }
            return p.parts.empty() ? 0.0f : sum / (float) p.parts.size();
        };
        juce::StringArray report;
        float score = check (perf, report);
        bool weak = false;
        for (auto& part : perf.parts)
        {
            const auto& e = part.evaluation;
            weak = weak || (double) e["overall"] < 0.8 || (double) e["harmony"] < 0.6 || (double) e["playability"] < 0.75 || (double) e["compliance"] < 0.7 || (double) e["repetition"] < 0.6;
        }
        if (weak && ! in.imported && ! provider.isLocal() && provider.canRefine() && ! threadShouldExit())
        {
            setStage (Status::Composing, "The musician is refining what listening back found");
            juce::Array<juce::var> evs;
            for (auto& part : perf.parts) evs.add (part.evaluation);
            juce::String err;
            const auto json = provider.refine (session->toJson(), juce::JSON::toString (in.request.toVar()), perf.toJson(), juce::JSON::toString (juce::var (evs)), err);
            if (json.isNotEmpty() && ! threadShouldExit())
            {
                juce::StringArray problems, report2;
                auto again = Performance::fromJson (json, problems);
                auto v2 = validate (again, box->getProject(), liveFingerprint);
                if (! v2.accepted.empty())
                {
                    const float score2 = check (v2.accepted, report2);
                    if (score2 > score) { perf = v2.accepted; report = report2; report.insert (0, "A second, refined answer scored better and replaced the first."); }
                    else report.add ("A refined answer was tried but didn't score better.");
                }
            }
            else if (err.isNotEmpty()) report.add ("Refinement didn't come back: " + err);
        }
        for (auto& r : report) perf.notes.addIfNotAlreadyThere (r);
    }

    bool render (AudioDataPtr& out, double q0, double q1)
    {
        juce::AudioBuffer<float> buf;
        juce::String err;
        if (! box->getEngine().renderRange (buf, fromBeat, toBeat, [this, q0, q1] (double x) { progress = q0 + (q1 - q0) * x; return ! threadShouldExit(); }, err))
        {
            if (error.isEmpty()) error = err.isNotEmpty() ? err : juce::String ("The preview couldn't be rendered.");
            return false;
        }
        auto d = std::make_shared<AudioData>();
        d->buffer = std::move (buf);
        d->sampleRate = sampleRate;
        out = d;
        return true;
    }

    std::unique_ptr<sugar::Sandbox> box;
    std::unique_ptr<Provider> providerOwned;
    Provider& provider;
    Input in;
    double sampleRate;
    juce::String liveFingerprint;
    juce::CriticalSection lock;
    juce::String detail;
};

// =============================================================================
//  The recessed piano-roll display
// =============================================================================
struct RollModel
{
    double from = 0, to = 16;
    int beatsPerBar = 4;
    std::vector<Note> ghost;                  // what's already there (the source part, or the song's MIDI)
    std::vector<Note> notes;                  // the proposed performance (current alternative)
    std::vector<std::pair<double, juce::String>> chords;
    juce::String empty;
};

class Roll : public juce::Component
{
public:
    std::function<void (const std::vector<int>&)> onDelete;
    std::function<void()> onSpace;

    Roll()
    {
        setWantsKeyboardFocus (true);
        setTitle ("Performance preview");
        setHelpText ("The proposed MIDI performance. Click a note to select it (Shift adds), Delete removes it from the proposal, Space plays the preview.");
    }

    void setModel (RollModel m)
    {
        model = std::move (m);
        selected.clear();
        lo = 127; hi = 0;
        for (auto* v : { &model.notes, &model.ghost })
            for (auto& n : *v) { lo = juce::jmin (lo, n.pitch); hi = juce::jmax (hi, n.pitch); }
        if (lo > hi) { lo = 48; hi = 72; }
        lo -= 2; hi += 2;
        while (hi - lo < 24) { --lo; ++hi; }
        lo = juce::jlimit (0, 127, lo); hi = juce::jlimit (0, 127, hi);
        setDescription (juce::String ((int) model.notes.size()) + " proposed notes");
        invalidate();
    }

    void setCursor (double beat)
    {
        if (std::abs (beat - cursor) < 1.0e-4) return;
        const int x0 = xOf (cursor), x1 = xOf (beat);
        cursor = beat;
        repaint (juce::jmin (x0, x1) - 2, 0, std::abs (x1 - x0) + 5, getHeight());
    }

    void paint (juce::Graphics& g) override
    {
        const float scale = g.getInternalContext().getPhysicalPixelScaleFactor();
        if (! cache.isValid() || cacheScale != scale || cache.getWidth() != juce::roundToInt (getWidth() * scale) || cache.getHeight() != juce::roundToInt (getHeight() * scale))
        {
            cacheScale = scale;
            cache = juce::Image (juce::Image::ARGB, juce::jmax (1, juce::roundToInt (getWidth() * scale)), juce::jmax (1, juce::roundToInt (getHeight() * scale)), true);
            juce::Graphics cg (cache);
            cg.addTransform (juce::AffineTransform::scale (scale));
            drawStatic (cg);
        }
        g.drawImage (cache, getLocalBounds().toFloat());
        if (cursor >= model.from && cursor <= model.to)
        {
            const int x = xOf (cursor);
            g.setColour (col::lemon);
            g.fillRect ((float) x, (float) grid().getY(), 1.4f, (float) grid().getHeight());
        }
        if (hasKeyboardFocus (false)) { g.setColour (col::lemon.withAlpha (0.45f)); g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (1), 5, 1); }
    }

    void resized() override { invalidate(); }
    void focusGained (FocusChangeType) override { repaint(); }
    void focusLost (FocusChangeType) override { repaint(); }

    void mouseDown (const juce::MouseEvent& e) override
    {
        grabKeyboardFocus();
        const int hit = noteAt (e.position);
        if (! e.mods.isShiftDown()) selected.clear();
        if (hit >= 0) { if (selected.count (hit)) selected.erase (hit); else selected.insert (hit); }
        invalidate();
    }

    bool keyPressed (const juce::KeyPress& k) override
    {
        if ((k.getKeyCode() == juce::KeyPress::deleteKey || k.getKeyCode() == juce::KeyPress::backspaceKey) && ! selected.empty())
        {
            std::vector<int> v (selected.begin(), selected.end());
            selected.clear();
            if (onDelete) onDelete (v);
            return true;
        }
        if (k == juce::KeyPress::spaceKey) { if (onSpace) onSpace(); return true; }
        if (k == juce::KeyPress ('a', juce::ModifierKeys::commandModifier, 0))
        {
            for (int i = 0; i < (int) model.notes.size(); ++i) selected.insert (i);
            invalidate();
            return true;
        }
        if (k == juce::KeyPress::escapeKey && ! selected.empty()) { selected.clear(); invalidate(); return true; }
        return false;
    }

private:
    // bar numbers on the top row, chord symbols under them, then the notes
    juce::Rectangle<int> grid() const { return getLocalBounds().reduced (6, 4).withTrimmedTop (27); }
    int xOf (double beat) const
    {
        auto r = grid();
        return r.getX() + juce::roundToInt ((beat - model.from) / juce::jmax (1.0e-6, model.to - model.from) * r.getWidth());
    }
    float yOf (int pitch) const
    {
        auto r = grid().toFloat();
        return r.getBottom() - (float) (pitch - lo + 1) * r.getHeight() / (float) (hi - lo + 1);
    }
    juce::Rectangle<float> rectOf (const Note& n) const
    {
        const float rowH = (float) grid().getHeight() / (float) (hi - lo + 1);
        const float x0 = (float) xOf (n.start), x1 = (float) xOf (n.start + n.length);
        return { x0, yOf (n.pitch) + 0.5f, juce::jmax (2.0f, x1 - x0 - 1.0f), juce::jmax (2.0f, rowH - 1.0f) };
    }
    int noteAt (juce::Point<float> p) const
    {
        for (int i = (int) model.notes.size(); --i >= 0;) if (rectOf (model.notes[(size_t) i]).expanded (1.5f).contains (p)) return i;
        return -1;
    }
    void invalidate() { cache = {}; repaint(); }

    void drawStatic (juce::Graphics& g)
    {
        drawRecess (g, getLocalBounds().toFloat(), 6);
        const auto r = grid();
        // pitch rows: black keys a shade darker, every C a hint brighter
        const float rowH = (float) r.getHeight() / (float) (hi - lo + 1);
        for (int p = lo; p <= hi; ++p)
        {
            const int pc = p % 12;
            const bool black = pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
            const float y = yOf (p);
            if (! black) { g.setColour (col::peel.withAlpha (0.16f)); g.fillRect ((float) r.getX(), y, (float) r.getWidth(), rowH); }
            g.setColour (col::peel.withAlpha (pc == 0 ? 0.75f : 0.32f));
            g.fillRect ((float) r.getX(), y + rowH - 0.5f, (float) r.getWidth(), 0.5f);
        }
        // beats and bars
        const double len = model.to - model.from;
        const double pxPerBeat = r.getWidth() / juce::jmax (1.0e-6, len);
        const int bpb = juce::jmax (1, model.beatsPerBar);
        g.setFont (font (9.5f, Weight::SemiBold));
        for (double b = std::ceil (model.from); b <= model.to + 1.0e-6; b += 1.0)
        {
            const bool barLine = std::fmod (b, (double) bpb) < 1.0e-6;
            if (! barLine && pxPerBeat < 5) continue;
            const int x = xOf (b);
            g.setColour (barLine ? col::lime.withAlpha (0.55f) : col::peel.withAlpha (0.6f));
            g.fillRect ((float) x, (float) r.getY(), barLine ? 1.0f : 0.6f, (float) r.getHeight());
            const int barNo = (int) std::floor (b / bpb) + 1;
            if (barLine && (pxPerBeat * bpb > 26 || barNo % 4 == 1))
            {
                g.setColour (col::muted.withAlpha (0.6f));
                g.drawText (juce::String (barNo), x + 3, r.getY() - 27, 30, 11, juce::Justification::centredLeft);
            }
        }
        // chord symbols (from the analysis) along the top
        g.setFont (font (10.5f, Weight::SemiBold));
        int lastRight = -1000;
        for (auto& [beat, name] : model.chords)
        {
            if (beat < model.from - 1.0e-6 || beat >= model.to) continue;
            const int x = xOf (beat) + 3;
            if (x < lastRight + 4) continue;
            const int w = juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), name) + 2;
            g.setColour (col::citrus);
            g.drawText (name, x, r.getY() - 14, w, 13, juce::Justification::centredLeft);
            lastRight = x + w;
        }
        // what's already there, faint
        for (auto& n : model.ghost)
        {
            if (n.start + n.length < model.from || n.start > model.to) continue;
            g.setColour (col::lime.withAlpha (model.notes.empty() ? 0.34f : 0.17f));
            g.fillRoundedRectangle (rectOf (n), 1.5f);
        }
        // the performance: citrus, velocity as brightness, selection lemon
        for (int i = 0; i < (int) model.notes.size(); ++i)
        {
            auto& n = model.notes[(size_t) i];
            if (n.start + n.length < model.from || n.start > model.to) continue;
            const auto nr = rectOf (n);
            const bool sel = selected.count (i) > 0;
            g.setColour (sel ? col::lemon : col::citrus.brighter (0.25f).interpolatedWith (col::white, juce::jlimit (0.0f, 0.3f, (n.velocity - 0.6f))).withAlpha (0.7f + 0.3f * n.velocity));
            g.fillRoundedRectangle (nr, 1.5f);
            g.setColour (juce::Colours::black.withAlpha (0.45f));
            g.drawRoundedRectangle (nr, 1.5f, 0.6f);
        }
        if (model.notes.empty() && model.empty.isNotEmpty())
        {
            g.setColour (col::muted.withAlpha (0.75f));
            g.setFont (font (size::body));
            g.drawFittedText (model.empty, r.reduced (24, 0), juce::Justification::centred, 2);
        }
    }

    RollModel model;
    std::set<int> selected;
    int lo = 48, hi = 72;
    double cursor = -1;
    juce::Image cache;
    float cacheScale = 1;
};

// =============================================================================
//  The panel: everything in the window, top to bottom
// =============================================================================
class Panel : public juce::Component, private juce::Timer, private juce::ChangeListener
{
public:
    explicit Panel (AppContext& c) : ctx (c), settings (ProviderSettings::load())
    {
        setWantsKeyboardFocus (false);
        setTitle (u8s ("limón con sal."));

        static const char* names[] = { "Compose", "Interpret", "Variations", "Arrange", "Humanise" };
        static const Mode modeOrder[] = { Mode::Compose, Mode::Interpret, Mode::Variations, Mode::Arrange, Mode::Humanise };
        static const char* help[] = {
            "Write a new part that fits the song: its key, chords, groove and sections",
            "Play from lyrics, an emotional progression and your words: a sung-style line with one note per syllable",
            "Three different takes of an existing MIDI part: same role, new rhythm, voicing or melody",
            "Fill out the arrangement: the parts the song is missing, shaped section by section",
            "Make an existing MIDI part feel played: timing, swing, dynamics and strums that follow the song" };
        for (int i = 0; i < 5; ++i)
        {
            auto* b = modeButtons.add (new juce::TextButton (names[i]));
            b->getProperties().set ("lcs", "mode");
            b->setTooltip (help[i]);
            b->setTitle (juce::String (names[i]) + " mode");
            b->setRadioGroupId (7001);
            b->setClickingTogglesState (false);
            const Mode m = modeOrder[i];
            if (! modeVerified (m)) { b->getProperties().set ("lcsDisabledMode", true); b->setEnabled (false); b->setTooltip (juce::String (help[i]) + " (not available yet)"); }
            b->onClick = [this, m] { setMode (m); };
            addAndMakeVisible (b);
            modeOf.push_back (m);
        }

        roll.onDelete = [this] (const std::vector<int>& idx) { deleteNotes (idx); };
        roll.onSpace = [this] { togglePlay(); };
        addAndMakeVisible (roll);

        for (auto* b : { &playButton, &newTake, &ab, &undo })
        {
            b->getProperties().set ("lcs", "secondary");
            addAndMakeVisible (b);
        }
        playButton.setTooltip ("Play the preview (Space). Plays the part that would be added, in the song, without changing it.");
        playButton.onClick = [this] { togglePlay(); };
        newTake.setTooltip ("Another take with the same settings");
        newTake.onClick = [this] { discardProposal(); start (false); };
        for (int i = 0; i < 3; ++i)
        {
            auto* t = takes.add (new juce::TextButton (juce::String (i + 1)));
            t->getProperties().set ("lcs", "chip");
            t->setTooltip ("Variation " + juce::String (i + 1));
            t->onClick = [this, i] { pickAlternative (i); };
            addChildComponent (t);
        }

        knobs.add (new Knob ("Expression", "How much the part moves: dynamics, accents and contour. Low is even and calm, high is shaped and dramatic.", 0.5));
        knobs.add (new Knob ("Complexity", "How elaborate it is: chord colours and chromatic notes, rhythms, how ideas are developed, inner voices, runs. Not how many notes: that's Density.", 0.5));
        knobs.add (new Knob ("Density", "How many notes: from a few, with space around them, to many. Independent of Complexity.", 0.5));
        knobs.add (new Knob ("Human Feel", "How played it feels: timing that breathes with the groove, velocity variation, strums. Zero is quantised.", 0.5));
        for (auto* k : knobs) { addAndMakeVisible (k); k->onChange = [this] { settingsChanged(); }; }

        instrument.setTitle ("Instrument");
        instrument.setTooltip ("Who plays the part. Automatic picks an instrument that suits the role, the style and what the song already has.");
        part.setTitle ("Part");
        part.setTooltip ("What to play. Automatic writes what the song is missing (or a counter-line when it has everything).");
        part.addItem ("Automatic", 1);
        part.addSeparator();
        const char* parts[] = { "Bass", "Chords", "Pad", "Arpeggio", "Melody", "Counter-line", "Drums", "Piano (two hands)" };
        for (int i = 0; i < 8; ++i) part.addItem (parts[i], 2 + i);
        part.setSelectedId (1, juce::dontSendNotification);
        region.setTitle ("Timeline region");
        region.setTooltip ("Where in the song to play. Sections appear here after the song has been analysed once.");
        source.setTitle ("Source track");
        source.setTooltip ("The MIDI part to humanise or vary. It isn't edited: the result goes on a new track.");
        emotion.setTitle ("Emotion");
        emotion.setTooltip ("The feeling to play with. Automatic reads it from your direction and lyrics (English or Spanish).");
        emotion.addItem ("Automatic", 1);
        emotion.addSeparator();
        for (int i = 0; i < (int) std::size (emotions); ++i) emotion.addItem (juce::String (emotions[i]).substring (0, 1).toUpperCase() + juce::String (emotions[i]).substring (1), 2 + i);
        emotion.setSelectedId (1, juce::dontSendNotification);
        for (auto* cb : { &instrument, &part, &region, &source, &emotion })
        {
            addAndMakeVisible (cb);
            cb->onChange = [this, cb] { if (cb == &region) regionChanged(); settingsChanged(); };
        }
        for (auto* ed : { &fromBar, &toBar })
        {
            ed->setInputRestrictions (4, "0123456789");
            ed->setJustification (juce::Justification::centred);
            ed->setFont (font (size::body));
            ed->onTextChange = [this] { settingsChanged(); refreshRoll(); };
            addChildComponent (ed);
        }
        fromBar.setTitle ("From bar"); toBar.setTitle ("To bar");
        fromBar.setText ("1", false); toBar.setText ("8", false);

        direction.setMultiLine (true, true);
        direction.setReturnKeyStartsNewLine (true);
        direction.setFont (font (size::body));
        direction.setTextToShowWhenEmpty (u8s ("Creative direction, in your words: \"sparse and warm, then build into the chorus\", \"más alegre, con swing\", \"answer the vocal\""), col::muted.withAlpha (0.55f));
        direction.setTitle ("Creative direction");
        direction.onTextChange = [this]
        {
            // the reading shows before anything is played
            intentText = readIntent (direction.getText()).describe();
            if (! intentArea.isEmpty()) repaint (intentArea);
            settingsChanged();
        };
        addAndMakeVisible (direction);

        lyricsHeader.getProperties().set ("lcs", "chip");
        lyricsHeader.onClick = [this] { lyricsOpen = ! lyricsOpen; layoutChanged(); };
        addAndMakeVisible (lyricsHeader);
        lyrics.setMultiLine (true, true);
        lyrics.setReturnKeyStartsNewLine (true);
        lyrics.setFont (font (size::body));
        lyrics.setTitle ("Lyrics");
        lyrics.setTextToShowWhenEmpty ("Lyrics, one line per phrase, a blank line between verses (English or Spanish). Interpret sets one note per syllable and puts the stressed syllables on the beat.", col::muted.withAlpha (0.55f));
        lyrics.onTextChange = [this] { settingsChanged(); };
        addChildComponent (lyrics);

        advancedHeader.getProperties().set ("lcs", "chip");
        advancedHeader.onClick = [this] { advancedOpen = ! advancedOpen; layoutChanged(); };
        addAndMakeVisible (advancedHeader);
        replaceSource.setButtonText ("Mute the original part when the new one is added (Humanise, Variations)");
        replaceSource.setToggleState (true, juce::dontSendNotification);
        freshTake.setButtonText ("A new take every time (otherwise the same settings play the same part)");
        freshTake.setToggleState (true, juce::dontSendNotification);
        for (auto* t : { &replaceSource, &freshTake }) addChildComponent (t);

        improvise.setButtonText ("Improvise: the ideas keep developing, no phrase comes back as it was");
        improvise.setTooltip ("Through-composed: the musician develops its ideas (sequence, inversion, fragmentation...) and never plays a phrase or a bar shape again note for note.");
        improvise.onClick = [this] { settingsChanged(); };
        addAndMakeVisible (improvise);

        // ---- the musician: local, or an external model (off until switched on) ----
        providerKind.setTitle ("Musician");
        for (int i = 0; i < (int) providerKinds().size(); ++i) providerKind.addItem (providerKinds()[(size_t) i].name, i + 1);
        providerKind.onChange = [this]
        {
            const int i = providerKind.getSelectedId() - 1;
            if (i < 0 || i >= (int) providerKinds().size()) return;
            const auto& k = providerKinds()[(size_t) i];
            if (k.id != settings.kind)
            {
                settings.save();
                settings.kind = k.id;
                auto loaded = ProviderSettings::load();   // that kind's own model, address and switch
                settings.model = loaded.kind == k.id ? loaded.model : k.defaultModel;
                settings.endpoint = loaded.kind == k.id ? loaded.endpoint : k.defaultEndpoint;
                settings.enabled = loaded.kind == k.id && loaded.enabled;
                settings.save();
            }
            refreshProviderControls();
            layoutChanged();
        };
        providerModel.setEditableText (true);
        providerModel.setTitle ("Model");
        providerModel.setTextWhenNothingSelected ("model name");
        providerModel.onChange = [this] { settings.model = providerModel.getText().trim(); settings.save(); repaint (providerLine); };
        providerEndpoint.setTitle ("Server address");
        providerEndpoint.setFont (font (size::small));
        providerEndpoint.setTextToShowWhenEmpty ("https://api.openai.com/v1   or   http://localhost:11434/v1 (Ollama)", col::muted.withAlpha (0.5f));
        providerEndpoint.onTextChange = [this] { settings.endpoint = providerEndpoint.getText().trim(); settings.save(); };
        providerKey.setTitle ("API key");
        providerKey.setFont (font (size::small));
        providerKey.setPasswordCharacter ((juce::juce_wchar) 0x2022);
        providerKey.setTextToShowWhenEmpty (juce::String ("API key (kept in ") + credentials::storeName() + ")", col::muted.withAlpha (0.5f));
        for (auto* b : { &saveKey, &forgetKey, &testProvider }) { b->getProperties().set ("lcs", "secondary"); addChildComponent (b); }
        saveKey.onClick = [this]
        {
            std::string err;
            const auto key = providerKey.getText().trim();
            if (key.isEmpty()) { setStatus (status, "Type the key first."); return; }
            if (credentials::save (settings.kind.toStdString(), key.toStdString(), err))
            {
                providerKey.clear();
                setStatus (status, juce::String ("Key saved in ") + credentials::storeName() + ".");
            }
            else setStatus (Status::Error, juce::String (err));
            refreshProviderControls();
        };
        forgetKey.onClick = [this] { credentials::remove (settings.kind.toStdString()); setStatus (status, "Key removed."); refreshProviderControls(); };
        testProvider.onClick = [this] { testConnection(); };
        providerOn.setButtonText ("Use it");
        providerOn.setTooltip ("Switched off, the local musician plays. Switched on, this provider is asked first (the local musician steps in if it can't answer).");
        providerOn.onClick = [this]
        {
            if (! providerOn.getToggleState()) { settings.enabled = false; settings.save(); refreshProviderControls(); return; }
            // switching an external musician on: say exactly what will be sent, once
            providerOn.setToggleState (false, juce::dontSendNotification);
            juce::Component::SafePointer<Panel> safe (this);
            juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, "Use an external musician?",
                                                whatIsSent() + "\n\nIt goes to " + providerName() + ". You can switch it off at any time.", "Use it", "Cancel", nullptr,
                                                juce::ModalCallbackFunction::create ([safe] (int r)
                                                {
                                                    if (safe == nullptr || r == 0) return;
                                                    safe->settings.enabled = true; safe->settings.save();
                                                    safe->refreshProviderControls();
                                                }));
        };
        for (juce::Component* cc : std::initializer_list<juce::Component*> { &providerKind, &providerModel, &providerEndpoint, &providerKey, &providerOn }) addChildComponent (cc);
        for (auto* b : { &exportSession, &importPerf, &exportPerf }) { b->getProperties().set ("lcs", "secondary"); addChildComponent (b); }
        exportSession.setTooltip ("Save the analysed session and this request as JSON, for another assistant to answer with a limon.performance/1 file");
        exportSession.onClick = [this] { exportSessionJson(); };
        importPerf.setTooltip ("Load a limon.performance/1 file: it is checked against the song, previewed, and only added when you say so");
        importPerf.onClick = [this] { importPerformanceJson(); };
        exportPerf.setTooltip ("Save the proposed performance as JSON (editable, re-importable)");
        exportPerf.onClick = [this] { exportPerformanceJson(); };

        flavour.getProperties().set ("lcs", "flavour");
        flavour.setTitle ("Add flavour");
        flavour.onClick = [this] { flavourClicked(); };
        addAndMakeVisible (flavour);
        ab.setTooltip ("A / B: hear the song without (A) and with (B) the new part. After it's added, A mutes it and brings the original back.");
        ab.onClick = [this] { toggleAB(); };
        undo.onClick = [this] { undoClicked(); };

        // keyboard order: modes, display, knobs, selection, direction, lyrics, advanced, actions
        int order = 1;
        for (auto* b : modeButtons) b->setExplicitFocusOrder (order++);
        roll.setExplicitFocusOrder (order++);
        playButton.setExplicitFocusOrder (order++);
        for (auto* t : takes) t->setExplicitFocusOrder (order++);
        newTake.setExplicitFocusOrder (order++);
        for (auto* k : knobs) k->slider.setExplicitFocusOrder (order++);
        for (juce::Component* cc : std::initializer_list<juce::Component*> { &source, &instrument, &part, &region, &fromBar, &toBar, &emotion, &direction, &lyricsHeader, &lyrics,
                                     &improvise, &advancedHeader, &replaceSource, &freshTake, &exportSession, &importPerf, &exportPerf,
                                     &providerKind, &providerModel, &providerEndpoint, &providerKey, &saveKey, &forgetKey, &providerOn, &testProvider, &ab, &flavour, &undo })
            cc->setExplicitFocusOrder (order++);

        fillInstruments();
        refreshSources();
        refreshRegions();
        refreshProviderControls();
        setMode (Mode::Compose);
        setStatus (Status::Ready, "Pick a mode, set the knobs, press ADD FLAVOUR. Nothing is added until you say so.");
        ctx.project.addChangeListener (this);
    }

    ~Panel() override
    {
        ctx.project.removeChangeListener (this);
        stopTimer();
        if (job != nullptr) { job->onDone = nullptr; job->signalThreadShouldExit(); job.reset(); }
        if (tester != nullptr) tester->stopThread (5000);   // (an answer that comes later finds the window gone)
        stopOurPreview();
    }

    // closed: nothing runs; opened: lists brought up to date
    void setActive (bool on)
    {
        if (on) { refreshSources(); refreshRegions(); updateButtons(); return; }
        if (job != nullptr) cancelJob();
        stopOurPreview();
        stopTimer();
    }

    int idealHeight() const { return layoutHeight; }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (col::obsidian);
        // header: emblem, wordmark, subtitle
        {
            auto h = header;
            drawEmblem (g, h.removeFromLeft (56).toFloat().withSizeKeepingCentre (46, 46));
            h.removeFromLeft (10);
            g.setColour (col::lemon);
            g.setFont (font (size::wordmark, Weight::BoldItalic));
            g.drawText (u8s ("limón con sal."), h.withTrimmedBottom (18), juce::Justification::bottomLeft);
            drawCaps (g, "Intelligent session musician", h.removeFromBottom (16), col::muted, juce::Justification::topLeft, size::subtitle);
            // the session at a glance, right-aligned in the header
            auto info = header.withTrimmedLeft (header.getWidth() / 2);
            g.setFont (font (size::small));
            g.setColour (col::muted);
            g.drawFittedText (sessionSummary(), info.withTrimmedBottom (4), juce::Justification::bottomRight, 3);
        }
        for (auto& r : plates) drawFaceplate (g, r.toFloat(), 7);
        for (auto& [r, text] : captions) drawCaps (g, text, r, col::muted);
        // display info strip
        {
            g.setFont (font (size::small, Weight::SemiBold));
            g.setColour (col::white);
            g.drawText (projectLine(), infoStrip, juce::Justification::centredLeft, true);
            g.setColour (col::lemon);
            g.drawText (performanceLine(), infoStrip, juce::Justification::centredRight, true);
        }
        // musician's notes under the display
        if (! notesArea.isEmpty())
        {
            g.setFont (font (size::small));
            g.setColour (col::muted);
            g.drawFittedText (musicianNotes(), notesArea, juce::Justification::topLeft, 3, 1.0f);
        }
        if (! regionInfo.isEmpty())
        {
            g.setFont (font (size::small));
            g.setColour (col::muted);
            g.drawFittedText (regionText(), regionInfo, juce::Justification::centredLeft, 2, 1.0f);
        }
        if (! providerLine.isEmpty())
        {
            // not in capitals: upper-casing accented letters depends on the system's locale
            g.setFont (font (size::small));
            g.setColour (col::muted);
            g.drawFittedText (providerText(), providerLine, juce::Justification::topLeft, 4, 1.0f);
        }
        if (! intentArea.isEmpty())
        {
            g.setFont (font (size::small));
            g.setColour (intentText.isEmpty() ? col::muted.withAlpha (0.6f) : col::citrus);
            g.drawFittedText (intentText.isEmpty() ? u8s ("As you write, what the musician understood shows here (it reads keywords and phrases, in English and Spanish: \"avoid repeating arpeggios\" is a request to avoid repetition, not for arpeggios).")
                                                   : "Understood: " + intentText, intentArea, juce::Justification::topLeft, 3, 1.0f);
        }
        paintStatus (g);
    }

    void resized() override { layout(); }

private:
    // ------------------------------------------------------------------ layout
    void layoutChanged() { layout(); if (onHeightChange) onHeightChange(); repaint(); }
public:
    std::function<void()> onHeightChange;
private:
    void layout()
    {
        const int W = getWidth(), m = 16, inner = W - 2 * m;
        plates.clear(); captions.clear();
        int y = 12;
        header = { m, y, inner, 64 }; y += 76;

        // modes
        {
            const int gap = 6, bw = (inner - gap * 4) / 5;
            for (int i = 0; i < 5; ++i) modeButtons[i]->setBounds (m + i * (bw + gap), y, i == 4 ? inner - 4 * (bw + gap) : bw, 34);
            y += 34 + 12;
        }
        // display
        {
            auto plate = juce::Rectangle<int> (m, y, inner, 0);
            int yy = y + 8;
            infoStrip = { m + 12, yy, inner - 24, 18 }; yy += 22;
            roll.setBounds (m + 10, yy, inner - 20, 214); yy += 214 + 8;
            auto t = juce::Rectangle<int> (m + 10, yy, inner - 20, 26);
            playButton.setBounds (t.removeFromLeft (84));
            t.removeFromLeft (10);
            for (auto* b : takes) if (b->isVisible()) { b->setBounds (t.removeFromLeft (30).reduced (0, 2)); t.removeFromLeft (4); }
            newTake.setBounds (t.removeFromRight (96));
            yy += 26 + 6;
            notesArea = { m + 12, yy, inner - 24, 40 }; yy += 40;
            plates.push_back (plate.withHeight (yy - y + 4));
            y = yy + 16;
        }
        // knobs
        {
            const int h = 150;
            plates.push_back ({ m, y, inner, h });
            const int nk = knobs.size();
            const int kw = juce::jmin (150, (inner - 40) / nk);
            const int gap = (inner - kw * nk) / (nk + 1);
            for (int i = 0; i < knobs.size(); ++i) knobs[i]->setBounds (m + gap + i * (kw + gap), y + 10, kw, h - 18);
            y += h + 16;
        }
        // instrument, timeline region, emotion
        {
            const int top = y;
            int yy = y + 10;
            const int cw = (inner - 24 - 2 * 10) / 3;
            auto cell = [&] (int i) { return juce::Rectangle<int> (m + 12 + i * (cw + 10), yy, i == 2 ? inner - 24 - 2 * (cw + 10) : cw, 28); };
            const bool src = usesSource (mode);
            captions.push_back ({ cell (0).translated (0, -0).withHeight (14), src ? "Source track" : "Part" });
            captions.push_back ({ cell (1).withHeight (14), "Instrument" });
            captions.push_back ({ cell (2).withHeight (14), "Timeline region" });
            yy += 16;
            source.setVisible (src); part.setVisible (! src);
            (src ? (juce::Component&) source : (juce::Component&) part).setBounds (cell (0));
            instrument.setBounds (cell (1));
            auto rc = cell (2);
            const bool bars = region.getSelectedId() == 3;
            fromBar.setVisible (bars); toBar.setVisible (bars);
            if (bars)
            {
                auto r2 = rc;
                region.setBounds (r2.removeFromLeft (rc.getWidth() - 96));
                r2.removeFromLeft (6);
                fromBar.setBounds (r2.removeFromLeft (42));
                r2.removeFromLeft (6);
                toBar.setBounds (r2.removeFromLeft (42));
            }
            else region.setBounds (rc);
            yy += 28 + 10;
            const bool emo = usesEmotion (mode);
            emotion.setVisible (emo);
            if (emo)
            {
                captions.push_back ({ cell (0).withY (yy).withHeight (14), "Emotion" });
                emotion.setBounds (cell (0).withY (yy + 16));
                regionInfo = juce::Rectangle<int> (cell (1).getX(), yy + 12, inner - 24 - (cw + 10), 36);
            }
            else regionInfo = juce::Rectangle<int> (m + 12, yy + 4, inner - 24, 36);
            yy += emo ? 44 + 10 : 40 + 6;
            improvise.setVisible (! usesSource (mode));
            if (improvise.isVisible()) { improvise.setBounds (m + 10, yy - 4, inner - 20, 24); yy += 24; }
            plates.push_back ({ m, top, inner, yy - top });
            y = yy + 16;
        }
        // direction + lyrics
        {
            captions.push_back ({ { m + 2, y, inner, 14 }, "Creative direction" });
            y += 18;
            direction.setBounds (m, y, inner, 72);
            y += 72 + 4;
            intentArea = { m + 2, y, inner - 4, 30 };
            y += 30 + 8;
            const bool canLyrics = usesLyrics (mode);
            lyricsHeader.setButtonText (juce::String (lyricsOpen ? "- " : "+ ") + "Lyrics" + (canLyrics ? "" : "  (used by Interpret)"));
            lyricsHeader.setBounds (m, y, canLyrics ? 110 : 210, 24);
            y += 24 + 8;
            lyrics.setVisible (lyricsOpen);
            if (lyricsOpen) { lyrics.setBounds (m, y, inner, 150); y += 150 + 10; }
            advancedHeader.setButtonText (juce::String (advancedOpen ? "- " : "+ ") + "Advanced");
            advancedHeader.setBounds (m, y, 110, 24);
            y += 24 + 8;
            for (juce::Component* cc : std::initializer_list<juce::Component*> { &replaceSource, &freshTake, &exportSession, &importPerf, &exportPerf, &providerKind }) cc->setVisible (advancedOpen);
            const auto* pk = findProviderKind (settings.kind);
            const bool external = advancedOpen && pk != nullptr && ! pk->local;
            for (juce::Component* cc : std::initializer_list<juce::Component*> { &providerModel, &providerKey, &saveKey, &forgetKey, &providerOn, &testProvider }) cc->setVisible (external);
            providerEndpoint.setVisible (external && pk->needsEndpoint);
            if (! advancedOpen) providerLine = {};
            if (advancedOpen)
            {
                replaceSource.setBounds (m, y, inner, 24); y += 26;
                freshTake.setBounds (m, y, inner, 24); y += 30;
                auto row = juce::Rectangle<int> (m, y, inner, 28);
                exportSession.setBounds (row.removeFromLeft (150)); row.removeFromLeft (8);
                importPerf.setBounds (row.removeFromLeft (170)); row.removeFromLeft (8);
                exportPerf.setBounds (row.removeFromLeft (170));
                y += 28 + 12;
                captions.push_back ({ { m + 2, y, inner, 14 }, "Musician" });
                y += 18;
                auto r1 = juce::Rectangle<int> (m, y, inner, 28);
                providerKind.setBounds (r1.removeFromLeft (juce::jmin (300, inner / 2)));
                r1.removeFromLeft (8);
                providerModel.setBounds (r1);
                y += 28 + 6;
                if (providerEndpoint.isVisible()) { providerEndpoint.setBounds (m, y, inner, 26); y += 26 + 6; }
                if (providerKey.isVisible())
                {
                    auto r2 = juce::Rectangle<int> (m, y, inner, 26);
                    forgetKey.setBounds (r2.removeFromRight (70)); r2.removeFromRight (6);
                    saveKey.setBounds (r2.removeFromRight (90)); r2.removeFromRight (6);
                    providerKey.setBounds (r2);
                    y += 26 + 6;
                    auto r3 = juce::Rectangle<int> (m, y, inner, 26);
                    testProvider.setBounds (r3.removeFromRight (130)); r3.removeFromRight (8);
                    providerOn.setBounds (r3);
                    y += 26 + 6;
                }
                providerLine = { m, y, inner, 58 }; y += 62;
            }
            y += 6;
        }
        // actions: A/B, ADD FLAVOUR, Undo
        {
            const int h = 52;
            auto row = juce::Rectangle<int> (m, y, inner, h);
            ab.setBounds (row.removeFromLeft (110).reduced (0, 9));
            undo.setBounds (row.removeFromRight (110).reduced (0, 9));
            flavour.setBounds (row.reduced (16, 0));
            y += h + 14;
        }
        // status
        statusArea = { m, y, inner, 26 };
        y += 26 + 12;
        layoutHeight = y;
    }

    // ------------------------------------------------------------------ the musician (provider)
    juce::String providerName() const
    {
        const auto* k = findProviderKind (settings.kind);
        return k == nullptr ? juce::String ("?") : k->local ? k->name : k->name + " (" + settings.model + ")";
    }

    bool hasKey() const { std::string k; return credentials::load (settings.kind.toStdString(), k); }

    juce::String providerText() const
    {
        const auto* k = findProviderKind (settings.kind);
        if (k == nullptr || k->local)
            return u8s ("The local musician plays on this computer: no account, no key, no network. Its reading of the direction is keyword based.");
        juce::String t;
        if (testResult.isNotEmpty()) t << "Test: " << testResult << "\n";
        t << k->description << "\n";
        t << (settings.enabled ? "Switched on. " : "Switched off: the local musician plays. ")
          << (k->needsKey ? (hasKey() ? juce::String ("A key is saved in ") + credentials::storeName() + ". " : juce::String (k->keyOptional ? "No key saved (fine for a local server). " : "No key saved yet. ")) : juce::String())
          << whatIsSent();
        return t;
    }

    void refreshProviderControls()
    {
        for (int i = 0; i < (int) providerKinds().size(); ++i)
            if (providerKinds()[(size_t) i].id == settings.kind) providerKind.setSelectedId (i + 1, juce::dontSendNotification);
        const auto* k = findProviderKind (settings.kind);
        providerModel.clear (juce::dontSendNotification);
        if (k != nullptr) for (int i = 0; i < k->suggestedModels.size(); ++i) providerModel.addItem (k->suggestedModels[i], i + 1);
        providerModel.setText (settings.model, juce::dontSendNotification);
        providerEndpoint.setText (settings.endpoint, false);
        providerOn.setToggleState (settings.enabled, juce::dontSendNotification);
        forgetKey.setEnabled (hasKey());
        testResult.clear();
        repaint (providerLine);
    }

    std::unique_ptr<Provider> makeProvider (juce::String& why) const
    {
        std::string key;
        credentials::load (settings.kind.toStdString(), key);
        auto p = createProvider (settings, juce::String::fromUTF8 (key.c_str()), why);
        juce::ignoreUnused (p);
        return p;
    }

    // a small request (four bars) to the external musician: does it answer, and with something RENASOUND can use?
    void testConnection()
    {
        if (tester != nullptr && tester->isThreadRunning()) return;
        if (! settings.enabled) { testResult = "switch it on first."; repaint (providerLine); return; }
        juce::String why;
        auto p = makeProvider (why);
        if (p->isLocal()) { testResult = why; repaint (providerLine); return; }
        testResult = "asking...";
        repaint (providerLine);
        Session s; s.bpm = ctx.project.bpm; s.beatsPerBar = ctx.project.beatsPerBar; s.lengthBeats = 16; s.key.tonic = 0;
        Request r; r.startBeat = 0; r.endBeat = 16; r.part = "melody"; r.direction = "a short test: four bars of melody";
        struct T : juce::Thread
        {
            T (std::unique_ptr<Provider> pr, juce::String sj, juce::String rj, juce::Component::SafePointer<Panel> o)
                : juce::Thread ("limon test"), p (std::move (pr)), sessionJson (std::move (sj)), requestJson (std::move (rj)), owner (o) {}
            void run() override
            {
                juce::String err;
                p->shouldStop = [this] { return threadShouldExit(); };
                const auto json = p->perform (sessionJson, requestJson, err);
                juce::String result;
                if (json.isEmpty()) result = "no answer: " + err;
                else { juce::StringArray problems; auto perf = Performance::fromJson (json, problems); result = perf.empty() ? "it answered, but with nothing playable." : "it answered with " + juce::String (perf.noteCount()) + " notes. Ready."; }
                juce::MessageManager::callAsync ([o = owner, result] { if (o != nullptr) { o->testResult = result; o->repaint (o->providerLine); } });
            }
            std::unique_ptr<Provider> p; juce::String sessionJson, requestJson; juce::Component::SafePointer<Panel> owner;
        };
        tester = std::make_unique<T> (std::move (p), s.toJson(), juce::JSON::toString (r.toVar()), juce::Component::SafePointer<Panel> (this));
        tester->startThread();
    }

    // ------------------------------------------------------------------ status
    void paintStatus (juce::Graphics& g)
    {
        auto r = statusArea;
        drawRecess (g, r.toFloat(), 5);
        auto led = r.removeFromLeft (26).toFloat().withSizeKeepingCentre (10, 10);
        const bool busy = status == Status::Analysing || status == Status::Groove || status == Status::Composing;
        const auto c = status == Status::Error ? col::error : status == Status::Cancelled ? col::muted.withAlpha (0.5f) : busy ? col::lemon : col::citrus;
        g.setColour (c.withAlpha (0.25f));
        g.fillEllipse (led.expanded (3));
        g.setColour (c);
        g.fillEllipse (led);
        g.setColour (juce::Colours::white.withAlpha (0.35f));
        g.fillEllipse (led.reduced (3).translated (-1, -1));
        r.removeFromLeft (2);
        drawCaps (g, statusText (status), r.removeFromLeft (170), status == Status::Error ? col::error : col::white, juce::Justification::centredLeft, 11.0f);
        auto brand = r.removeFromRight (90);
        drawCaps (g, "RenaSound", brand.withTrimmedRight (10), col::lime, juce::Justification::centredRight, 9.5f);
        g.setFont (font (size::small));
        g.setColour (col::muted);
        juce::String d = statusDetail;
        if (busy && job != nullptr) d = job->getDetail() + " - " + juce::String (juce::roundToInt (job->progress.load() * 100)) + "%";
        g.drawText (d, r, juce::Justification::centredLeft, true);
    }

    void setStatus (Status s, const juce::String& detail)
    {
        status = s;
        statusDetail = detail;
        statusArea.isEmpty() ? repaint() : repaint (statusArea);
        updateButtons();
    }

    // ------------------------------------------------------------------ texts
    juce::String sessionSummary() const
    {
        if (session == nullptr) return "Not analysed yet: the first ADD FLAVOUR listens to the song (a private copy; nothing changes)";
        juce::StringArray s;
        s.add (session->key.name() + (session->keyConfidence < 0.5f ? " (unsure)" : ""));
        if (session->genreName.isNotEmpty()) s.add (session->genreName);
        s.add (juce::String ((int) session->chords.size()) + " chords, " + juce::String ((int) session->sections.size()) + (session->sections.size() == 1 ? " section" : " sections"));
        if (auto* v = session->find (session->leadVocalId)) s.add ("vocal: " + v->name);
        if (! session->missing.isEmpty()) s.add ("missing: " + session->missing.joinIntoString (", "));
        return s.joinIntoString (u8s ("  ·  ")) + (sessionStale() ? "\n(the song has changed: it's listened to again next time)" : "");
    }

    juce::String projectLine() const
    {
        auto& p = ctx.project;
        const auto name = p.song.title.isNotEmpty() ? p.song.title : p.file.existsAsFile() ? p.file.getFileNameWithoutExtension() : juce::String ("Untitled");
        return name + "   " + juce::String (p.bpm, p.bpm == std::floor (p.bpm) ? 0 : 1) + " BPM   " + juce::String (p.beatsPerBar) + "/4";
    }

    juce::String performanceLine() const
    {
        if (! hasProposal) return {};
        juce::StringArray names;
        for (auto& p : shownParts())
        {
            const auto* info = findInstrument (p->instrument);
            names.add (p->name + (info != nullptr && ! p->name.containsIgnoreCase (info->name) ? " - " + info->name : juce::String())
                       + (p->preset.isNotEmpty() ? " / " + p->preset : juce::String()));
        }
        return (applied ? "Added: " : "") + names.joinIntoString ("  +  ");
    }

    juce::String musicianNotes() const
    {
        if (! hasProposal)
            return "The proposed part appears in the display, drawn over what the song already plays. Hear it with play (A/B compares), "
                   "tidy it (click notes, Delete), then ADD TO SONG. It lands as ordinary MIDI on new tracks, in one undo step.";
        juce::StringArray s;
        for (auto& p : shownParts()) if (p->why.isNotEmpty()) s.add (p->why);
        if (s.isEmpty()) s.add (proposal.summary);
        for (auto& n : proposal.notes) s.add (n);
        for (auto& n : jobNotes) s.add (n);
        return s.joinIntoString ("  ");
    }

    juce::String regionText() const
    {
        const auto [a, b] = regionBeats();
        const int bpb = juce::jmax (1, ctx.project.beatsPerBar);
        juce::String t = "Bars " + juce::String ((int) std::floor (a / bpb) + 1) + "-" + juce::String ((int) std::ceil (b / bpb));
        if (session != nullptr && ! session->sections.empty())
        {
            juce::StringArray secs;
            for (auto& s : session->sections) if (s.endBeat > a && s.startBeat < b) secs.addIfNotAlreadyThere (s.name);
            if (! secs.isEmpty()) t << u8s ("  ·  ") << secs.joinIntoString (", ");
            juce::StringArray ch;
            for (auto& c : session->chords) if (c.beat >= a && c.beat < b && ch.size() < 8) { const auto n = c.chord.name (session->key.flatsPreferred()); if (ch.isEmpty() || ch[ch.size() - 1] != n) ch.add (n); }
            if (! ch.isEmpty()) t << "\n" << ch.joinIntoString (" ") << (ch.size() >= 8 ? " ..." : "");
        }
        else t << u8s ("  ·  sections and chords show here once the song has been analysed");
        return t;
    }

    // ------------------------------------------------------------------ modes, lists
    void setMode (Mode m)
    {
        if (m != mode || ! modeSet)
        {
            // a proposal belongs to the mode that made it; what was added stays in the song (Edit > Undo still takes it out)
            if (applied) { applier.forget(); applied = false; applierCreated.clear(); }
            if (hasProposal) discardProposal();
        }
        modeSet = true;
        mode = m;
        for (int i = 0; i < 5; ++i) modeButtons[i]->setToggleState (modeOf[(size_t) i] == m, juce::dontSendNotification);
        if (usesLyrics (m) && ! lyricsOpen) lyricsOpen = true;
        if (m == Mode::Interpret && part.getSelectedId() == 1) part.setSelectedId (6, juce::dontSendNotification);   // melody
        if (m != Mode::Interpret && part.getSelectedId() == 6 && ! partChosen) part.setSelectedId (1, juce::dontSendNotification);
        fillInstruments();
        if (usesSource (m)) refreshSources();
        layoutChanged();
        refreshRoll();
        updateButtons();
        const char* what[] = { "Compose: a new part that fits the song.", "Interpret: lyrics, emotion and direction become a performance.",
                               "Humanise: the part as a player would play it.", "Variations: three takes of the part to choose from.",
                               "Arrange: the song's missing parts, section by section." };
        if (! busy() && ! hasProposal) setStatus (applied ? Status::Added : Status::Ready, what[(int) m]);
    }

    void fillInstruments()
    {
        const int keep = instrument.getSelectedId();
        instrument.clear (juce::dontSendNotification);
        instrument.addItem ("Automatic", 1);
        if (usesSource (mode)) instrument.addItem ("Same sound as the source", 2);
        instrument.addSeparator();
        auto& list = instruments();
        for (int i = 0; i < (int) list.size(); ++i) instrument.addItem (list[(size_t) i].name, 10 + i);
        // Automatic in Compose / Interpret / Arrange, the part's own sound in Humanise / Variations, unless one was picked
        const int fallback = usesSource (mode) ? 2 : 1;
        instrument.setSelectedId (keep >= 10 ? keep : fallback, juce::dontSendNotification);
        if (instrument.getSelectedId() == 0) instrument.setSelectedId (usesSource (mode) ? 2 : 1, juce::dontSendNotification);
    }

    void refreshSources()
    {
        const int keep = source.getSelectedId() > 0 ? source.getSelectedId() : ctx.selectedTrackId;
        source.clear (juce::dontSendNotification);
        const juce::ScopedLock sl (ctx.project.lock);
        for (auto& t : ctx.project.tracks)
        {
            if (t->type != Track::Type::Instrument) continue;
            int n = 0;
            for (auto& c : t->clips) if (c->type == Clip::Type::Midi) n += (int) c->notes.size();
            if (n > 0) source.addItem (t->name + "  (" + juce::String (n) + " notes)", t->id);
        }
        if (source.indexOfItemId (keep) >= 0) source.setSelectedId (keep, juce::dontSendNotification);
        else if (source.getNumItems() > 0) source.setSelectedItemIndex (0, juce::dontSendNotification);
        source.setTextWhenNoChoicesAvailable ("No MIDI parts in the song");
    }

    void refreshRegions()
    {
        const int keep = region.getSelectedId();
        region.clear (juce::dontSendNotification);
        region.addItem ("Whole song", 1);
        if (ctx.project.loopEnabled && ctx.project.loopEnd > ctx.project.loopStart) region.addItem ("Loop region", 2);
        region.addItem ("Bars...", 3);
        if (session != nullptr && ! session->sections.empty())
        {
            region.addSeparator();
            const int bpb = juce::jmax (1, ctx.project.beatsPerBar);
            for (int i = 0; i < (int) session->sections.size(); ++i)
            {
                auto& s = session->sections[(size_t) i];
                region.addItem (s.name.substring (0, 1).toUpperCase() + s.name.substring (1) + " " + s.label + "  (bars " + juce::String ((int) (s.startBeat / bpb) + 1)
                                + "-" + juce::String ((int) std::ceil (s.endBeat / bpb)) + ")", 100 + i);
            }
        }
        region.setSelectedId (region.indexOfItemId (keep) >= 0 ? keep : 1, juce::dontSendNotification);
    }

    std::pair<double, double> regionBeats() const
    {
        auto& p = ctx.project;
        const double bpb = juce::jmax (1, p.beatsPerBar);
        const double songEnd = juce::jmax (p.getEndBeat(), 4 * bpb);
        const int id = region.getSelectedId();
        if (id == 2 && p.loopEnd > p.loopStart) return { p.loopStart, p.loopEnd };
        if (id == 3)
        {
            const int a = juce::jmax (1, fromBar.getText().getIntValue()), b = juce::jmax (a, toBar.getText().getIntValue());
            return { (a - 1) * bpb, b * bpb };
        }
        if (id >= 100 && session != nullptr && id - 100 < (int) session->sections.size())
        {
            auto& s = session->sections[(size_t) (id - 100)];
            return { s.startBeat, s.endBeat };
        }
        return { 0.0, songEnd };
    }

    void regionChanged() { layoutChanged(); refreshRoll(); }

    // the fingerprint serialises the whole project, so it's worked out once per edit, not per paint
    bool sessionStale() const
    {
        if (session == nullptr) return false;
        if (! staleKnown) { stale = sugar::fingerprint (ctx.project) != session->fingerprint; staleKnown = true; }
        return stale;
    }

    // ------------------------------------------------------------------ the display
    std::vector<const Part*> shownParts() const
    {
        std::vector<const Part*> v;
        for (auto& p : proposal.parts) if (p.alternative < 0 || p.alternative == alternative) v.push_back (&p);
        return v;
    }

    void refreshRoll()
    {
        RollModel m;
        m.beatsPerBar = ctx.project.beatsPerBar;
        if (hasProposal)
        {
            m.from = previewFrom; m.to = previewTo;
            for (auto* p : shownParts()) for (auto& n : p->notes) { m.notes.push_back (n); }
        }
        else
        {
            const auto [a, b] = regionBeats();
            m.from = a; m.to = juce::jmax (b, a + 1);
        }
        // what's there already: the source part, or every MIDI part in the song
        {
            const juce::ScopedLock sl (ctx.project.lock);
            const int srcId = usesSource (mode) ? source.getSelectedId() : 0;
            for (auto& t : ctx.project.tracks)
            {
                if (t->type != Track::Type::Instrument || (srcId != 0 && t->id != srcId)) continue;
                if (hasProposal && applied && std::find (applierCreated.begin(), applierCreated.end(), t->id) != applierCreated.end()) continue;
                for (auto& c : t->clips)
                {
                    if (c->type != Clip::Type::Midi) continue;
                    for (auto& n : c->notes)
                    {
                        if (n.start >= c->lengthBeats) continue;
                        Note x; x.pitch = n.pitch; x.start = c->startBeat + n.start; x.length = n.length; x.velocity = n.velocity;
                        if (x.start + x.length >= m.from && x.start < m.to && m.ghost.size() < 20000) m.ghost.push_back (x);
                    }
                }
            }
        }
        if (session != nullptr)
            for (auto& c : session->chords) m.chords.push_back ({ c.beat, c.chord.name (session->key.flatsPreferred()) });
        else
            for (auto& [beat, sym] : ctx.project.chordSymbols) if (sym != "-") m.chords.push_back ({ beat, sym });
        if (! hasProposal)
            m.empty = usesSource (mode) && source.getNumItems() == 0 ? "This mode works on a MIDI part: record or draw one first."
                                                                    : "Press ADD FLAVOUR. The new part is drawn here before anything is added to the song.";
        roll.setModel (std::move (m));
        repaint (infoStrip.getUnion (notesArea));
    }

    void deleteNotes (const std::vector<int>& idx)
    {
        if (! hasProposal || applied) { setStatus (status, "Added parts are edited in the piano roll like any other MIDI."); return; }
        // the indices are into the shown parts' notes, in order
        std::set<int> kill (idx.begin(), idx.end());
        int k = 0, removed = 0;
        for (auto& p : proposal.parts)
        {
            if (! (p.alternative < 0 || p.alternative == alternative)) continue;
            std::vector<Note> keep;
            for (auto& n : p.notes) { if (kill.count (k++)) ++removed; else keep.push_back (n); }
            p.notes = std::move (keep);
        }
        previewStale = true;
        stopOurPreview();
        refreshRoll();
        setStatus (Status::PreviewReady, juce::String (removed) + " note" + (removed == 1 ? "" : "s") + " removed from the proposal. Play renders the preview again.");
    }

    // ------------------------------------------------------------------ preview playback
    AudioDataPtr currentPreview() const
    {
        if (! listenB || prevB.empty()) return prevA;
        return prevB[(size_t) juce::jlimit (0, (int) prevB.size() - 1, alternative < 0 ? 0 : alternative)];
    }

    bool ourPreviewPlaying() const { return playing && ctx.engine.getPreviewPosition() >= 0; }

    void togglePlay()
    {
        if (ourPreviewPlaying()) { stopOurPreview(); updateButtons(); return; }
        if (! hasProposal) { setStatus (status, "Nothing to preview yet: press ADD FLAVOUR."); return; }
        if (applied) { ctx.engine.isPlaying() ? ctx.engine.stop() : ctx.engine.play(); return; }   // it's in the song now: the transport plays it
        if (previewStale) { renderAgain(); return; }
        startPreview (0);
    }

    void startPreview (double atSample)
    {
        auto d = currentPreview();
        if (d == nullptr) return;
        if (ctx.engine.isPlaying()) ctx.engine.stop();
        ctx.engine.preview (d, atSample);
        playing = true;
        startTimerHz (30);
        updateButtons();
    }

    void stopOurPreview()
    {
        if (playing) ctx.engine.stopPreview();
        playing = false;
        roll.setCursor (-1);
        if (! busy()) stopTimer();
    }

    void timerCallback() override
    {
        if (busy())
        {
            Look::setProgress (flavour, job->progress.load());
            const auto st = job->status.load();
            if (st != status) { status = st; updateButtons(); }
            repaint (statusArea);
            return;
        }
        if (playing)
        {
            const double pos = ctx.engine.getPreviewPosition();
            if (pos < 0) { playing = false; roll.setCursor (-1); stopTimer(); updateButtons(); return; }
            auto d = currentPreview();
            const double sec = d != nullptr ? pos / d->sampleRate : 0;
            roll.setCursor (ctx.project.beatAt (ctx.project.secondsAt (previewFrom) + sec));
            return;
        }
        stopTimer();
    }

    void toggleAB()
    {
        if (applied)
        {
            applier.showB (! applier.isShowingB(), ctx.project);
            listenB = applier.isShowingB();
            setStatus (Status::Added, listenB ? "B: the song with the new part." : "A: the song as it was (the new part muted, the original back).");
            return;
        }
        if (! hasProposal) return;
        const bool wasPlaying = ourPreviewPlaying() && ! previewStale;
        auto from = currentPreview();
        const double sec = wasPlaying && from != nullptr ? ctx.engine.getPreviewPosition() / from->sampleRate : 0;
        listenB = ! listenB;
        if (wasPlaying) { auto to = currentPreview(); startPreview (to != nullptr ? sec * to->sampleRate : 0); }
        setStatus (Status::PreviewReady, listenB ? "B: with the new part." : "A: without it.");
    }

    void pickAlternative (int i)
    {
        if (applied || ! hasProposal) return;
        const bool wasPlaying = ourPreviewPlaying();
        const double pos = wasPlaying ? ctx.engine.getPreviewPosition() : 0;
        alternative = i;
        for (int k = 0; k < takes.size(); ++k) takes[k]->setToggleState (k == i, juce::dontSendNotification);
        refreshRoll();
        if (wasPlaying && ! previewStale) startPreview (pos);
        setStatus (Status::PreviewReady, "Variation " + juce::String (i + 1) + " of " + juce::String (proposal.numAlternatives()) + ".");
    }

    // ------------------------------------------------------------------ the job
    bool busy() const { return job != nullptr && job->isThreadRunning(); }

    Request buildRequest (juce::String& problem) const
    {
        Request r;
        r.mode = mode;
        const int iid = instrument.getSelectedId();
        r.instrument = iid == 2 ? "copy" : iid >= 10 && iid - 10 < (int) instruments().size() ? instruments()[(size_t) (iid - 10)].id : juce::String ("auto");
        static const char* partIds[] = { "auto", "bass", "chords", "pad", "arp", "melody", "counter", "drums", "piano" };
        r.part = usesSource (mode) ? juce::String ("auto") : juce::String (partIds[juce::jlimit (0, 8, part.getSelectedId() - 1)]);
        const auto [a, b] = regionBeats();
        r.startBeat = a; r.endBeat = b;
        r.expression = knobs[0]->get(); r.complexity = knobs[1]->get(); r.density = knobs[2]->get(); r.humanFeel = knobs[3]->get();
        r.improvise = improvise.getToggleState() && ! usesSource (mode);
        r.direction = direction.getText().trim();
        if (usesLyrics (mode)) r.lyrics = lyrics.getText().trim();
        r.emotion = usesEmotion (mode) && emotion.getSelectedId() >= 2 ? juce::String (emotions[emotion.getSelectedId() - 2]) : juce::String ("auto");
        r.variations = 3;
        r.seed = freshTake.getToggleState() ? (juce::int64) (juce::Random::getSystemRandom().nextInt (1 << 30)) + 2 : 1;
        r.replaceSource = replaceSource.getToggleState();
        if (usesSource (mode))
        {
            r.sourceTrackId = source.getSelectedId();
            const juce::ScopedLock sl (ctx.project.lock);
            if (auto t = ctx.project.findTrack (r.sourceTrackId))
            {
                r.sourceInstrument = t->instrument != nullptr ? t->instrument->type : juce::String();
                for (auto& c : t->clips)
                {
                    if (c->type != Clip::Type::Midi) continue;
                    for (auto& n : c->notes)
                    {
                        const double at = c->startBeat + n.start;
                        if (at >= a && at < b && n.start < c->lengthBeats) { Note x; x.pitch = n.pitch; x.start = at; x.length = n.length; x.velocity = n.velocity; x.lyric = n.lyric; r.sourceNotes.push_back (x); }
                    }
                }
            }
            if (r.sourceTrackId == 0) problem = "Pick the MIDI part to " + juce::String (mode == Mode::Humanise ? "humanise" : "vary") + " (Source track).";
            else if (r.sourceNotes.empty()) problem = "The source track plays nothing in this region.";
        }
        if (mode == Mode::Interpret && r.lyrics.isEmpty() && r.direction.isEmpty())
            problem = "Interpret plays from lyrics or direction: write some lyrics (or a few words of direction) first.";
        return r;
    }

    void flavourClicked()
    {
        if (busy()) { cancelJob(); return; }
        if (hasProposal && ! applied) { addToSong(); return; }
        start (false);
    }

    void start (bool analyseOnly, std::function<void()> then = {})
    {
        if (busy()) return;
        juce::String problem;
        Job::Input in;
        in.analyseOnly = analyseOnly;
        if (! analyseOnly)
        {
            in.request = buildRequest (problem);
            if (problem.isNotEmpty()) { setStatus (Status::Error, problem); return; }
        }
        if (ctx.project.getEndBeat() <= 0 && ctx.project.tracks.empty()) { setStatus (Status::Error, u8s ("The song is empty: limón con sal plays along with something.")); return; }
        if (applied) { applier.forget(); applied = false; applierCreated.clear(); }
        discardProposal();
        in.session = sessionStale() ? nullptr : session;
        launch (std::move (in), std::move (then));
    }

    void launch (Job::Input in, std::function<void()> then)
    {
        stopOurPreview();
        pendingAfterJob = std::move (then);
        juce::String why;
        auto provider = makeProvider (why);
        if (why.isNotEmpty()) statusDetail = why;
        job = std::make_unique<Job> (ctx.project, ctx.engine.getSampleRate(), std::move (provider), std::move (in));
        juce::Component::SafePointer<Panel> safe (this);
        job->onDone = [safe] { if (safe != nullptr) safe->jobDone(); };
        status = job->input().session != nullptr || job->input().renderOnly ? Status::Composing : Status::Analysing;
        statusDetail = {};
        job->startThread (juce::Thread::Priority::normal);
        Look::setProgress (flavour, 0.0);
        startTimerHz (15);
        updateButtons();
        repaint (statusArea);
    }

    void cancelJob()
    {
        if (job == nullptr) return;
        job->signalThreadShouldExit();
        flavour.setButtonText ("CANCELLING...");
        flavour.setEnabled (false);
    }

    void jobDone()
    {
        if (job == nullptr) return;
        auto j = std::move (job);
        j->stopThread (5000);
        stopTimer();
        Look::setProgress (flavour, -1.0);
        if (j->session != nullptr && j->session != session)
        {
            session = j->session;
            staleKnown = false;
            refreshRegions();
            repaint();
        }
        if (j->cancelled) { pendingAfterJob = nullptr; setStatus (Status::Cancelled, "Stopped. Nothing was added."); refreshRoll(); return; }
        if (! j->ok) { pendingAfterJob = nullptr; setStatus (Status::Error, j->error.isNotEmpty() ? j->error : juce::String ("Something went wrong.")); refreshRoll(); return; }
        if (j->input().analyseOnly)
        {
            setStatus (Status::Ready, "The song has been analysed.");
            if (auto then = std::move (pendingAfterJob)) then();
            return;
        }
        proposal = j->perf;
        jobNotes = j->notes;
        prevA = j->a; prevB = j->b;
        previewFrom = j->fromBeat; previewTo = j->toBeat;
        hasProposal = true; previewStale = false;
        if (! j->input().renderOnly) { alternative = proposal.numAlternatives() > 0 ? 0 : -1; listenB = true; }
        for (int k = 0; k < takes.size(); ++k)
        {
            takes[k]->setVisible (k < proposal.numAlternatives());
            takes[k]->setToggleState (k == alternative, juce::dontSendNotification);
        }
        layoutChanged();
        refreshRoll();
        const int notes = (int) shownNotes();
        setStatus (Status::PreviewReady, juce::String (notes) + " notes" + (proposal.numAlternatives() > 0 ? ", " + juce::String (proposal.numAlternatives()) + " variations" : juce::String())
                   + ". Play to hear it in the song; ADD TO SONG when you like it.");
        if (j->input().imported) { jobNotes.addArray (jobNotesPending); jobNotesPending.clear(); }
        if (j->input().renderOnly) startPreview (0);
    }

    size_t shownNotes() const { size_t n = 0; for (auto* p : shownParts()) n += p->notes.size(); return n; }

    void renderAgain()
    {
        Job::Input in;
        in.renderOnly = true;
        in.performance = proposal;
        in.keepA = prevA;
        in.session = session;
        launch (std::move (in), {});
    }

    void addToSong()
    {
        stopOurPreview();
        if (previewStale && shownNotes() == 0) { setStatus (Status::Error, "Every note was removed: nothing to add."); return; }
        auto v = validate (proposal, ctx.project);
        if (v.accepted.empty())
        {
            setStatus (Status::Error, (v.rejected.isEmpty() ? juce::String ("It no longer fits the song.") : v.rejected[0]) + " Press ADD FLAVOUR for a new take.");
            return;
        }
        juce::String err;
        if (! applier.apply (v.accepted, alternative, ctx.project, ctx.engine, err)) { setStatus (Status::Error, err); return; }
        applied = true;
        applierCreated = applier.createdTracks();
        listenB = true;
        juce::StringArray names;
        for (int id : applierCreated) if (auto t = ctx.project.findTrack (id)) names.add ("\"" + t->name + "\"");
        refreshRoll();
        setStatus (Status::Added, "Added " + names.joinIntoString (", ") + " as MIDI. Undo takes it out; A/B compares.");
    }

    void undoClicked()
    {
        if (applied)
        {
            if (! applier.canUndo (ctx.project)) { setStatus (Status::Added, "The song was edited since: use Edit > Undo in RENASOUND."); return; }
            applier.undo (ctx.project);
            applied = false; applierCreated.clear();
            listenB = true;
            refreshRoll();
            setStatus (Status::PreviewReady, "Taken out: the song is as it was. The proposal is still here (ADD TO SONG puts it back).");
            return;
        }
        if (hasProposal) { discardProposal(); setStatus (Status::Ready, "Proposal discarded."); }
    }

    void discardProposal()
    {
        stopOurPreview();
        hasProposal = false; previewStale = false;
        proposal = {}; prevA = nullptr; prevB.clear(); jobNotes.clear();
        alternative = -1;
        for (auto* t : takes) t->setVisible (false);
        layoutChanged();
        refreshRoll();
        updateButtons();
    }

    void settingsChanged()
    {
        if (busy()) return;
        if (part.getSelectedId() > 1) partChosen = true;
        if (hasProposal && ! applied) setStatus (Status::PreviewReady, "Settings changed: New take plays them; ADD TO SONG adds the take you hear.");
        if (usesSource (mode)) refreshRoll();
    }

    void updateButtons()
    {
        const bool b = busy();
        if (b) flavour.setButtonText (job != nullptr && job->threadShouldExit() ? "CANCELLING..." : status == Status::Composing ? "COMPOSING... (CANCEL)" : "ANALYSING... (CANCEL)");
        else flavour.setButtonText (hasProposal && ! applied ? "ADD TO SONG" : "ADD FLAVOUR");
        flavour.setEnabled (! (b && job != nullptr && job->threadShouldExit()));
        flavour.setTooltip (b ? "Click to stop" : hasProposal && ! applied ? "Add the take you hear to the song, as new MIDI tracks (one undo step)" : "Let the musician play: it listens to the song, then proposes a part. Nothing is added yet.");
        ab.setEnabled (! b && hasProposal);
        ab.setButtonText (applied ? (applier.isShowingB() ? "A / [B]" : "[A] / B") : (listenB ? "A / [B]" : "[A] / B"));
        undo.setEnabled (! b && (applied ? applier.canUndo (ctx.project) : hasProposal));
        undo.setButtonText (applied ? "Undo" : "Discard");
        undo.setTooltip (applied ? "Take the added part out again (the original tracks are untouched)" : "Throw this proposal away");
        playButton.setEnabled (! b && hasProposal);
        playButton.setButtonText (ourPreviewPlaying() ? "Stop" : "Play");
        newTake.setEnabled (! b);
        exportPerf.setEnabled (hasProposal && ! b);
        exportSession.setEnabled (! b);
        importPerf.setEnabled (! b);
        for (auto* t : takes) t->setEnabled (! b && ! applied);
        for (auto* mb : modeButtons) if (! mb->getProperties()["lcsDisabledMode"]) mb->setEnabled (! b);
    }

    void changeListenerCallback (juce::ChangeBroadcaster*) override
    {
        // the song was edited (anywhere in RENASOUND): lists and the Undo button follow
        staleKnown = false;
        if (! isShowing()) return;
        if (usesSource (mode) && ! busy()) refreshSources();
        updateButtons();
        if (! hasProposal) refreshRoll();
        repaint (header);
    }

    // ------------------------------------------------------------------ JSON exchange
    juce::File defaultFolder() const
    {
        auto f = ctx.project.file;
        return f.existsAsFile() ? f.getParentDirectory() : juce::File::getSpecialLocation (juce::File::userDocumentsDirectory);
    }
    juce::String baseName() const
    {
        auto f = ctx.project.file;
        return f.existsAsFile() ? f.getFileNameWithoutExtension() : juce::String ("song");
    }

    void exportSessionJson()
    {
        if (sessionStale() || session == nullptr)
        {
            start (true, [this] { exportSessionJson(); });
            return;
        }
        juce::String problem;
        const auto req = buildRequest (problem);
        juce::DynamicObject::Ptr o = new juce::DynamicObject();
        o->setProperty ("format", "limon.exchange/1");
        o->setProperty ("about", juce::String::fromUTF8 ("A RENASOUND song analysed by limón con sal. Answer with a JSON file in the limon.performance/1 format "
                                 "(see docs/LimonConSal.md): parts with an instrument id from 'instruments', and MIDI notes in song beats. "
                                 "Set basedOn to session.fingerprint. RENASOUND checks the file and previews it before anything is added."));
        o->setProperty ("session", session->toVar());
        o->setProperty ("request", req.toVar());
        juce::Array<juce::var> ins;
        for (auto& i : instruments())
        {
            juce::DynamicObject::Ptr x = new juce::DynamicObject();
            x->setProperty ("id", i.id); x->setProperty ("name", i.name); x->setProperty ("low", i.low); x->setProperty ("high", i.high);
            x->setProperty ("goodFor", i.goodFor.joinIntoString (", "));
            ins.add (juce::var (x.get()));
        }
        o->setProperty ("instruments", ins);
        saveText (juce::JSON::toString (juce::var (o.get())), baseName() + " - limon session.json", "Session and request saved.");
    }

    void exportPerformanceJson()
    {
        if (! hasProposal) return;
        saveText (proposal.toJson(), baseName() + " - limon performance.json", "Performance saved.");
    }

    void saveText (const juce::String& text, const juce::String& name, const juce::String& done)
    {
        chooser = std::make_unique<juce::FileChooser> (u8s ("Where should limón con sal save it?"), defaultFolder().getChildFile (name), "*.json");
        juce::Component::SafePointer<Panel> safe (this);
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                              [safe, text, done] (const juce::FileChooser& fc)
        {
            if (safe == nullptr) return;
            auto f = fc.getResult();
            if (f == juce::File()) return;
            if (f.replaceWithText (text)) safe->setStatus (safe->status == Status::Error ? Status::Ready : safe->status, done + " " + f.getFileName());
            else safe->setStatus (Status::Error, "Couldn't write " + f.getFullPathName());
        });
    }

    void importPerformanceJson()
    {
        chooser = std::make_unique<juce::FileChooser> ("Open a limon.performance/1 file", defaultFolder(), "*.json");
        juce::Component::SafePointer<Panel> safe (this);
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe] (const juce::FileChooser& fc)
        {
            if (safe == nullptr) return;
            auto f = fc.getResult();
            if (! f.existsAsFile()) return;
            safe->importFile (f);
        });
    }

    void importFile (const juce::File& f)
    {
        if (f.getSize() > 32 * 1024 * 1024) { setStatus (Status::Error, "That file is too big for a performance."); return; }
        auto v = juce::JSON::parse (f.loadFileAsString());
        if (v.isObject() && v.hasProperty ("performance")) v = v["performance"];   // an assistant may wrap it
        juce::StringArray problems;
        auto perf = Performance::fromVar (v, problems);
        if (perf.empty()) { setStatus (Status::Error, "No playable parts in " + f.getFileName() + (problems.isEmpty() ? juce::String() : ": " + problems[0])); return; }
        if (applied) { applier.forget(); applied = false; applierCreated.clear(); }
        discardProposal();
        Job::Input in;
        in.imported = true;
        in.performance = perf;
        in.session = sessionStale() ? nullptr : session;
        launch (std::move (in), {});
        jobNotesPending = problems;
    }

    AppContext& ctx;
    ProviderSettings settings;
    juce::String intentText;
    juce::Rectangle<int> intentArea;
    static constexpr const char* emotions[] = { "tender", "melancholic", "hopeful", "joyful", "intense", "dark", "dreamy", "romantic", "angry", "playful", "nostalgic", "epic" };

    Mode mode = Mode::Compose;
    std::vector<Mode> modeOf;
    juce::OwnedArray<juce::TextButton> modeButtons;
    Roll roll;
    juce::TextButton playButton { "Play" }, newTake { "New take" };
    juce::OwnedArray<juce::TextButton> takes;
    juce::OwnedArray<Knob> knobs;
    juce::ComboBox instrument, part, region, source, emotion;
    juce::TextEditor fromBar, toBar, direction, lyrics;
    juce::TextButton lyricsHeader, advancedHeader;
    juce::ToggleButton replaceSource, freshTake, improvise, providerOn;
    juce::ComboBox providerKind, providerModel;
    juce::TextEditor providerEndpoint, providerKey;
    juce::TextButton saveKey { "Save key" }, forgetKey { "Forget" }, testProvider { "Test connection" };
    std::unique_ptr<juce::Thread> tester;
    juce::String testResult;
    juce::TextButton exportSession { "Export session..." }, importPerf { "Import performance..." }, exportPerf { "Export performance..." };
    juce::TextButton ab { "A / B" }, flavour { "ADD FLAVOUR" }, undo { "Undo" };
    bool lyricsOpen = false, advancedOpen = false, partChosen = false, modeSet = false;
    mutable bool stale = false, staleKnown = false;

    juce::Rectangle<int> header, infoStrip, notesArea, regionInfo, statusArea, providerLine;
    std::vector<juce::Rectangle<int>> plates;
    std::vector<std::pair<juce::Rectangle<int>, juce::String>> captions;
    int layoutHeight = 820;

    Status status = Status::Ready;
    juce::String statusDetail;

    std::unique_ptr<Job> job;
    std::function<void()> pendingAfterJob;
    std::shared_ptr<const Session> session;
    Performance proposal;
    juce::StringArray jobNotes, jobNotesPending;
    bool hasProposal = false, previewStale = false, applied = false, listenB = true, playing = false;
    int alternative = -1;
    AudioDataPtr prevA;
    std::vector<AudioDataPtr> prevB;
    double previewFrom = 0, previewTo = 16;
    Applier applier;
    std::vector<int> applierCreated;
    std::unique_ptr<juce::FileChooser> chooser;

    friend class Shell;
};

// =============================================================================
//  The window's content: the panel in a viewport, so a small window scrolls
// =============================================================================
class Shell : public juce::Component
{
public:
    explicit Shell (AppContext& c) : panel (c)
    {
        viewport.setViewedComponent (&panel, false);
        viewport.setScrollBarsShown (true, false);
        viewport.setScrollBarThickness (9);
        addAndMakeVisible (viewport);
        panel.onHeightChange = [this] { resized(); };
        setSize (760, 820);
    }
    void resized() override
    {
        viewport.setBounds (getLocalBounds());
        // the layout's height depends on the width only; leave room for the scroll bar when it will be needed
        int w = getWidth();
        panel.setSize (w, juce::jmax (1, panel.getHeight()));
        if (panel.idealHeight() > getHeight()) { w -= viewport.getScrollBarThickness(); panel.setSize (w, panel.getHeight()); }
        panel.setSize (w, juce::jmax (panel.idealHeight(), getHeight()));
    }
    void paint (juce::Graphics& g) override { g.fillAll (col::obsidian); }
    Panel panel;

private:
    juce::Viewport viewport;
};

// =============================================================================
LcsWindow::LcsWindow (AppContext& ctx)
    : juce::DocumentWindow (u8s ("limón con sal."), col::obsidian, juce::DocumentWindow::closeButton | juce::DocumentWindow::minimiseButton),
      look (std::make_unique<Look>())
{
    setUsingNativeTitleBar (true);
    auto* shell = new Shell (ctx);
    shell->setLookAndFeel (look.get());
    panel = &shell->panel;
    setContentOwned (shell, true);
    setResizable (true, false);
    setResizeLimits (620, 420, 1600, 1600);
    centreWithSize (760, 820);
    if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        if (d->userArea.getHeight() < 860) setSize (760, d->userArea.getHeight() - 60);   // small screens: it scrolls
    setVisible (true);
    panel->setActive (true);
}

LcsWindow::~LcsWindow()
{
    if (auto* c = getContentComponent()) c->setLookAndFeel (nullptr);
    clearContentComponent();   // the panel (and its thread) go before the look it uses
}

void LcsWindow::show()
{
    setVisible (true);
    toFront (true);
    panel->setActive (true);
}

void LcsWindow::closeButtonPressed()
{
    panel->setActive (false);   // its thread stops, the preview stops, no timers
    setVisible (false);
}

}
