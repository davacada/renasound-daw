#include "SugarLocal.h"

// =============================================================================
//  sugar. — Balance: the local decision engine
//
//  Measures where every track sits (integrated loudness after its fader) against
//  where that kind of part usually sits in a finished mix, relative to the main
//  element (the lead vocal, or the drums when there's no vocal), and nudges the
//  faders part of the way there. It never touches muted tracks, automated faders
//  or pans, effects or routing, and it moves things less than a mix engineer would
//  on purpose: Intensity says how far to go.
//
//    Warmth    more weight in the kick and bass, softer hats and percussion
//    Intensity how much of each correction to make (and how far it may go); more punch in the drums
//    Space     how wide to spread groups of parts that all sit in the middle; more room for effects
// =============================================================================
namespace rs::sugar
{
using local::Direction;
using local::readDirection;

namespace
{
    // where each kind of part sits, in LU against the lead vocal (0)
    float baseOffset (Role r)
    {
        switch (r)
        {
            case Role::LeadVocal:    return 0.0f;
            case Role::BackingVocal: return -6.0f;
            case Role::Kick:         return -1.0f;
            case Role::Drums:        return -1.0f;
            case Role::Snare:        return -3.5f;
            case Role::Bass:         return -3.0f;
            case Role::Percussion:   return -9.0f;
            case Role::HiHat:        return -11.0f;
            case Role::Harmonic:     return -6.0f;
            case Role::Lead:         return -2.0f;
            case Role::Fx:           return -9.0f;
            default:                 return -7.0f;
        }
    }

    bool centreRole (Role r) { return r == Role::LeadVocal || r == Role::Kick || r == Role::Bass || r == Role::Snare; }
    bool spreadRole (Role r) { return r == Role::BackingVocal || r == Role::Harmonic || r == Role::Percussion || r == Role::HiHat; }

}   // namespace

Direction local::readDirection (const juce::String& text, const juce::StringArray& trackNames)
    {
        Direction d;
        auto t = " " + text.toLowerCase().replaceCharacters (",.;:!?()\n", "|||||||||") + " ";   // punctuation ends a clause
        juce::StringArray clauses;
        clauses.addTokens (t.replace (" and ", "|").replace (" y ", "|").replace (" but ", "|").replace (" then ", "|"), "|", "");
        struct Group { std::vector<Role> roles; juce::StringArray words; juce::String label; };
        const std::vector<Group> groups {
            { { Role::LeadVocal }, { "lead vocal", "lead vox", "main vocal", "voz principal" }, "lead vocal" },
            { { Role::BackingVocal }, { "backing", "bgv", "harmon", "coro", "choir", "doubles", "ad-libs", "adlibs" }, "backing vocals" },
            { { Role::LeadVocal, Role::BackingVocal }, { "vocal", "vox", "voice", "voz", "singer", "rap" }, "vocals" },
            { { Role::Kick }, { "kick", "bombo" }, "kick" },
            { { Role::Snare }, { "snare", "clap", "caja" }, "snare" },
            { { Role::Bass }, { "bass", "808", "bajo", "low end", "sub" }, "bass" },
            { { Role::Kick, Role::Snare, Role::Drums, Role::Percussion, Role::HiHat }, { "drum", "beat", "groove", "bateria", "batería" }, "drums" },
            { { Role::Percussion }, { "perc", "conga", "bongo", "timbal", "guiro" }, "percussion" },
            { { Role::HiHat }, { "hat", "shaker", "cymbal" }, "hats" },
            { { Role::Harmonic }, { "guitar", "keys", "piano", "chord", "pad", "synth", "ukulele", "ukelele", "strings", "music" }, "chords / keys" },
            { { Role::Lead }, { "horn", "trumpet", "sax", "brass", "lead instrument", "melody" }, "lead instrument" },
            { { Role::Fx }, { "fx", "effects", "throws", "delays", "risers" }, "effects" } };
        const juce::StringArray upWords { "up", "louder", "forward", "front", "more", "boost", "lift", "raise", "higher", "bigger", "loud", "mas", "más", "arriba" };
        const juce::StringArray downWords { "down", "quieter", "back", "less", "lower", "softer", "behind", "smaller", "reduce", "menos", "abajo", "bajar" };
        auto containsWord = [] (const juce::String& s, const juce::String& w) { return (" " + s + " ").contains (" " + w) ; };

        for (auto clause : clauses)
        {
            clause = clause.trim();
            if (clause.isEmpty()) continue;
            float amount = 2.5f;
            if (clause.contains ("a lot") || clause.contains ("much") || clause.contains ("way ") || clause.contains ("really")) amount = 4.0f;
            if (clause.contains ("a bit") || clause.contains ("slightly") || clause.contains ("little") || clause.contains ("touch") || clause.contains ("tad")) amount = 1.5f;
            int sign = 0;
            for (auto& w : upWords) if (containsWord (clause, w)) sign = 1;
            for (auto& w : downWords) if (containsWord (clause, w)) sign = -1;
            const bool keep = clause.contains ("keep") || clause.contains ("don't touch") || clause.contains ("dont touch") || clause.contains ("leave") || clause.contains ("no toques");

            // global character words
            if (clause.contains ("wide") || clause.contains ("spacious") || clause.contains ("stereo") || clause.contains ("ancho")) { d.space += 0.3f; d.heard.add ("wider"); }
            if (clause.contains ("narrow") || clause.contains ("mono") || clause.contains ("centred") || clause.contains ("centered")) { d.space -= 0.3f; d.heard.add ("narrower"); }
            if (clause.contains ("warm") || clause.contains ("calid") || clause.contains ("cálid") || clause.contains ("fat")) { d.warmth += 0.3f; d.heard.add ("warmer"); }
            if (clause.contains ("bright") || clause.contains ("airy") || clause.contains ("crisp")) { d.warmth -= 0.25f; d.roleDb[Role::HiHat] += 1.5f; d.heard.add ("brighter"); }
            if (clause.contains ("punch") || clause.contains ("hard") || clause.contains ("hits")) { d.punch += 1.5f; d.heard.add ("more punch"); }

            // a track by name wins over a kind of part
            bool named = false;
            for (auto& n : trackNames)
            {
                const auto ln = n.toLowerCase().trim();
                if (ln.length() >= 3 && clause.contains (ln))
                {
                    named = true;
                    if (keep) { d.keep.add (ln); d.heard.add ("leave " + n + " alone"); }
                    else if (sign != 0) { d.nameDb[ln] += sign * amount; d.heard.add (n + (sign > 0 ? " +" : " -") + juce::String (amount, 1) + " dB"); }
                }
            }
            if (named) continue;
            for (auto& g : groups)
            {
                bool hit = false;
                for (auto& w : g.words) if (clause.contains (w)) hit = true;
                if (! hit) continue;
                if (keep) { for (auto r : g.roles) d.keep.add (roleId (r)); d.heard.add ("leave the " + g.label + " alone"); }
                else if (sign != 0)
                {
                    for (auto r : g.roles) d.roleDb[r] += sign * amount;
                    d.heard.add (g.label + (sign > 0 ? " +" : " -") + juce::String (amount, 1) + " dB");
                }
                break;   // the first (most specific) group only
            }
        }
        return d;
    }

namespace
{
    float dbToGain (float db) { return std::pow (10.0f, db / 20.0f); }
    float gainToDb (float g)  { return 20.0f * std::log10 (juce::jmax (1.0e-5f, g)); }
    juce::String signedDb (float db) { return (db >= 0 ? "+" : "") + juce::String (db, 1) + " dB"; }

    // =========================================================================
    class LocalProvider : public Provider
    {
    public:
        juce::String getName() const override { return "Sugar local engine 0.2"; }
        bool supports (Mode m) const override { return m != Mode::Full; }   // Full Sugar is the stages one after another
        bool isLocal() const override { return true; }

        juce::String propose (const juce::String& analysisJson, const juce::String& settingsJson, juce::String& error) override
        {
            juce::var a, s;
            if (juce::JSON::parse (analysisJson, a).failed() || ! a["schema"].toString().startsWith ("sugar.analysis/")) { error = "Sugar couldn't read the analysis."; return {}; }
            juce::JSON::parse (settingsJson, s);
            const auto mode = s["mode"].toString();
            if (mode == "clean" || mode == "mix" || mode == "master")
            {
                local::S session;
                if (! local::parse (a, session, error)) return {};
                const auto knobs = local::readKnobs (s, a, session);
                Plan plan = mode == "clean" ? local::proposeClean (session, knobs) : mode == "mix" ? local::proposeMix (session, knobs) : local::proposeMaster (session, knobs);
                plan.provider = getName();
                plan.basedOn = session.fingerprint;
                if (knobs.genreGuessed && mode != "clean") plan.notes.insert (0, "Genre: " + knobs.genre->name + " (guessed: " + knobs.genreReasons.joinIntoString ("; ") + ").");
                if (! knobs.heard.isEmpty()) plan.notes.add ("Direction: " + knobs.heard.joinIntoString (", ") + ".");
                return plan.toJson();
            }
            if (mode != "balance" && mode.isNotEmpty()) { error = "The local engine doesn't do \"" + mode + "\"."; return {}; }
            juce::StringArray genreReasons;
            const Genre& genre = s["genre"].toString().isEmpty() || s["genre"].toString() == "automatic" ? guessGenre (a, genreReasons) : genreById (s["genre"].toString());

            const float warmthKnob = juce::jlimit (0.0f, 1.0f, (float) (double) s.getProperty ("warmth", 0.5));
            const float intensity  = juce::jlimit (0.0f, 1.0f, (float) (double) s.getProperty ("intensity", 0.5));
            const float spaceKnob  = juce::jlimit (0.0f, 1.0f, (float) (double) s.getProperty ("space", 0.5));

            struct T { int id; juce::String name; Role role; float conf; float L; float active; float vol, pan; bool volAuto, panAuto, mute; bool isSubmix; float submixVolume; };
            std::vector<T> tracks;
            juce::StringArray names;
            if (auto* arr = a["tracks"].getArray())
                for (auto& v : *arr)
                {
                    T t;
                    t.id = (int) v["id"]; t.name = v["name"].toString();
                    t.role = roleFromId (v["identification"]["role"].toString());
                    t.conf = (float) (double) v["identification"]["confidence"];
                    t.L = v["postFaderLoudnessLufs"].isVoid() ? -150.0f : (float) (double) v["postFaderLoudnessLufs"];
                    t.active = (float) (double) v["preFader"]["active"];
                    t.vol = (float) (double) v["volume"]; t.pan = (float) (double) v["pan"];
                    t.volAuto = (bool) v["automation"]["volume"]; t.panAuto = (bool) v["automation"]["pan"];
                    t.mute = (bool) v["mute"]; t.isSubmix = v["kind"].toString() == "submix";
                    tracks.push_back (t); names.add (t.name);
                }
            const auto dir = readDirection (s["direction"].toString(), names);
            const float w = juce::jlimit (-1.0f, 1.0f, (warmthKnob - 0.5f) * 2.0f + dir.warmth);
            const float space = juce::jlimit (0.0f, 1.0f, spaceKnob + dir.space);

            auto usable = [] (const T& t) { return ! t.isSubmix && ! t.mute && t.active >= 0.01f && t.L > -70.0f; };

            // ---- the reference: the lead vocal, else the kick / drums, else the loudest part ----
            const T* anchor = nullptr;
            for (auto& t : tracks) if (usable (t) && t.role == Role::LeadVocal) anchor = &t;
            if (anchor == nullptr)
                for (auto& t : tracks) if (usable (t) && (t.role == Role::Kick || t.role == Role::Drums) && (anchor == nullptr || t.L > anchor->L)) anchor = &t;
            if (anchor == nullptr)
                for (auto& t : tracks) if (usable (t) && (anchor == nullptr || t.L > anchor->L)) anchor = &t;

            auto* root = new juce::DynamicObject();
            root->setProperty ("schema", "sugar.instructions/1");
            root->setProperty ("provider", getName());
            root->setProperty ("mode", "balance");
            root->setProperty ("basedOn", a["fingerprint"].toString());
            {
                juce::StringArray notes;
                notes.add ("Genre: " + genre.name + (genreReasons.isEmpty() ? juce::String() : " (guessed: " + genreReasons.joinIntoString ("; ") + ")") + ".");
                root->setProperty ("notes", juce::var (notes));
            }
            juce::Array<juce::var> idList, trList;
            for (auto& t : tracks)
            {
                if (t.isSubmix) continue;
                auto* o = new juce::DynamicObject(); o->setProperty ("trackId", t.id); o->setProperty ("role", roleId (t.role));
                o->setProperty ("why", juce::String (roleName (t.role)) + " (" + juce::String (juce::roundToInt (t.conf * 100)) + "% sure)");
                idList.add (juce::var (o));
            }
            root->setProperty ("identification", idList);
            if (anchor == nullptr)
            {
                root->setProperty ("summary", "Nothing playing to balance.");
                root->setProperty ("tracks", trList);
                return juce::JSON::toString (juce::var (root), false);
            }

            // how many parts share each role (a group sits together where one part would)
            std::map<Role, int> count;
            for (auto& t : tracks) if (usable (t)) ++count[t.role];

            auto offsetFor = [&] (Role r)
            {
                float o = baseOffset (r);
                if (auto it = genre.levelDelta.find (r); it != genre.levelDelta.end()) o += it->second;
                if (r == Role::Kick || r == Role::Bass) o += 2.0f * w;
                if (r == Role::HiHat) o -= 2.0f * w;
                if (r == Role::Percussion) o -= 1.0f * w;
                if (r == Role::LeadVocal || r == Role::BackingVocal) o -= 0.5f * w;
                if (r == Role::Kick || r == Role::Snare || r == Role::Drums) o += (intensity - 0.5f) * 3.0f + dir.punch;
                if (r == Role::Fx) o += (space - 0.5f) * 4.0f;
                if (r == Role::BackingVocal) o += (space - 0.5f) * 2.0f;
                if (spreadRole (r) || r == Role::Fx) o -= juce::jmin (4.5f, 7.0f * std::log10 ((float) juce::jmax (1, count[r])));
                if (auto it = dir.roleDb.find (r); it != dir.roleDb.end()) o += it->second;
                return o;
            };
            const float refL = anchor->L - offsetFor (anchor->role);
            const float strength = 0.35f + 0.65f * intensity;
            const float cap = 3.0f + 6.0f * intensity;
            const juce::String anchorWord = anchor->role == Role::LeadVocal ? "the lead vocal" : "the " + juce::String (roleName (anchor->role)) + " (" + anchor->name + ")";

            int levelChanges = 0, panChanges = 0, skipped = 0;
            std::map<int, juce::DynamicObject*> byTrack;
            auto entry = [&] (int id) -> juce::DynamicObject*
            {
                if (auto it = byTrack.find (id); it != byTrack.end()) return it->second;
                auto* o = new juce::DynamicObject(); o->setProperty ("trackId", id);
                trList.add (juce::var (o)); byTrack[id] = o; return o;
            };
            auto addWhy = [] (juce::DynamicObject* o, const juce::String& why)
            {
                const auto old = o->getProperty ("why").toString();
                o->setProperty ("why", old.isEmpty() ? why : old + " " + why);
            };

            // ---- levels: each part part of the way toward where it usually sits ----
            struct Move { const T* t; float c = 0; bool movable = false; double e = 0; juce::String why; };
            std::vector<Move> moves;
            double energyBefore = 0;
            for (auto& t : tracks)
            {
                if (! usable (t)) continue;
                Move m; m.t = &t; m.e = std::pow (10.0, t.L / 10.0) * t.active;
                energyBefore += m.e;
                const bool kept = dir.keep.contains (t.name.toLowerCase().trim()) || dir.keep.contains (roleId (t.role));
                if (t.volAuto) { if (&t != anchor) ++skipped; }
                else if (! kept) m.movable = true;
                if (m.movable && &t != anchor)
                {
                    auto it = dir.nameDb.find (t.name.toLowerCase().trim());
                    const float target = refL + offsetFor (t.role) + (it != dir.nameDb.end() ? it->second : 0.0f);
                    const float trust = t.role == Role::Unknown ? 0.3f : juce::jlimit (0.4f, 1.0f, t.conf + 0.2f);
                    m.c = juce::jlimit (t.role == Role::Unknown ? -3.0f : -cap, t.role == Role::Unknown ? 3.0f : cap, (target - t.L) * strength * trust);
                    if (std::abs (m.c) < 1.0f) m.c = 0;   // close enough: leave it
                    const auto rn = juce::String (roleName (t.role));
                    m.why = rn.substring (0, 1).toUpperCase() + rn.substring (1) + ": " + signedDb (t.L - refL).dropLastCharacters (3) + " LU against " + anchorWord
                            + ", where about " + juce::String (offsetFor (t.role), 1) + " is usual.";
                }
                moves.push_back (m);
            }
            double energyAfter = 0;
            for (auto& m : moves)
            {
                float change = m.movable ? m.c : 0.0f;
                float newVol = m.t->vol * dbToGain (change);
                juce::String note;
                if (newVol > 1.5f) { note = " (The fader is at its top: the part itself needs " + signedDb (gainToDb (newVol / 1.5f)) + " more.)"; newVol = 1.5f; }
                change = gainToDb (newVol / juce::jmax (1.0e-5f, m.t->vol));
                if (std::abs (change) < 0.5f) change = 0;
                energyAfter += m.e * std::pow (10.0, change / 10.0);
                if (change == 0) continue;
                auto* o = entry (m.t->id);
                o->setProperty ("volume", std::round (newVol * 10000.0f) / 10000.0f);
                addWhy (o, m.why + " " + signedDb (change) + "." + note);
                ++levelChanges;
            }

            // ---- pans: keep the centre solid, open up groups that all sit in the middle ----
            for (auto& t : tracks)
            {
                if (! usable (t) || t.panAuto || ! centreRole (t.role) || std::abs (t.pan) <= 0.25f) continue;
                if (dir.keep.contains (t.name.toLowerCase().trim()) || dir.keep.contains (roleId (t.role))) continue;
                auto* o = entry (t.id);
                o->setProperty ("pan", std::round (t.pan * 0.5f * 1000.0f) / 1000.0f);
                addWhy (o, "Halfway back to the centre: the " + juce::String (roleName (t.role)) + " anchors the mix.");
                ++panChanges;
            }
            if (space >= 0.2f)
            {
                const float amount = 0.2f + 0.5f * space;
                for (auto r : { Role::BackingVocal, Role::Harmonic, Role::Percussion, Role::HiHat })
                {
                    std::vector<const T*> g;
                    for (auto& t : tracks)
                        if (usable (t) && t.role == r && ! dir.keep.contains (t.name.toLowerCase().trim())) g.push_back (&t);
                    if (g.size() < 2) continue;
                    bool allCentre = true;
                    for (auto* t : g) allCentre = allCentre && std::abs (t->pan) < 0.08f && ! t->panAuto;
                    if (! allCentre || dir.keep.contains (roleId (r))) continue;
                    const size_t n = g.size();
                    for (size_t i = 0; i < n; ++i)
                    {
                        float p;
                        if (n % 2 == 1 && i == n - 1) p = 0;                                       // an odd one out stays in the middle
                        else { const float step = (float) (i / 2 + 1) / (float) ((n + 1) / 2); p = (i % 2 == 0 ? -1.0f : 1.0f) * amount * (n > 2 ? step : 1.0f); }
                        if (std::abs (p) < 0.01f) continue;
                        auto* o = entry (g[i]->id);
                        o->setProperty ("pan", std::round (p * 1000.0f) / 1000.0f);
                        addWhy (o, juce::String (n) + " " + roleName (r) + " parts all in the middle: spread to " + juce::String (juce::roundToInt (std::abs (p) * 100)) + (p < 0 ? "% left" : "% right") + " so each is heard.");
                        ++panChanges;
                    }
                }
            }
            root->setProperty ("tracks", trList);

            // ---- the master: one fader keeps the song as loud as it was, with true peaks under -1 dBTP ----
            const float mixChange = (float) (10.0 * std::log10 (juce::jmax (1.0e-20, energyAfter) / juce::jmax (1.0e-20, energyBefore)));
            const float tp = (float) (double) a["master"]["output"]["truePeakDb"];
            const float mv = (float) (double) a["master"]["volume"];
            float masterChange = juce::jlimit (-9.0f, 9.0f, -mixChange);
            bool headroom = false;
            if (std::isfinite (tp) && tp + mixChange + masterChange > -1.0f) { masterChange = -1.5f - tp - mixChange; headroom = true; }
            const float newMv = juce::jlimit (0.0f, 1.5f, mv * dbToGain (masterChange));
            if (mv > 0.0f && std::abs (gainToDb (newMv / mv)) >= 0.5f)
            {
                auto* m = new juce::DynamicObject();
                m->setProperty ("volume", std::round (newMv * 10000.0f) / 10000.0f);
                juce::String why;
                if (! headroom) why << "The changes move the mix " << signedDb (mixChange) << "; the master makes up for it so the song stays as loud as it was.";
                else why << "The master peaked at " << juce::String (tp, 1) << " dBTP" << (tp > -0.3f ? " (clipping)" : "") << "; this keeps the true peaks under -1 dBTP"
                         << (mixChange < -0.5f ? " and makes up some of the " + signedDb (mixChange) + " the changes took away" : juce::String()) << ". Master mode will make it loud again later.";
                m->setProperty ("why", why);
                root->setProperty ("master", juce::var (m));
            }

            juce::String summary;
            summary << "Balanced (" << genre.name << ") around " << anchorWord << ": " << levelChanges << " level and " << panChanges << " pan change" << (panChanges == 1 ? "" : "s") << ".";
            if (skipped > 0) summary << " " << skipped << " automated fader" << (skipped == 1 ? " was" : "s were") << " left alone.";
            if (! dir.heard.isEmpty()) summary << " Direction: " << dir.heard.joinIntoString (", ") << ".";
            summary << " Track changes move the mix " << signedDb (mixChange) << "; the master evens that out.";
            root->setProperty ("summary", summary);
            return juce::JSON::toString (juce::var (root), false);
        }

        juce::String refine (const juce::String& beforeJson, const juce::String& afterJson, const juce::String& planJson,
                             const juce::String& settingsJson, int iteration, juce::StringArray& notes, juce::String& error) override
        {
            juce::var b, a, st;
            if (juce::JSON::parse (beforeJson, b).failed() || juce::JSON::parse (afterJson, a).failed()) { error = "Sugar couldn't read its measurements."; return {}; }
            juce::JSON::parse (settingsJson, st);
            local::S before, after;
            if (! local::parse (b, before, error) || ! local::parse (a, after, error)) return {};
            juce::StringArray problems;
            Plan plan = Plan::fromJson (planJson, problems);
            if (! problems.isEmpty()) { error = problems.joinIntoString (" "); return {}; }
            auto knobs = local::readKnobs (st, b, before);
            if (! local::refine (plan, before, after, knobs, iteration, notes)) return {};
            return plan.toJson();
        }
    };
}

std::unique_ptr<Provider> createLocalProvider() { return std::make_unique<LocalProvider>(); }

juce::StringArray describeDirection (const juce::String& direction)
{
    return readDirection (direction, {}).heard;
}

}
