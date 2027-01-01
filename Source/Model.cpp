#include "Model.h"
#include "SynthFx.h"

namespace rs
{

juce::Colour trackColourFor (int index)
{
    static const juce::uint32 colours[] = { 0xffff6b4a, 0xff3ec7a5, 0xff6c8cff, 0xffffc247,
                                            0xffd16bff, 0xff4ac1ff, 0xffff6fa8, 0xff9bd65a };
    return juce::Colour (colours[(size_t) index % std::size (colours)]);
}

// =============================================================================
AudioCache::AudioCache()
{
    formats.registerBasicFormats();
}

void AudioCache::relocate (const juce::File& from, const juce::File& to)
{
    const juce::ScopedLock sl (cacheLock);
    auto it = cache.find (from.getFullPathName());
    if (it == cache.end()) return;
    auto data = it->second;
    cache.erase (it);
    const_cast<AudioData&> (*data).file = to;   // the cache made it; only its name changes
    cache[to.getFullPathName()] = data;
}

// ---- automation ranges ----
std::vector<AutomationPoint> AutomationLane::copyRange (double from, double to) const
{
    std::vector<AutomationPoint> out;
    if (points.empty() || to <= from) return out;
    auto segmentAt = [this] (double b) -> const AutomationPoint*
    {
        const AutomationPoint* s = nullptr;
        for (auto& p : points) { if (p.beat > b) break; s = &p; }
        return s;
    };
    AutomationPoint first { 0.0, valueAt (from) };
    if (auto* s = segmentAt (from)) first.step = s->step;
    out.push_back (first);
    for (auto& p : points)
        if (p.beat > from + 1.0e-9 && p.beat < to - 1.0e-9) { auto q = p; q.beat -= from; out.push_back (q); }
    out.push_back ({ to - from, valueAt (to) });
    return out;
}

void AutomationLane::clearRange (double from, double to)
{
    if (points.empty() || to <= from) return;
    const float vFrom = valueAt (from), vTo = valueAt (to);
    bool before = false, after = false;
    for (auto& p : points) { before = before || p.beat < from - 1.0e-9; after = after || p.beat > to + 1.0e-9; }
    points.erase (std::remove_if (points.begin(), points.end(), [&] (auto& p) { return p.beat >= from - 1.0e-9 && p.beat <= to + 1.0e-9; }), points.end());
    if (before) points.push_back ({ from, vFrom });
    if (after) points.push_back ({ to, vTo });
    sortPoints();
}

void AutomationLane::pasteRange (double at, const std::vector<AutomationPoint>& shape, double length)
{
    if (shape.empty()) return;
    constexpr double eps = 1.0e-3;
    const double end = at + juce::jmax (length, shape.back().beat);
    const bool had = ! points.empty();
    const float vFrom = had ? valueAt (at) : 0.0f, vTo = had ? valueAt (end) : 0.0f;
    bool before = false, after = false;
    for (auto& p : points) { before = before || p.beat < at - eps; after = after || p.beat > end + eps; }
    points.erase (std::remove_if (points.begin(), points.end(), [&] (auto& p) { return p.beat >= at - eps && p.beat <= end + eps; }), points.end());
    if (before && at - eps > 0.0) points.push_back ({ at - eps, vFrom });   // up to here, as it was
    for (auto p : shape) { p.beat += at; points.push_back (p); }
    if (after) points.push_back ({ end + eps, vTo });                         // and on from here
    sortPoints();
}

void AutomationLane::thin (float tolerance)
{
    if (points.size() < 3) return;
    for (size_t i = 1; i + 1 < points.size();)
    {
        const auto& a = points[i - 1];
        const auto& b = points[i];
        const auto& c = points[i + 1];
        const bool plain = ! a.step && ! b.step && std::abs (a.curve) < 1.0e-3f && std::abs (b.curve) < 1.0e-3f;
        const double t = (b.beat - a.beat) / juce::jmax (1.0e-9, c.beat - a.beat);
        const float line = a.value + (c.value - a.value) * (float) t;
        if (plain && std::abs (line - b.value) < tolerance) points.erase (points.begin() + (long) i);
        else ++i;
    }
}

namespace autoops
{
    std::vector<Piece> copy (const Track& t, double from, double to)
    {
        std::vector<Piece> out;
        for (auto& lane : t.automation)
        {
            if (lane.points.empty()) continue;
            bool inside = false;
            for (auto& p : lane.points) inside = inside || (p.beat >= from - 1.0e-9 && p.beat <= to + 1.0e-9);
            // a lane with nothing happening under the clip has nothing to take along
            if (! inside && std::abs (lane.valueAt (from) - lane.valueAt (to)) < 1.0e-6f) continue;
            out.push_back ({ lane.getId(), lane.copyRange (from, to) });
        }
        return out;
    }

    bool anyIn (const Track& t, double from, double to)
    {
        for (auto& lane : t.automation)
            for (auto& p : lane.points) if (p.beat >= from - 1.0e-9 && p.beat <= to + 1.0e-9) return true;
        return false;
    }

    void clear (Track& t, double from, double to)
    {
        for (auto& lane : t.automation) lane.clearRange (from, to);
    }

    void paste (Track& t, const std::vector<Piece>& pieces, double at, double length, bool sameTrack)
    {
        for (auto& piece : pieces)
        {
            AutomationLane* lane = nullptr;
            for (auto& l : t.automation) if (l.getId() == piece.laneId) lane = &l;
            if (lane == nullptr)
            {
                if (! sameTrack && ! movesBetweenTracks (piece.laneId)) continue;
                t.automation.push_back (AutomationLane::fromId (piece.laneId));
                lane = &t.automation.back();
                lane->visible = true;
            }
            lane->pasteRange (at, piece.points, length);
        }
    }
}

bool AudioCache::isHeld (const juce::File& f) const
{
    const juce::ScopedLock sl (cacheLock);
    auto it = cache.find (f.getFullPathName());
    return it != cache.end() && it->second.use_count() > 1;
}

AudioDataPtr AudioCache::load (const juce::File& f)
{
    const juce::ScopedLock sl (cacheLock);
    const auto key = f.getFullPathName();

    if (auto it = cache.find (key); it != cache.end())
        return it->second;

    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (f));
    if (reader == nullptr || reader->lengthInSamples <= 0)
        return nullptr;

    auto data = std::make_shared<AudioData>();
    data->file = f;
    data->sampleRate = reader->sampleRate;
    const auto len = (int) std::min<juce::int64> (reader->lengthInSamples, (juce::int64) (std::numeric_limits<int>::max() / 2));
    data->buffer.setSize (2, len);
    reader->read (&data->buffer, 0, len, 0, true, true);
    if (reader->numChannels == 1)
        data->buffer.copyFrom (1, 0, data->buffer, 0, 0, len);

    // waveform overview
    const int numPeaks = len / AudioData::peakBlock + 1;
    data->peaks.resize ((size_t) numPeaks * 2);
    for (int p = 0; p < numPeaks; ++p)
    {
        const int s0 = p * AudioData::peakBlock;
        const int n  = juce::jmin (AudioData::peakBlock, len - s0);
        float lo = 0, hi = 0;
        for (int ch = 0; ch < 2 && n > 0; ++ch)
        {
            auto r = data->buffer.findMinMax (ch, s0, n);
            lo = juce::jmin (lo, r.getStart());
            hi = juce::jmax (hi, r.getEnd());
        }
        data->peaks[(size_t) p * 2]     = lo;
        data->peaks[(size_t) p * 2 + 1] = hi;
    }

    cache[key] = data;
    return data;
}

// =============================================================================
static std::atomic<int> nextFxUid { 1 };
FxSlot::FxSlot() : uid (nextFxUid++) {}

juce::String AutomationLane::getId() const
{
    switch (kind)
    {
        case Kind::Volume:     return "volume";
        case Kind::Pan:        return "pan";
        case Kind::Effect:     return "fx:" + juce::String (fxUid) + ":" + juce::String (paramIndex);
        case Kind::Instrument: return "inst:" + juce::String (paramIndex);
        case Kind::Channel:    return channelId (paramIndex);
    }
    return "volume";
}

AutomationLane AutomationLane::fromId (const juce::String& id)
{
    AutomationLane l;
    if (id == "pan") l.kind = Kind::Pan;
    for (int i = 0; i < numChannelParams; ++i)
        if (id == channelId (i)) { l.kind = Kind::Channel; l.paramIndex = i; }
    else if (id.startsWith ("fx:"))
    {
        l.kind = Kind::Effect;
        l.fxUid = id.fromFirstOccurrenceOf (":", false, false).upToFirstOccurrenceOf (":", false, false).getIntValue();
        l.paramIndex = id.fromLastOccurrenceOf (":", false, false).getIntValue();
    }
    else if (id.startsWith ("inst:"))
    {
        l.kind = Kind::Instrument;
        l.paramIndex = id.fromLastOccurrenceOf (":", false, false).getIntValue();
    }
    return l;
}

juce::AudioProcessorParameter* Track::getAutomationParameter (const AutomationLane& lane) const
{
    juce::AudioProcessor* proc = nullptr;
    if (lane.kind == AutomationLane::Kind::Effect)
        if (auto* f = findFx (lane.fxUid)) proc = f->processor.get();
    if (lane.kind == AutomationLane::Kind::Instrument && instrument != nullptr)
        proc = instrument->processor.get();
    if (proc == nullptr) return nullptr;
    const auto& params = proc->getParameters();
    return lane.paramIndex >= 0 && lane.paramIndex < params.size() ? params[lane.paramIndex] : nullptr;
}

Track::Track() = default;

Project::Project (AudioCache& c) : audioCache (c)
{
    master = std::make_shared<Track>();
    master->isMaster = true;
    master->id = -100;   // never a real track id (and -1 means "no selection")
    master->name = "Master";
    master->colour = juce::Colour (0xffd8a96e);
    master->externalFx = &masterFx;
}

TrackPtr Project::addTrack (Track::Type type)
{
    auto t = std::make_shared<Track>();
    t->type = type;

    {
        const juce::ScopedLock sl (lock);
        t->id = nextId++;
        int countOfType = 1;
        for (auto& existing : tracks)
            if (existing->type == type) ++countOfType;
        t->name = (type == Track::Type::Audio ? "Audio " : "Instrument ") + juce::String (countOfType);
        t->colour = trackColourFor ((int) tracks.size());
        if (type == Track::Type::Instrument)
        {
            t->autoName = true;   // takes the instrument's name
            t->synth = std::make_unique<RenaSynth>();
            if (onTrackCreated) onTrackCreated (*t);
            if (createFx)   // every new instrument track starts with RENASYNTH
            {
                juce::String err;
                t->instrument = createFx ("builtin:synth", nullptr, err);
            }
        }
        tracks.push_back (t);
    }
    changed();
    return t;
}

int Project::duplicateTrack (int trackId, int insertIndex)
{
    auto root = toXml();
    if (root == nullptr) return -1;
    juce::XmlElement* original = nullptr;
    int originalIndex = 0, index = 0;
    for (auto* te : root->getChildWithTagNameIterator ("TRACK"))
    {
        if (te->getIntAttribute ("id") == trackId) { original = te; originalIndex = index; }
        ++index;
    }
    if (original == nullptr) return -1;

    auto* copy = new juce::XmlElement (*original);
    int next = nextId;
    const int newTrackId = next++;
    copy->setAttribute ("id", newTrackId);
    copy->setAttribute ("autoName", false);
    copy->setAttribute ("armed", false);
    copy->setAttribute ("solo", false);
    {
        // "Bass" -> "Bass 2", "Bass 2" -> "Bass 3"... skipping names already taken
        auto base = original->getStringAttribute ("name");
        int n = 2;
        if (auto tail = base.fromLastOccurrenceOf (" ", false, false); tail.containsOnly ("0123456789") && tail.isNotEmpty())
        {
            n = tail.getIntValue() + 1;
            base = base.upToLastOccurrenceOf (" ", false, false);
        }
        auto taken = [&] (const juce::String& nm) { for (auto& t : tracks) if (t->name == nm) return true; return false; };
        while (taken (base + " " + juce::String (n))) ++n;
        copy->setAttribute ("name", base + " " + juce::String (n));
    }
    // fresh effect ids, and the automation that points at them follows
    std::map<int, int> uidMap;
    for (auto* fe : copy->getChildIterator())
        if (fe->hasTagName ("FX") || fe->hasTagName ("INSTRUMENT"))
        {
            const int old = fe->getIntAttribute ("uid", 0);
            const int fresh = nextFxUid++;
            if (old > 0) uidMap[old] = fresh;
            fe->setAttribute ("uid", fresh);
        }
    for (auto* ae : copy->getChildWithTagNameIterator ("AUTOMATION"))
    {
        auto lane = AutomationLane::fromId (ae->getStringAttribute ("param"));
        if (uidMap.count (lane.fxUid)) { lane.fxUid = uidMap[lane.fxUid]; ae->setAttribute ("param", lane.getId()); }
    }
    for (auto* ce : copy->getChildWithTagNameIterator ("CLIP"))
        ce->setAttribute ("id", next++);

    const int at = insertIndex < 0 ? originalIndex + 1 : juce::jlimit (0, index, insertIndex);
    // put it before the at-th TRACK element (or after the last one)
    juce::XmlElement* before = nullptr;
    juce::XmlElement* lastTrack = nullptr;
    int k = 0;
    for (auto* te : root->getChildWithTagNameIterator ("TRACK"))
    {
        if (k++ == at) before = te;
        lastTrack = te;
    }
    auto indexOf = [&root] (const juce::XmlElement* e) { int i = 0; for (auto* c : root->getChildIterator()) { if (c == e) return i; ++i; } return i; };
    const int childIndex = before != nullptr ? indexOf (before) : indexOf (lastTrack) + 1;
    root->insertChildElement (copy, childIndex);
    {
        const juce::ScopedLock sl (lock);
        nextId = next;
    }
    fromXml (*root);
    {
        const juce::ScopedLock sl (lock);
        nextId = juce::jmax (nextId, next);
    }
    return newTrackId;
}

void Project::moveTrack (int trackId, int newIndex)
{
    {
        const juce::ScopedLock sl (lock);
        auto it = std::find_if (tracks.begin(), tracks.end(), [trackId] (auto& t) { return t->id == trackId; });
        if (it == tracks.end()) return;
        auto keep = *it;
        if (keep->isSubmix)
        {
            // a submix moves with its tracks
            std::vector<TrackPtr> group { keep };
            for (auto& t : tracks) if (t->submixId == keep->id && ! t->isSubmix) group.push_back (t);
            auto inGroup = [&] (const TrackPtr& t) { return std::find (group.begin(), group.end(), t) != group.end(); };
            // newIndex counts places in the list without this track: the track found there is where the group goes
            std::vector<TrackPtr> rest;
            for (auto& t : tracks) if (t != keep) rest.push_back (t);
            TrackPtr anchor;
            for (int i = juce::jlimit (0, (int) rest.size(), newIndex); i < (int) rest.size(); ++i)
                if (! inGroup (rest[(size_t) i])) { anchor = rest[(size_t) i]; break; }
            tracks.erase (std::remove_if (tracks.begin(), tracks.end(), inGroup), tracks.end());
            auto at = anchor != nullptr ? std::find (tracks.begin(), tracks.end(), anchor) : tracks.end();
            tracks.insert (at, group.begin(), group.end());
        }
        else
        {
            tracks.erase (it);
            tracks.insert (tracks.begin() + juce::jlimit (0, (int) tracks.size(), newIndex), keep);
            // a track moved among a submix's tracks joins it; moved out of the group, it leaves
            const int pos = (int) (std::find (tracks.begin(), tracks.end(), keep) - tracks.begin());
            const auto* above = pos > 0 ? tracks[(size_t) pos - 1].get() : nullptr;
            const auto* below = pos + 1 < (int) tracks.size() ? tracks[(size_t) pos + 1].get() : nullptr;
            int join = 0;
            if (above != nullptr && above->isSubmix) join = above->id;
            else if (above != nullptr && above->submixId != 0 && below != nullptr && below->submixId == above->submixId) join = above->submixId;
            else if (above != nullptr && above->submixId != 0 && keep->submixId == above->submixId) join = above->submixId;
            keep->submixId = join;
        }
    }
    changed();
}

void Project::placeTrackUnder (int trackId, int aboveTrackId)
{
    int above = -1, self = -1;
    {
        const juce::ScopedLock sl (lock);
        for (int i = 0; i < (int) tracks.size(); ++i)
        {
            if (tracks[(size_t) i]->id == aboveTrackId) above = i;
            if (tracks[(size_t) i]->id == trackId) self = i;
        }
    }
    if (above < 0 || self < 0 || self == above + 1) return;
    auto a = findTrack (aboveTrackId);
    // under a submix (or one of its tracks): below the whole group, so the new track doesn't join it by accident
    int at = above;
    if (a != nullptr && (a->isSubmix || a->submixId != 0))
    {
        const int group = a->isSubmix ? a->id : a->submixId;
        const juce::ScopedLock sl (lock);
        while (at + 1 < (int) tracks.size() && tracks[(size_t) at + 1]->id != trackId
               && (tracks[(size_t) at + 1]->submixId == group && ! tracks[(size_t) at + 1]->isSubmix)) ++at;
    }
    // moveTrack counts places without the moved track
    moveTrack (trackId, self < at ? at : at + 1);
}

void Project::relocateMedia (const std::vector<std::pair<juce::File, juce::File>>& moves)
{
    if (moves.empty()) return;
    for (auto& [from, to] : moves) audioCache.relocate (from, to);
    // the undo / redo states are project XML: the file names in them move too
    std::map<juce::String, juce::String> map;
    for (auto& [from, to] : moves) map[from.getFullPathName()] = to.getFullPathName();
    auto fix = [&map] (juce::String& state)
    {
        auto xml = juce::parseXML (state);
        if (xml == nullptr) return;
        bool any = false;
        std::function<void (juce::XmlElement&)> walk = [&] (juce::XmlElement& e)
        {
            if (e.hasAttribute ("file"))
                if (auto it = map.find (e.getStringAttribute ("file")); it != map.end()) { e.setAttribute ("file", it->second); any = true; }
            for (auto* c : e.getChildIterator()) walk (*c);
        };
        walk (*xml);
        if (any) state = xml->toString();
    };
    {
        const juce::ScopedLock sl (lock);
        for (auto& s : undoStack) fix (s);
        for (auto& s : redoStack) fix (s);
    }
    dirty = true;
    changed();
}

void Project::removeTrack (int trackId)
{
    {
        const juce::ScopedLock sl (lock);
        tracks.erase (std::remove_if (tracks.begin(), tracks.end(), [=] (auto& t) { return t->id == trackId; }), tracks.end());
        for (auto& t : tracks)
        {
            if (t->submixId == trackId) t->submixId = 0;   // a removed submix's tracks go straight to the master
            t->sends.erase (std::remove_if (t->sends.begin(), t->sends.end(), [=] (auto& s) { return s.returnId == trackId; }), t->sends.end());
        }
    }
    changed();
}

TrackPtr Project::submixOf (const Track& t) const
{
    if (t.submixId == 0 || t.isSubmix) return nullptr;
    for (auto& s : tracks) if (s->id == t.submixId && s->isGroup()) return s;
    return nullptr;
}

TrackPtr Project::addSubmix (const juce::String& name, int insertIndex)
{
    auto t = addTrack (Track::Type::Audio);
    {
        const juce::ScopedLock sl (lock);
        t->isSubmix = true;
        t->autoName = false;
        t->audioInput = -1;   // nothing to record
        t->volume = 1.0f;     // 0 dB: grouping alone changes nothing
        int n = 1;
        for (auto& o : tracks) if (o->isGroup() && o != t) ++n;
        t->name = name.isNotEmpty() ? name : "Submix " + juce::String (n);
        if (insertIndex >= 0 && insertIndex + 1 < (int) tracks.size())
        {
            tracks.pop_back();
            tracks.insert (tracks.begin() + insertIndex, t);
        }
    }
    changed();
    return t;
}

void Project::setSubmix (int trackId, int submixId)
{
    {
        const juce::ScopedLock sl (lock);
        auto t = findTrack (trackId);
        if (t == nullptr || t->isSubmix) return;
        TrackPtr sub = submixId != 0 ? findTrack (submixId) : nullptr;
        if (sub != nullptr && ! sub->isGroup()) return;
        t->submixId = sub != nullptr ? sub->id : 0;
        if (sub != nullptr)
        {
            // keep a submix's tracks together, right under it
            tracks.erase (std::find (tracks.begin(), tracks.end(), t));
            auto at = std::find (tracks.begin(), tracks.end(), sub);
            ++at;
            while (at != tracks.end() && (*at)->submixId == sub->id && ! (*at)->isSubmix) ++at;
            tracks.insert (at, t);
        }
    }
    changed();
}

ClipPtr Project::addAudioClip (int trackId, const juce::File& f, double startBeat)
{
    auto data = audioCache.load (f);
    if (data == nullptr) return nullptr;

    auto c = std::make_shared<Clip>();
    c->type = Clip::Type::Audio;
    c->name = f.getFileNameWithoutExtension();
    c->audio = data;
    c->lengthSeconds = data->getLengthSeconds();
    c->startBeat = juce::jmax (0.0, startBeat);

    {
        const juce::ScopedLock sl (lock);
        auto t = findTrack (trackId);
        if (t == nullptr || t->type != Track::Type::Audio || t->isSubmix) return nullptr;
        c->id = nextId++;
        t->clips.push_back (c);
    }
    changed();
    return c;
}

ClipPtr Project::addMidiClip (int trackId, double startBeat, double lengthBeats)
{
    auto c = std::make_shared<Clip>();
    c->type = Clip::Type::Midi;
    c->name = "MIDI";
    c->startBeat = juce::jmax (0.0, startBeat);
    c->lengthBeats = lengthBeats;

    {
        const juce::ScopedLock sl (lock);
        auto t = findTrack (trackId);
        if (t == nullptr || t->type != Track::Type::Instrument) return nullptr;
        c->id = nextId++;
        c->name = t->name;
        t->clips.push_back (c);
    }
    changed();
    return c;
}

void Project::removeClip (int clipId)
{
    {
        const juce::ScopedLock sl (lock);
        for (auto& t : tracks)
            t->clips.erase (std::remove_if (t->clips.begin(), t->clips.end(), [=] (auto& c) { return c->id == clipId; }), t->clips.end());
    }
    changed();
}

ClipPtr Project::duplicateClip (int clipId)
{
    ClipPtr copy;
    {
        const juce::ScopedLock sl (lock);
        TrackPtr owner;
        auto c = findClip (clipId, &owner);
        if (c == nullptr) return nullptr;
        copy = std::make_shared<Clip> (*c);
        copy->id = nextId++;
        copy->startBeat = c->getEndBeat (tempo());
        owner->clips.push_back (copy);
    }
    changed();
    return copy;
}

ClipPtr Project::addClipCopy (int trackId, const Clip& src, double startBeat)
{
    ClipPtr c;
    {
        const juce::ScopedLock sl (lock);
        auto t = findTrack (trackId);
        if (t == nullptr || t->isSubmix || (t->type == Track::Type::Audio) != (src.type == Clip::Type::Audio)) return nullptr;
        c = std::make_shared<Clip> (src);
        c->id = nextId++;
        c->startBeat = juce::jmax (0.0, startBeat);
        c->locked = false;
        c->lane = juce::jlimit (0, juce::jmax (0, t->numLanes - 1), c->lane);
        t->clips.push_back (c);
    }
    changed();
    return c;
}

ClipPtr Project::splitClip (int clipId, double atBeat)
{
    ClipPtr right;
    {
        const juce::ScopedLock sl (lock);
        TrackPtr owner;
        auto c = findClip (clipId, &owner);
        if (c == nullptr || atBeat <= c->startBeat + 0.01 || atBeat >= c->getEndBeat (tempo()) - 0.01)
            return nullptr;

        right = std::make_shared<Clip> (*c);
        right->id = nextId++;
        right->startBeat = atBeat;
        const double leftBeats = atBeat - c->startBeat;

        if (c->type == Clip::Type::Audio)
        {
            const double leftSec = secondsAt (atBeat) - secondsAt (c->startBeat);
            right->offsetSeconds = c->offsetSeconds + leftSec;
            right->lengthSeconds = c->lengthSeconds - leftSec;
            c->lengthSeconds = leftSec;
        }
        else
        {
            right->lengthBeats = c->lengthBeats - leftBeats;
            right->notes.clear();
            std::vector<MidiNote> keep;
            for (auto n : c->notes)
            {
                if (n.start >= leftBeats) { n.start -= leftBeats; right->notes.push_back (n); continue; }
                if (n.start + n.length > leftBeats + 1.0e-6)
                {
                    // a note held across the cut carries on in the right half
                    auto rest = n;
                    rest.start = 0.0; rest.length = n.start + n.length - leftBeats;
                    right->notes.push_back (rest);
                    n.length = leftBeats - n.start;
                }
                keep.push_back (n);
            }
            c->notes = keep;
            c->lengthBeats = leftBeats;
        }
        owner->clips.push_back (right);
    }
    changed();
    return right;
}

bool Project::isHeard (const Track& t) const
{
    if (t.isMaster) return true;
    if (t.mute) return false;
    bool anySolo = false;
    for (auto& x : tracks) anySolo = anySolo || x->solo;
    if (! anySolo) return true;
    if (t.solo) return true;
    for (auto& s : tracks) if (s->isGroup() && s->id == t.submixId && ! t.isSubmix && s->solo) return true;   // its submix is soloed
    if (t.isReturn)   // a return stays open for the soloed tracks that send to it
    {
        for (auto& c : tracks) if (c->solo && std::any_of (c->sends.begin(), c->sends.end(), [&t] (auto& s) { return s.returnId == t.id; })) return true;
        return false;
    }
    if (t.isSubmix)
        for (auto& c : tracks) if (c->solo && c->submixId == t.id && ! c->isSubmix) return true;           // one of its tracks is soloed
    return false;
}

TrackPtr Project::findTrack (int trackId) const
{
    if (trackId == master->id) return master;
    for (auto& t : tracks)
        if (t->id == trackId) return t;
    return nullptr;
}

ClipPtr Project::findClip (int clipId, TrackPtr* ownerOut) const
{
    for (auto& t : tracks)
        for (auto& c : t->clips)
            if (c->id == clipId)
            {
                if (ownerOut) *ownerOut = t;
                return c;
            }
    return nullptr;
}

double Project::getEndBeat() const
{
    double end = 0;
    for (auto& t : tracks)
        for (auto& c : t->clips)
            end = juce::jmax (end, c->getEndBeat (tempo()));
    return end;
}

// ---- tempo ----
void Project::setTempoAt (double beat, double newBpm)
{
    newBpm = juce::jlimit (20.0, 300.0, newBpm);
    {
        const juce::ScopedLock sl (lock);
        if (beat < 1.0e-6) bpm = newBpm;
        else
        {
            bool found = false;
            for (auto& c : tempoChanges) if (std::abs (c.beat - beat) < 1.0e-6) { c.bpm = newBpm; found = true; }
            if (! found) tempoChanges.push_back ({ beat, newBpm });
            std::sort (tempoChanges.begin(), tempoChanges.end(), [] (auto& a, auto& b) { return a.beat < b.beat; });
        }
    }
    changed();
}

void Project::removeTempoChange (double beat)
{
    {
        const juce::ScopedLock sl (lock);
        tempoChanges.erase (std::remove_if (tempoChanges.begin(), tempoChanges.end(), [beat] (auto& c) { return std::abs (c.beat - beat) < 1.0e-6; }),
                            tempoChanges.end());
    }
    changed();
}

void Project::moveTempoChange (double fromBeat, double toBeat)
{
    {
        const juce::ScopedLock sl (lock);
        toBeat = juce::jmax (1.0e-3, toBeat);
        double moved = -1;
        for (auto& c : tempoChanges) if (std::abs (c.beat - fromBeat) < 1.0e-6) { moved = c.bpm; c.beat = -1; }
        if (moved < 0) return;
        tempoChanges.erase (std::remove_if (tempoChanges.begin(), tempoChanges.end(),
                                            [toBeat] (auto& c) { return c.beat < 0 || std::abs (c.beat - toBeat) < 1.0e-6; }), tempoChanges.end());
        tempoChanges.push_back ({ toBeat, moved });
        std::sort (tempoChanges.begin(), tempoChanges.end(), [] (auto& a, auto& b) { return a.beat < b.beat; });
    }
    changed();
}

double Project::tempoStartAt (double beat) const
{
    double from = 0;
    for (auto& c : tempoChanges) { if (c.beat > beat + 1.0e-9) break; from = c.beat; }
    return from;
}

// ---- markers ----
int Project::addMarker (double beat, const juce::String& name)
{
    int id;
    {
        const juce::ScopedLock sl (lock);
        Marker m;
        m.id = id = nextId++;
        m.beat = juce::jmax (0.0, beat);
        m.name = name.isNotEmpty() ? name : "Marker " + juce::String ((int) markers.size() + 1);
        static const juce::uint32 colours[] = { 0xffffc94a, 0xff58c4ff, 0xffff6b8b, 0xff7ee08a, 0xffc38bff, 0xffff9f43 };
        m.colour = juce::Colour (colours[markers.size() % 6]);
        markers.push_back (m);
        sortMarkers();
    }
    changed();
    return id;
}

void Project::removeMarker (int id)
{
    {
        const juce::ScopedLock sl (lock);
        markers.erase (std::remove_if (markers.begin(), markers.end(), [id] (auto& m) { return m.id == id; }), markers.end());
    }
    changed();
}

Marker* Project::findMarker (int id)
{
    for (auto& m : markers) if (m.id == id) return &m;
    return nullptr;
}

void Project::sortMarkers()
{
    std::stable_sort (markers.begin(), markers.end(), [] (auto& a, auto& b) { return a.beat < b.beat; });
}

// ---- returns and sends ----
TrackPtr Project::addReturn (const juce::String& name, const juce::String& fxType)
{
    auto t = addTrack (Track::Type::Audio);
    {
        const juce::ScopedLock sl (lock);
        t->isSubmix = true;
        t->isReturn = true;
        t->autoName = false;
        t->audioInput = -1;
        t->volume = 1.0f;
        int n = 1;
        for (auto& o : tracks) if (o->isReturn && o != t) ++n;
        t->name = name.isNotEmpty() ? name : "Return " + juce::String (n);
    }
    if (fxType.isNotEmpty() && createFx != nullptr)
    {
        juce::String error;
        if (auto f = createFx (fxType, nullptr, error))
        {
            // a return carries only the effect: none of the dry sound
            if (f->processor != nullptr)
                for (auto* p : f->processor->getParameters())
                    if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
                    {
                        const auto id = rp->getParameterID().toLowerCase();
                        if (id == "mix" || id == "wet" || id == "drywet") rp->setValueNotifyingHost (1.0f);
                        if (id == "dry") rp->setValueNotifyingHost (0.0f);
                    }
            addFx (t->id, f);
        }
    }
    changed();
    return t;
}

const Send* Project::findSend (const Track& t, int returnId) const
{
    for (auto& s : t.sends) if (s.returnId == returnId) return &s;
    return nullptr;
}

void Project::setSend (int trackId, int returnId, float level, bool preFader)
{
    {
        const juce::ScopedLock sl (lock);
        auto t = findTrack (trackId);
        auto r = findTrack (returnId);
        if (t == nullptr || t->isReturn || r == nullptr || ! r->isReturn) return;
        auto it = std::find_if (t->sends.begin(), t->sends.end(), [returnId] (auto& s) { return s.returnId == returnId; });
        if (level < 0) { if (it != t->sends.end()) t->sends.erase (it); }
        else if (it != t->sends.end()) { it->level = juce::jlimit (0.0f, 1.5f, level); it->preFader = preFader; }
        else t->sends.push_back ({ returnId, juce::jlimit (0.0f, 1.5f, level), preFader });
    }
    changed();
}

juce::String Project::allStatesText() const
{
    juce::String s;
    if (auto xml = toXml()) s << xml->toString();
    for (auto& u : undoStack) s << u;
    for (auto& r : redoStack) s << r;
    return s;
}

// =============================================================================
void Project::beginEdit()
{
    if (auto xml = toXml())
    {
        undoStack.push_back (xml->toString());
        if (undoStack.size() > 100) undoStack.erase (undoStack.begin());
        redoStack.clear();
    }
    dirty = true;
    ++editSerial;
}

void Project::undo()
{
    if (undoStack.empty()) return;
    if (auto xml = toXml()) redoStack.push_back (xml->toString());
    auto state = undoStack.back();
    undoStack.pop_back();
    restoreFrom (state);
    ++editSerial;
}

void Project::redo()
{
    if (redoStack.empty()) return;
    if (auto xml = toXml()) undoStack.push_back (xml->toString());
    auto state = redoStack.back();
    redoStack.pop_back();
    restoreFrom (state);
    ++editSerial;
}

void Project::restoreFrom (const juce::String& xmlText)
{
    if (auto xml = juce::parseXML (xmlText))
        fromXml (*xml);
}

// =============================================================================
// Only the message thread changes the project, so reading it here needs no lock
// (and plugins' getStateInformation never stalls the audio thread).
std::unique_ptr<juce::XmlElement> Project::toXml() const
{
    auto root = std::make_unique<juce::XmlElement> ("RENASOUND_PROJECT");
    root->setAttribute ("version", 1);
    root->setAttribute ("bpm", bpm);
    if (! tempoChanges.empty())
    {
        auto* te = root->createNewChildElement ("TEMPO");
        for (auto& c : tempoChanges)
        {
            auto* e = te->createNewChildElement ("CHANGE");
            e->setAttribute ("beat", c.beat);
            e->setAttribute ("bpm", c.bpm);
        }
    }
    if (! markers.empty())
    {
        auto* me = root->createNewChildElement ("MARKERS");
        for (auto& m : markers)
        {
            auto* e = me->createNewChildElement ("MARKER");
            e->setAttribute ("id", m.id);
            e->setAttribute ("beat", m.beat);
            e->setAttribute ("name", m.name);
            e->setAttribute ("colour", m.colour.toString());
        }
    }
    if (countIn != 0) root->setAttribute ("countIn", countIn);
    {
        auto* se = root->createNewChildElement ("SONG");
        se->setAttribute ("title", song.title);   se->setAttribute ("artist", song.artist);
        se->setAttribute ("album", song.album);   se->setAttribute ("writers", song.writers);
        se->setAttribute ("producers", song.producers); se->setAttribute ("cover", song.coverPath);
        se->setAttribute ("format", song.format); se->setAttribute ("bits", song.bitDepth);
        se->setAttribute ("kbps", song.oggKbps);  se->setAttribute ("rate", song.sampleRate);
        se->setAttribute ("stems", song.stems);   se->setAttribute ("stemsWithMix", song.stemsWithMix);
    }
    if (! chordSymbols.empty())
    {
        auto* ce = root->createNewChildElement ("CHORDS");
        for (auto& [beat, text] : chordSymbols)
        {
            auto* e = ce->createNewChildElement ("CHORD");
            e->setAttribute ("beat", beat);
            e->setAttribute ("text", text);
        }
    }
    root->setAttribute ("beatsPerBar", beatsPerBar);
    root->setAttribute ("loopEnabled", loopEnabled);
    root->setAttribute ("loopStart", loopStart);
    root->setAttribute ("loopEnd", loopEnd);
    root->setAttribute ("masterVolume", masterVolume);

    for (auto& t : tracks)
    {
        auto* te = root->createNewChildElement ("TRACK");
        te->setAttribute ("id", t->id);
        te->setAttribute ("type", t->type == Track::Type::Audio ? "audio" : "instrument");
        te->setAttribute ("name", t->name);
        te->setAttribute ("colour", t->colour.toString());
        te->setAttribute ("volume", t->volume);
        te->setAttribute ("pan", t->pan);
        te->setAttribute ("mute", t->mute);
        te->setAttribute ("solo", t->solo);
        te->setAttribute ("armed", t->armed);
        if (t->autoName) te->setAttribute ("autoName", true);
        if (t->numLanes > 1) te->setAttribute ("lanes", t->numLanes);
        if (t->height != Track::defaultHeight) te->setAttribute ("height", t->height);
        if (t->isSubmix) te->setAttribute ("submix", true);
        if (t->submixId != 0) te->setAttribute ("sendTo", t->submixId);
        if (t->isReturn) te->setAttribute ("return", true);
        for (auto& s : t->sends)
        {
            auto* se = te->createNewChildElement ("SEND");
            se->setAttribute ("to", s.returnId);
            se->setAttribute ("level", s.level);
            if (s.preFader) se->setAttribute ("pre", true);
        }
        if (t->mutedLanes.load() != 0) te->setAttribute ("mutedLanes", (int) t->mutedLanes.load());
        te->setAttribute ("audioInput", t->audioInput);
        te->setAttribute ("audioInputStereo", t->audioInputStereo);
        if (t->midiInput.isNotEmpty()) te->setAttribute ("midiInput", t->midiInput);
        if (t->synth) te->setAttribute ("preset", t->synth->presetIndex.load());
        if (t->instrument) fxToXml (*t->instrument, *te, "INSTRUMENT");
        for (auto& f : t->fx) fxToXml (*f, *te, "FX");
        for (auto& lane : t->automation)
        {
            auto* ae = te->createNewChildElement ("AUTOMATION");
            ae->setAttribute ("param", lane.getId());
            ae->setAttribute ("visible", lane.visible);
            for (auto& p : lane.points)
            {
                auto* pe = ae->createNewChildElement ("P");
                pe->setAttribute ("b", p.beat);
                pe->setAttribute ("v", p.value);
                if (p.curve != 0.0f) pe->setAttribute ("c", p.curve);
                if (p.step) pe->setAttribute ("s", true);
            }
        }

        for (auto& c : t->clips)
        {
            auto* ce = te->createNewChildElement ("CLIP");
            ce->setAttribute ("id", c->id);
            ce->setAttribute ("name", c->name);
            ce->setAttribute ("start", c->startBeat);
            if (c->locked) ce->setAttribute ("locked", true);
            if (c->muted) ce->setAttribute ("muted", true);
            if (c->lane > 0) ce->setAttribute ("lane", c->lane);
            if (c->type == Clip::Type::Audio)
            {
                ce->setAttribute ("file", c->audio != nullptr ? c->audio->file.getFullPathName() : juce::String());
                ce->setAttribute ("offset", c->offsetSeconds);
                ce->setAttribute ("length", c->lengthSeconds);
                if (c->fadeInSeconds > 0)  ce->setAttribute ("fadeIn", c->fadeInSeconds);
                if (c->gainDb != 0.0f)     ce->setAttribute ("gain", (double) c->gainDb);
                if (c->fadeOutSeconds > 0) ce->setAttribute ("fadeOut", c->fadeOutSeconds);
                if (c->pitch.active)
                {
                    auto* pe = ce->createNewChildElement ("PITCH");
                    pe->setAttribute ("bypass", c->pitch.bypass);
                    pe->setAttribute ("key", c->pitch.key);
                    pe->setAttribute ("scale", c->pitch.scale);
                    for (auto& n : c->pitch.notes)
                    {
                        auto* ne = pe->createNewChildElement ("PN");
                        ne->setAttribute ("s", juce::String (n.start));
                        ne->setAttribute ("e", juce::String (n.end));
                        ne->setAttribute ("d", n.detected);
                        ne->setAttribute ("sh", n.shift);
                        ne->setAttribute ("dr", n.drift);
                        ne->setAttribute ("l", n.level);
                    }
                }
            }
            else
            {
                ce->setAttribute ("lengthBeats", c->lengthBeats);
                for (auto& n : c->notes)
                {
                    auto* ne = ce->createNewChildElement ("NOTE");
                    ne->setAttribute ("p", n.pitch);
                    ne->setAttribute ("s", n.start);
                    ne->setAttribute ("l", n.length);
                    ne->setAttribute ("v", n.velocity);
                    if (n.lyric.isNotEmpty()) ne->setAttribute ("ly", n.lyric);
                }
            }
        }
    }
    auto* masterXml = root->createNewChildElement ("MASTERFX");
    masterXml->setAttribute ("shown", showMaster);
    for (auto& f : masterFx) fxToXml (*f, *masterXml, "FX");
    for (auto& lane : master->automation)
    {
        auto* ae = masterXml->createNewChildElement ("AUTOMATION");
        ae->setAttribute ("param", lane.getId());
        ae->setAttribute ("visible", lane.visible);
        for (auto& pt : lane.points)
        {
            auto* pe = ae->createNewChildElement ("P");
            pe->setAttribute ("b", pt.beat);
            pe->setAttribute ("v", pt.value);
            if (pt.curve != 0.0f) pe->setAttribute ("c", pt.curve);
            if (pt.step) pe->setAttribute ("s", true);
        }
    }
    return root;
}

void Project::fxToXml (const FxSlot& slot, juce::XmlElement& parent, const char* tag)
{
    auto* e = parent.createNewChildElement (tag);
    e->setAttribute ("uid", slot.uid);
    e->setAttribute ("type", slot.type);
    e->setAttribute ("bypass", slot.bypassed.load());
    if (slot.type == "plugin")
        if (auto d = slot.plugin.createXml()) e->addChildElement (d.release());

    juce::MemoryBlock mb;
    if (slot.processor != nullptr) slot.processor->getStateInformation (mb);
    else mb = slot.missingState;
    e->setAttribute ("state", mb.toBase64Encoding());
}

FxPtr Project::fxFromXml (const juce::XmlElement& e, FxPtr reuse)
{
    const auto type = e.getStringAttribute ("type");
    juce::PluginDescription desc;
    if (auto* d = e.getChildByName ("PLUGIN")) desc.loadFromXml (*d);
    const auto identity = type == "plugin" ? "plugin:" + desc.createIdentifierString() : type;

    juce::MemoryBlock state;
    state.fromBase64Encoding (e.getStringAttribute ("state"));

    FxPtr slot;
    if (reuse != nullptr && reuse->identity() == identity && reuse->processor != nullptr)
    {
        slot = reuse;   // same effect as before (undo / redo): just restore its settings
    }
    else
    {
        juce::String err;
        if (createFx) slot = createFx (type, type == "plugin" ? &desc : nullptr, err);
        if (slot == nullptr)
        {
            slot = std::make_shared<FxSlot>();
            slot->type = type;
            slot->plugin = desc;
        }
    }

    if (slot->processor != nullptr && state.getSize() > 0)
        slot->processor->setStateInformation (state.getData(), (int) state.getSize());
    else if (slot->processor == nullptr)
        slot->missingState = state;
    slot->bypassed = e.getBoolAttribute ("bypass");
    if (const int uid = e.getIntAttribute ("uid", 0); uid > 0)
    {
        slot->uid = uid;
        if (nextFxUid.load() <= uid) nextFxUid = uid + 1;
    }
    return slot;
}

std::vector<FxPtr>* Project::getFxChain (int trackId)
{
    if (trackId < 0) return &masterFx;
    if (auto t = findTrack (trackId)) return &t->fx;
    return nullptr;
}

void Project::addFx (int trackId, FxPtr slot, int index)
{
    {
        const juce::ScopedLock sl (lock);
        auto* chain = getFxChain (trackId);
        if (chain == nullptr || slot == nullptr) return;
        if (index < 0 || index > (int) chain->size()) chain->push_back (slot);
        else chain->insert (chain->begin() + index, slot);
    }
    changed();
}

void Project::removeFx (int trackId, const FxPtr& slot)
{
    {
        const juce::ScopedLock sl (lock);
        if (auto* chain = getFxChain (trackId))
            chain->erase (std::remove (chain->begin(), chain->end(), slot), chain->end());
    }
    changed();
}

void Project::moveFx (int trackId, const FxPtr& slot, int newIndex)
{
    {
        const juce::ScopedLock sl (lock);
        auto* chain = getFxChain (trackId);
        if (chain == nullptr) return;
        auto it = std::find (chain->begin(), chain->end(), slot);
        if (it == chain->end()) return;
        auto keep = *it;
        chain->erase (it);
        const int j = juce::jlimit (0, (int) chain->size(), newIndex);
        chain->insert (chain->begin() + j, keep);
    }
    changed();
}

void Project::setInstrument (int trackId, FxPtr slot)
{
    {
        const juce::ScopedLock sl (lock);
        auto t = findTrack (trackId);
        if (t == nullptr || t->type != Track::Type::Instrument) return;
        if (t->synth) t->synth->allNotesOff();
        t->instrument = std::move (slot);
    }
    changed();
}

void Project::fromXml (const juce::XmlElement& root)
{
    std::vector<TrackPtr> newTracks;
    int id = 1;

    // effects of tracks that survive (undo / redo) are reused instead of reloaded
    std::map<int, TrackPtr> oldTracks;
    for (auto& t : tracks) oldTracks[t->id] = t;

    for (auto* te : root.getChildWithTagNameIterator ("TRACK"))
    {
        auto t = std::make_shared<Track>();
        t->id = te->getIntAttribute ("id", 0);
        if (t->id <= 0) t->id = id + 100000;
        id = juce::jmax (id, t->id + 1);
        t->type = te->getStringAttribute ("type") == "instrument" ? Track::Type::Instrument : Track::Type::Audio;
        t->name = te->getStringAttribute ("name", "Track");
        t->colour = juce::Colour::fromString (te->getStringAttribute ("colour", "ffff6b4a"));
        t->volume = (float) te->getDoubleAttribute ("volume", 0.8);
        t->pan = (float) te->getDoubleAttribute ("pan", 0.0);
        t->mute = te->getBoolAttribute ("mute");
        t->solo = te->getBoolAttribute ("solo");
        t->armed = te->getBoolAttribute ("armed");
        t->autoName = te->getBoolAttribute ("autoName");
        t->numLanes = juce::jlimit (1, 16, te->getIntAttribute ("lanes", 1));
        t->height = juce::jlimit (Track::minHeight, Track::maxHeight, te->getIntAttribute ("height", Track::defaultHeight));
        t->isSubmix = te->getBoolAttribute ("submix");
        t->submixId = t->isSubmix ? 0 : te->getIntAttribute ("sendTo", 0);
        t->isReturn = t->isSubmix && te->getBoolAttribute ("return");
        t->sends.clear();
        if (! t->isReturn)
            for (auto* se : te->getChildWithTagNameIterator ("SEND"))
                t->sends.push_back ({ se->getIntAttribute ("to"), (float) juce::jlimit (0.0, 1.5, se->getDoubleAttribute ("level", 0.5)), se->getBoolAttribute ("pre") });
        t->mutedLanes = (juce::uint32) te->getIntAttribute ("mutedLanes", 0);
        t->audioInput = te->getIntAttribute ("audioInput", 0);
        t->audioInputStereo = te->getBoolAttribute ("audioInputStereo", true);
        t->midiInput = te->getStringAttribute ("midiInput");
        if (t->type == Track::Type::Instrument)
        {
            t->synth = std::make_unique<RenaSynth>();
            t->synth->presetIndex = te->getIntAttribute ("preset", 0);
            if (onTrackCreated) onTrackCreated (*t);
        }

        TrackPtr old = oldTracks.count (t->id) ? oldTracks[t->id] : nullptr;
        if (auto* ie = te->getChildByName ("INSTRUMENT"); ie != nullptr && t->type == Track::Type::Instrument)
            t->instrument = fxFromXml (*ie, old != nullptr ? old->instrument : nullptr);
        else if (t->type == Track::Type::Instrument && createFx)
        {
            // projects from before RENASYNTH: the old synth's sound becomes the same RENASYNTH sound
            juce::String err;
            if ((t->instrument = createFx ("builtin:synth", nullptr, err)) != nullptr)
                loadSynthPatch (t->instrument->processor.get(), te->getIntAttribute ("preset", 0));
        }
        int fxIndex = 0;
        for (auto* fe : te->getChildWithTagNameIterator ("FX"))
        {
            FxPtr reuse = (old != nullptr && fxIndex < (int) old->fx.size()) ? old->fx[(size_t) fxIndex] : nullptr;
            t->fx.push_back (fxFromXml (*fe, reuse));
            ++fxIndex;
        }

        for (auto* ae : te->getChildWithTagNameIterator ("AUTOMATION"))
        {
            auto lane = AutomationLane::fromId (ae->getStringAttribute ("param", "volume"));
            lane.visible = ae->getBoolAttribute ("visible", true);
            for (auto* pe : ae->getChildWithTagNameIterator ("P"))
                lane.points.push_back ({ pe->getDoubleAttribute ("b"), (float) juce::jlimit (0.0, 1.0, pe->getDoubleAttribute ("v", 0.5)),
                                         (float) juce::jlimit (-1.0, 1.0, pe->getDoubleAttribute ("c", 0.0)), pe->getBoolAttribute ("s") });
            std::sort (lane.points.begin(), lane.points.end(), [] (auto& a, auto& b) { return a.beat < b.beat; });
            t->automation.push_back (lane);
        }

        for (auto* ce : te->getChildWithTagNameIterator ("CLIP"))
        {
            auto c = std::make_shared<Clip>();
            c->id = ce->getIntAttribute ("id", 0);
            if (c->id <= 0) c->id = id + 100000;
            id = juce::jmax (id, c->id + 1);
            c->name = ce->getStringAttribute ("name");
            c->startBeat = ce->getDoubleAttribute ("start");
            c->locked = ce->getBoolAttribute ("locked");
            c->muted = ce->getBoolAttribute ("muted");
            c->lane = juce::jlimit (0, t->numLanes - 1, ce->getIntAttribute ("lane", 0));
            if (t->type == Track::Type::Audio)
            {
                c->type = Clip::Type::Audio;
                c->audio = audioCache.load (juce::File (ce->getStringAttribute ("file")));
                if (c->audio == nullptr) continue;   // missing file: skip
                c->offsetSeconds = ce->getDoubleAttribute ("offset");
                c->lengthSeconds = ce->getDoubleAttribute ("length", c->audio->getLengthSeconds());
                c->fadeInSeconds = ce->getDoubleAttribute ("fadeIn");
                c->gainDb = (float) juce::jlimit (-48.0, 24.0, ce->getDoubleAttribute ("gain", 0.0));
                c->fadeOutSeconds = ce->getDoubleAttribute ("fadeOut");
                if (auto* pe = ce->getChildByName ("PITCH"))
                {
                    c->pitch.active = true;
                    c->pitch.bypass = pe->getBoolAttribute ("bypass");
                    c->pitch.key = pe->getIntAttribute ("key");
                    c->pitch.scale = pe->getIntAttribute ("scale");
                    for (auto* ne : pe->getChildWithTagNameIterator ("PN"))
                        c->pitch.notes.push_back ({ ne->getStringAttribute ("s").getLargeIntValue(), ne->getStringAttribute ("e").getLargeIntValue(),
                                                    (float) ne->getDoubleAttribute ("d"), (float) ne->getDoubleAttribute ("sh"),
                                                    (float) ne->getDoubleAttribute ("dr"), (float) ne->getDoubleAttribute ("l", 0.5) });

                    // keep the corrected audio from before an undo / redo if it still matches
                    for (auto& [oid, ot] : oldTracks)
                        for (auto& oc : ot->clips)
                            if (oc->id == c->id && oc->pitchRendered != nullptr && oc->pitchRenderedHash == c->pitch.hash())
                            {
                                c->pitchRendered = oc->pitchRendered;
                                c->pitchRenderedHash = oc->pitchRenderedHash;
                            }
                }
            }
            else
            {
                c->type = Clip::Type::Midi;
                c->lengthBeats = ce->getDoubleAttribute ("lengthBeats", 4);
                for (auto* ne : ce->getChildWithTagNameIterator ("NOTE"))
                    c->notes.push_back ({ ne->getIntAttribute ("p"), ne->getDoubleAttribute ("s"),
                                          ne->getDoubleAttribute ("l"), (float) ne->getDoubleAttribute ("v", 0.8), ne->getStringAttribute ("ly") });
            }
            t->clips.push_back (c);
        }
        newTracks.push_back (t);
    }

    std::vector<FxPtr> newMaster;
    std::vector<AutomationLane> newMasterLanes;
    bool newShowMaster = false;
    if (auto* me = root.getChildByName ("MASTERFX"))
    {
        newShowMaster = me->getBoolAttribute ("shown", false);
        for (auto* ae : me->getChildWithTagNameIterator ("AUTOMATION"))
        {
            auto lane = AutomationLane::fromId (ae->getStringAttribute ("param", "volume"));
            lane.visible = ae->getBoolAttribute ("visible", true);
            for (auto* pe : ae->getChildWithTagNameIterator ("P"))
                lane.points.push_back ({ pe->getDoubleAttribute ("b"), (float) juce::jlimit (0.0, 1.0, pe->getDoubleAttribute ("v", 0.5)),
                                         (float) juce::jlimit (-1.0, 1.0, pe->getDoubleAttribute ("c", 0.0)), pe->getBoolAttribute ("s") });
            std::sort (lane.points.begin(), lane.points.end(), [] (auto& a, auto& b) { return a.beat < b.beat; });
            newMasterLanes.push_back (lane);
        }
        int i = 0;
        for (auto* fe : me->getChildWithTagNameIterator ("FX"))
        {
            newMaster.push_back (fxFromXml (*fe, i < (int) masterFx.size() ? masterFx[(size_t) i] : nullptr));
            ++i;
        }
    }

    {
        const juce::ScopedLock sl (lock);
        bpm = juce::jlimit (20.0, 300.0, root.getDoubleAttribute ("bpm", 120));
        tempoChanges.clear();
        if (auto* te = root.getChildByName ("TEMPO"))
            for (auto* e : te->getChildWithTagNameIterator ("CHANGE"))
                if (const double b = e->getDoubleAttribute ("beat"); b > 1.0e-6)
                    tempoChanges.push_back ({ b, juce::jlimit (20.0, 300.0, e->getDoubleAttribute ("bpm", 120)) });
        std::sort (tempoChanges.begin(), tempoChanges.end(), [] (auto& a, auto& b) { return a.beat < b.beat; });
        markers.clear();
        if (auto* me = root.getChildByName ("MARKERS"))
            for (auto* e : me->getChildWithTagNameIterator ("MARKER"))
            {
                Marker m;
                m.id = e->getIntAttribute ("id");
                m.beat = juce::jmax (0.0, e->getDoubleAttribute ("beat"));
                m.name = e->getStringAttribute ("name");
                m.colour = juce::Colour::fromString (e->getStringAttribute ("colour", "ffffc94a"));
                markers.push_back (m);
            }
        for (auto& m : markers) { if (m.id <= 0) m.id = id; id = juce::jmax (id, m.id + 1); }
        sortMarkers();
        countIn = root.getIntAttribute ("countIn", 0);
        song = {};
        if (auto* se = root.getChildByName ("SONG"))
        {
            song.title = se->getStringAttribute ("title");     song.artist = se->getStringAttribute ("artist");
            song.album = se->getStringAttribute ("album");     song.writers = se->getStringAttribute ("writers");
            song.producers = se->getStringAttribute ("producers"); song.coverPath = se->getStringAttribute ("cover");
            song.format = se->getIntAttribute ("format", 0);   song.bitDepth = se->getIntAttribute ("bits", 24);
            song.oggKbps = se->getIntAttribute ("kbps", 256);  song.sampleRate = se->getDoubleAttribute ("rate", 0);
            song.stems = se->getBoolAttribute ("stems");       song.stemsWithMix = se->getBoolAttribute ("stemsWithMix", true);
        }
        chordSymbols.clear();
        if (auto* ce = root.getChildByName ("CHORDS"))
            for (auto* e : ce->getChildWithTagNameIterator ("CHORD"))
                chordSymbols[e->getDoubleAttribute ("beat")] = e->getStringAttribute ("text");
        beatsPerBar = root.getIntAttribute ("beatsPerBar", 4);
        loopEnabled = root.getBoolAttribute ("loopEnabled");
        loopStart = root.getDoubleAttribute ("loopStart", 0);
        loopEnd = root.getDoubleAttribute ("loopEnd", 16);
        masterVolume = (float) root.getDoubleAttribute ("masterVolume", 0.9);
        tracks = std::move (newTracks);
        masterFx = std::move (newMaster);
        master->automation = std::move (newMasterLanes);
        showMaster = newShowMaster;
        nextId = id;
    }
    changed();
}

bool Project::save (const juce::File& f)
{
    auto xml = toXml();
    if (xml == nullptr || ! xml->writeTo (f)) return false;
    file = f;
    dirty = false;
    sendChangeMessage();
    return true;
}

bool Project::load (const juce::File& f)
{
    auto xml = juce::parseXML (f);
    if (xml == nullptr || ! xml->hasTagName ("RENASOUND_PROJECT")) return false;
    fromXml (*xml);
    undoStack.clear();
    redoStack.clear();
    file = f;
    dirty = false;
    return true;
}

void Project::loadImported (const juce::XmlElement& xml)
{
    fromXml (xml);
    undoStack.clear();
    redoStack.clear();
    file = juce::File();
    dirty = true;
}

void Project::clear()
{
    {
        const juce::ScopedLock sl (lock);
        tracks.clear();
        masterFx.clear();
        master->automation.clear();
        showMaster = false;
        bpm = 120;
        tempoChanges.clear();
        markers.clear();
        loopEnabled = false;
        loopStart = 0; loopEnd = 16;
        masterVolume = 0.9f;
        song = {};
        countIn = 0;
    }
    undoStack.clear();
    redoStack.clear();
    file = juce::File();
    changed();
    dirty = false;
}

} // namespace rs
