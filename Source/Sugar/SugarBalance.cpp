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

namespace
{
    bool centreRole (Role r) { return r == Role::LeadVocal || r == Role::Kick || r == Role::Bass || r == Role::Snare; }
    bool spreadRole (Role r) { return r == Role::BackingVocal || r == Role::Harmonic || r == Role::Percussion || r == Role::HiHat; }

}   // namespace


namespace
{
    float dbToGain (float db) { return std::pow (10.0f, db / 20.0f); }
    float gainToDb (float g)  { return 20.0f * std::log10 (juce::jmax (1.0e-5f, g)); }
    juce::String signedDb (float db) { return (db >= 0 ? "+" : "") + juce::String (db, 1) + " dB"; }

    // =========================================================================
    class LocalProvider : public Provider
    {
    public:
        juce::String getName() const override { return "Sugar local engine 0.3"; }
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
                if (! knobs.heard.isEmpty()) plan.notes.insert (0, "Direction read as: " + knobs.heard.joinIntoString ("; ") + ".");
                if (! knobs.intent.unknown.isEmpty()) plan.notes.add ("Words in the direction Sugar didn't use: " + knobs.intent.unknown.joinIntoString (", ") + ".");
                return plan.toJson();
            }
            if (mode != "balance" && mode.isNotEmpty()) { error = "The local engine doesn't do \"" + mode + "\"."; return {}; }
            juce::StringArray genreReasons;
            const Genre& genre = s["genre"].toString().isEmpty() || s["genre"].toString() == "automatic" ? guessGenre (a, genreReasons) : genreById (s["genre"].toString());

            const float warmthKnob = juce::jlimit (0.0f, 1.0f, (float) (double) s.getProperty ("warmth", 0.5));
            const float intensity  = juce::jlimit (0.0f, 1.0f, (float) (double) s.getProperty ("intensity", 0.5));
            const float spaceKnob  = juce::jlimit (0.0f, 1.0f, (float) (double) s.getProperty ("space", 0.5));

            struct T { int id; juce::String name; Role role; float conf; float L; float active; float vol, pan; bool volAuto, panAuto, mute; bool isSubmix; float submixVolume; Priority prio; };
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
                    t.prio = priorityFromId (v["identification"]["priority"].toString());
                    if (auto* pr = s["priorities"].getDynamicObject())
                        if (auto pv = pr->getProperty (juce::String (t.id)); ! pv.isVoid() && priorityFromId (pv.toString()) != Priority::Unknown) t.prio = priorityFromId (pv.toString());
                    tracks.push_back (t); names.add (t.name);
                }
            const auto dir = readMixIntent (s["direction"].toString(), names);
            for (auto& t : tracks) if (auto q = dir.priorityFor (t.role, t.name); q != Priority::Unknown) t.prio = q;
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

            auto offsetFor = [&] (Role r, Priority p)
            {
                float o = local::usualOffset (r, p, &genre);
                if (r == Role::Kick || r == Role::Bass) o += 2.0f * w;
                if (r == Role::HiHat) o -= 2.0f * w;
                if (r == Role::Percussion) o -= 1.0f * w;
                if (r == Role::LeadVocal || r == Role::BackingVocal) o -= 0.5f * w;
                if (r == Role::Kick || r == Role::Snare || r == Role::Drums) o += (intensity - 0.5f) * 3.0f + dir.punch;
                if (dir.power && (r == Role::Kick || r == Role::Bass || r == Role::Drums)) o += 1.0f;   // "powerful"
                if (r == Role::Fx) o += (space - 0.5f) * 4.0f;
                if (r == Role::BackingVocal) o += (space - 0.5f) * 2.0f;
                if (spreadRole (r) || r == Role::Fx) o -= juce::jmin (4.5f, 7.0f * std::log10 ((float) juce::jmax (1, count[r])));
                return o;
            };
            auto wish = [&] (const T& t) { return dir.levelDb (t.role, t.name); };
            const float refL = anchor->L - offsetFor (anchor->role, anchor->prio) - wish (*anchor);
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
            int protectedParts = 0;
            for (auto& t : tracks)
            {
                if (! usable (t)) continue;
                Move m; m.t = &t; m.e = std::pow (10.0, t.L / 10.0) * t.active;
                energyBefore += m.e;
                const bool fixed = ! dir.allows (t.role, t.name, Proc::Level);   // left alone, or its level protected
                if (t.volAuto) { if (&t != anchor) ++skipped; }
                else if (fixed) ++protectedParts;
                else m.movable = true;
                if (m.movable && &t != anchor)
                {
                    // Sugar 0.3: a window around where the part usually sits for what it is in the song; a part inside
                    // it stays, a part outside moves toward its nearest edge (no further)
                    const float target = refL + offsetFor (t.role, t.prio) + wish (t);
                    const float half = local::windowHalf (t.prio, intensity);
                    const float edge = t.L < target - half ? target - half : t.L > target + half ? target + half : t.L;
                    const float trust = t.role == Role::Unknown ? 0.3f : juce::jlimit (0.4f, 1.0f, t.conf + 0.2f);
                    const bool asked = std::abs (wish (t)) > 0.1f;
                    m.c = juce::jlimit (t.role == Role::Unknown ? -3.0f : -cap, t.role == Role::Unknown ? 3.0f : cap, (edge - t.L) * (asked ? 1.0f : juce::jmin (1.0f, strength + 0.3f)) * trust);
                    if (std::abs (m.c) < 0.75f) m.c = 0;   // close enough: leave it
                    const auto rn = juce::String (roleName (t.role));
                    m.why = rn.substring (0, 1).toUpperCase() + rn.substring (1) + " (" + priorityName (t.prio) + "): " + signedDb (t.L - refL).dropLastCharacters (3) + " LU against " + anchorWord
                            + "; " + juce::String (offsetFor (t.role, t.prio) + wish (t) - half, 1) + " to " + juce::String (offsetFor (t.role, t.prio) + wish (t) + half, 1) + " LU is its window"
                            + (asked ? " (with your " + signedDb (wish (t)) + ")" : juce::String()) + ".";
                }
                moves.push_back (m);
            }
            // kick and bass keep the distance the genre has between them, even when one of them hit its limit
            // (a kick 12 LU too loud moves 6; the bass beside it has to follow, or it ends up lost under the kick)
            {
                Move* km = nullptr; Move* bm = nullptr;
                for (auto& m : moves)
                {
                    if (m.t->role == Role::Kick && (km == nullptr || m.t->L > km->t->L)) km = &m;
                    if (m.t->role == Role::Bass && (bm == nullptr || m.t->L > bm->t->L)) bm = &m;
                }
                if (km != nullptr && bm != nullptr && bm->movable && bm->t != anchor)
                {
                    const float usual = offsetFor (Role::Bass, bm->t->prio) + wish (*bm->t) - offsetFor (km->t->role, km->t->prio) - wish (*km->t);
                    const float now = (bm->t->L + bm->c) - (km->t->L + km->c);
                    const float need = usual - now;
                    if (std::abs (need) >= 2.0f)
                    {
                        const float add = need - (need > 0 ? 1.0f : -1.0f);
                        bm->c = juce::jlimit (-cap - 3.0f, cap + 3.0f, bm->c + add);
                        bm->why << " With the kick's move it would sit " << juce::String (-now, 1) << " LU under it where about " << juce::String (-usual, 1)
                                << " is usual, so it follows by " << signedDb (add) << ".";
                    }
                }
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
                if (! dir.allows (t.role, t.name, Proc::Pan)) continue;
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
                        if (usable (t) && t.role == r && dir.allows (t.role, t.name, Proc::Pan)) g.push_back (&t);
                    if (g.size() < 2) continue;
                    bool allCentre = true;
                    for (auto* t : g) allCentre = allCentre && std::abs (t->pan) < 0.08f && ! t->panAuto;
                    if (! allCentre) continue;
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
            if (protectedParts > 0) summary << " " << protectedParts << " part" << (protectedParts == 1 ? "'s level was" : "s' levels were") << " kept as the direction asked.";
            if (! dir.rules.empty()) summary << " Direction read as: " << dir.describe().joinIntoString ("; ") << ".";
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
    return readMixIntent (direction, {}).describe();
}

}
