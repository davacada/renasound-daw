#include "LcsProvider.h"
#include "LcsEngine.h"

// =============================================================================
//  limón con sal. — providers: the registry, settings, and the external models
//
//  An external model gets a system prompt that explains the two answers it may
//  give (a composition plan, or a full performance), the instruments, and the
//  rules (song beats, the chords and the grid of the session); and a message with
//  the session, the request and how the direction was read. Its answer is only
//  data: it is parsed, a plan is played by the local composer, a performance is
//  checked by validate() like an imported file, and both are listened back to.
// =============================================================================
namespace rs::lcs
{

// -----------------------------------------------------------------------------
//  Settings (RENASOUND's own settings file, never the project)
// -----------------------------------------------------------------------------
namespace
{
    std::unique_ptr<juce::PropertiesFile> openSettings()
    {
        juce::PropertiesFile::Options o;
        o.applicationName = "limon";
        o.filenameSuffix = "settings";
        o.folderName = "Renasound";
        o.osxLibrarySubFolder = "Application Support";
        o.commonToAllUsers = false;
        return std::make_unique<juce::PropertiesFile> (o);
    }
}

ProviderSettings ProviderSettings::load()
{
    ProviderSettings s;
    auto f = openSettings();
    s.kind = f->getValue ("kind", "local");
    if (findProviderKind (s.kind) == nullptr) s.kind = "local";
    const auto* k = findProviderKind (s.kind);
    s.model = f->getValue ("model." + s.kind, k != nullptr ? k->defaultModel : juce::String());
    s.endpoint = f->getValue ("endpoint." + s.kind, k != nullptr ? k->defaultEndpoint : juce::String());
    s.enabled = f->getBoolValue ("enabled." + s.kind, false);
    return s;
}

void ProviderSettings::save() const
{
    auto f = openSettings();
    f->setValue ("kind", kind);
    f->setValue ("model." + kind, model);
    f->setValue ("endpoint." + kind, endpoint);
    f->setValue ("enabled." + kind, enabled);
    f->saveIfNeeded();
}

juce::String whatIsSent()
{
    return "Sent to the provider you choose: the song's key, tempo, chords, sections and groove, the names and roles of its parts, "
           "the notes of a MIDI part you ask it to humanise or vary, your direction and lyrics. Never audio, never files.";
}

// -----------------------------------------------------------------------------
//  The external models
// -----------------------------------------------------------------------------
namespace
{
    juce::String instrumentList()
    {
        juce::String s;
        for (auto& i : instruments()) s << "- " << i.id << " (" << i.name << ", MIDI " << i.low << "-" << i.high << ", good for " << i.goodFor.joinIntoString (", ") << ")\n";
        return s;
    }

    juce::String systemPrompt()
    {
        return juce::String::fromUTF8 ("You are the composition reasoning of \"lim\xc3\xb3n con sal.\", an intelligent session musician inside the RENASOUND DAW.\n")
            + "You receive a session analysis (limon.session/1: key, tempo, beats per bar, chords in song beats, sections, groove, the parts and their roles), "
              "a request (limon.request/1: mode, part, instrument, region in song beats, knobs 0..1 for expression, complexity, density and human feel, "
              "creative direction, lyrics, emotion, improvise) and how RENASOUND's local reader understood the direction.\n\n"
              "Answer with ONE JSON object and nothing else, in one of two forms.\n\n"
              "1) A composition plan, which RENASOUND's composer plays (preferred: it keeps the result in time, in the song's harmony and playable):\n"
              "{\"schema\":\"limon.plan/1\",\"summary\":\"one line\",\"part\":\"piano|melody|counter|chords|pad|arp|bass|drums\",\"instrument\":\"<id>\",\n"
              " \"density\":0..1,\"complexity\":0..1,\"expression\":0..1,\"improvise\":true|false,\n"
              " \"intent\":{\"items\":[{\"kind\":\"technique|quality|style|emotion\",\"id\":\"...\",\"negative\":false,\"target\":\"\"}]},\n"
              " \"intensity\":[[bar,0..1],...],\"reasoning\":\"why, briefly\"}\n"
              "  technique ids: broken-chords, arpeggio, runs, ostinato, chromatic, counterpoint, block-chords, octaves, ornaments, silence, improvisation, rubato, development, crossing, pedal-tone, call-response, repetition\n"
              "  quality ids: density, complexity, register, articulation, dynamics, brightness, tension, syncopation, swing, build, expression (negative=true lowers it)\n"
              "  style ids: neoclassical, latin, reggaeton, pop, electronic, hiphop, rock, jazz, folk, cinematic\n"
              "  emotion ids: tender, melancholic, hopeful, joyful, intense, dark, dreamy, romantic, angry, playful, nostalgic, epic\n"
              "  intensity: bars counted from the region's start (0 = its first bar), values 0..1, at least a start and an end point.\n\n"
              "2) A full performance, when specific notes matter:\n"
              "{\"schema\":\"limon.performance/1\",\"provider\":\"<model>\",\"mode\":\"<request mode>\",\"basedOn\":\"<session fingerprint>\",\"summary\":\"...\",\"notes\":[\"...\"],\n"
              " \"parts\":[{\"name\":\"...\",\"role\":\"...\",\"instrument\":\"<id>\",\"startBeat\":0,\"endBeat\":64,\"why\":\"...\",\n"
              "   \"notes\":[{\"p\":60,\"s\":0.0,\"l\":0.5,\"v\":0.7}]}]}\n"
              "  p = MIDI pitch, s = start in song beats (beat 0 = the song's start), l = length in beats, v = velocity 0..1.\n"
              "  Keep onsets on sixteenths, eighth-note triplets or sextuplets; follow the session's chords; stay inside the instrument's range; "
              "at most 12 parts and 3000 notes; a piano part may use both hands (no more than five notes and an octave per hand at once).\n\n"
              "Instruments (ids):\n" + instrumentList()
            + "\nThe direction may contain negative instructions (\"avoid\", \"no\", \"without\", \"sin\", \"evita\"): never do what is refused. "
              "Develop ideas rather than repeating them, especially when improvise is true. No prose outside the JSON.";
    }

    juce::String extractJson (const juce::String& text)
    {
        auto t = text.trim();
        if (t.startsWith ("```")) t = t.fromFirstOccurrenceOf ("\n", false, false).upToLastOccurrenceOf ("```", false, false);
        const int a = t.indexOfChar ('{'), b = t.lastIndexOfChar ('}');
        return a >= 0 && b > a ? t.substring (a, b + 1) : juce::String();
    }

    juce::String post (const juce::String& url, const juce::String& body, const juce::String& headers, int& status, const std::function<bool()>& stop, juce::String& err)
    {
        auto u = juce::URL (url).withPOSTData (body);
        auto opts = juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inPostData)
                        .withExtraHeaders (headers)
                        .withConnectionTimeoutMs (240000)
                        .withStatusCode (&status)
                        .withHttpRequestCmd ("POST")
                        .withProgressCallback ([stop] (int, int) { return ! (stop && stop()); });
        auto stream = u.createInputStream (opts);
        if (stream == nullptr) { err = "Couldn't reach " + juce::URL (url).getDomain() + " (no connection, or the address is wrong)."; return {}; }
        return stream->readEntireStreamAsString();
    }

    class RemoteProvider : public Provider
    {
    public:
        RemoteProvider (const ProviderKind& k, ProviderSettings s, juce::String key) : kind (k), settings (std::move (s)), apiKey (std::move (key)) {}
        juce::String getName() const override { return kind.name + " (" + settings.model + ")"; }
        bool isLocal() const override { return false; }
        bool canRefine() const override { return true; }

        juce::String perform (const juce::String& sessionJson, const juce::String& requestJson, juce::String& error) override
        {
            const auto user = userMessage (sessionJson, requestJson, {}, {});
            return answer (sessionJson, requestJson, ask (user, error), error);
        }

        juce::String refine (const juce::String& sessionJson, const juce::String& requestJson, const juce::String& performanceJson,
                             const juce::String& evaluationJson, juce::String& error) override
        {
            const auto user = userMessage (sessionJson, requestJson, performanceJson, evaluationJson);
            return answer (sessionJson, requestJson, ask (user, error), error);
        }

    private:
        juce::String userMessage (const juce::String& sessionJson, const juce::String& requestJson, const juce::String& perfJson, const juce::String& evalJson) const
        {
            juce::var req; juce::JSON::parse (requestJson, req);
            const auto reading = readDirection (req["direction"].toString()).intent;
            juce::String u;
            u << "SESSION:\n" << sessionJson << "\n\nREQUEST:\n" << requestJson << "\n\nTHE DIRECTION AS READ LOCALLY (keyword based):\n"
              << juce::JSON::toString (reading.toVar(), true) << "\n" << reading.describe() << "\n";
            if (perfJson.isNotEmpty())
                u << "\nYOUR PREVIOUS ANSWER, AS PLAYED:\n" << perfJson.substring (0, 60000) << "\n\nWHAT LISTENING BACK FOUND (scores 0..1, problems):\n" << evalJson
                  << "\n\nAnswer again (same two forms), fixing those problems and keeping what worked.\n";
            return u;
        }

        juce::String ask (const juce::String& user, juce::String& error)
        {
            int status = 0;
            juce::String response;
            if (kind.id == "anthropic")
            {
                auto* body = new juce::DynamicObject();
                body->setProperty ("model", settings.model);
                body->setProperty ("max_tokens", 16000);
                body->setProperty ("system", systemPrompt());
                juce::Array<juce::var> msgs;
                auto* m = new juce::DynamicObject(); m->setProperty ("role", "user"); m->setProperty ("content", user); msgs.add (juce::var (m));
                body->setProperty ("messages", msgs);
                const auto endpoint = settings.endpoint.isNotEmpty() ? settings.endpoint : kind.defaultEndpoint;
                response = post (endpoint.trimCharactersAtEnd ("/") + "/v1/messages", juce::JSON::toString (juce::var (body), true),
                                 "x-api-key: " + apiKey + "\r\nanthropic-version: 2023-06-01\r\ncontent-type: application/json", status, shouldStop, error);
                if (response.isEmpty()) return {};
                juce::var v; juce::JSON::parse (response, v);
                if (status >= 400 || v["type"].toString() == "error")
                { error = "Anthropic API: " + (v["error"]["message"].toString().isNotEmpty() ? v["error"]["message"].toString() : "HTTP " + juce::String (status)); return {}; }
                juce::String text;
                if (auto* a = v["content"].getArray()) for (auto& c : *a) if (c["type"].toString() == "text") text << c["text"].toString();
                return text;
            }
            // OpenAI-compatible chat completions (OpenAI, Ollama, LM Studio, ...)
            auto* body = new juce::DynamicObject();
            body->setProperty ("model", settings.model);
            juce::Array<juce::var> msgs;
            auto* sys = new juce::DynamicObject(); sys->setProperty ("role", "system"); sys->setProperty ("content", systemPrompt()); msgs.add (juce::var (sys));
            auto* m = new juce::DynamicObject(); m->setProperty ("role", "user"); m->setProperty ("content", user); msgs.add (juce::var (m));
            body->setProperty ("messages", msgs);
            body->setProperty ("temperature", 0.8);
            juce::String headers = "Content-Type: application/json";
            if (apiKey.isNotEmpty()) headers << "\r\nAuthorization: Bearer " << apiKey;
            const auto endpoint = (settings.endpoint.isNotEmpty() ? settings.endpoint : kind.defaultEndpoint).trimCharactersAtEnd ("/");
            response = post (endpoint + "/chat/completions", juce::JSON::toString (juce::var (body), true), headers, status, shouldStop, error);
            if (response.isEmpty()) return {};
            juce::var v; juce::JSON::parse (response, v);
            if (status >= 400 || v.hasProperty ("error"))
            {
                const auto msg = v["error"].isObject() ? v["error"]["message"].toString() : v["error"].toString();
                error = kind.name + ": " + (msg.isNotEmpty() ? msg : "HTTP " + juce::String (status));
                return {};
            }
            if (auto* ch = v["choices"].getArray()) if (! ch->isEmpty()) return (*ch)[0]["message"]["content"].toString();
            error = kind.name + ": an answer without any text.";
            return {};
        }

        // a plan is played by the local composer; a performance goes back as it is (and is checked like any other)
        juce::String answer (const juce::String& sessionJson, const juce::String& requestJson, const juce::String& text, juce::String& error)
        {
            if (text.isEmpty()) return {};
            const auto json = extractJson (text);
            juce::var v;
            if (json.isEmpty() || juce::JSON::parse (json, v).failed() || ! v.isObject()) { error = getName() + " didn't answer with JSON."; return {}; }
            const auto schema = v["schema"].toString();
            if (schema == "limon.performance/1")
            {
                auto* o = v.getDynamicObject();
                o->setProperty ("provider", getName());
                return juce::JSON::toString (v, true);
            }
            if (schema != "limon.plan/1") { error = getName() + " answered with an unknown schema (" + schema.substring (0, 40) + ")."; return {}; }
            // the plan becomes the request the local composer plays
            juce::var rv; juce::JSON::parse (requestJson, rv);
            auto* r = rv.getDynamicObject();
            if (r == nullptr) { error = "The request isn't valid JSON."; return {}; }
            auto num01 = [&v] (const char* k, double& out) { if (v[k].isDouble() || v[k].isInt()) { out = juce::jlimit (0.0, 1.0, (double) v[k]); return true; } return false; };
            double d;
            if (num01 ("density", d)) r->setProperty ("density", d);
            if (num01 ("complexity", d)) r->setProperty ("complexity", d);
            if (num01 ("expression", d)) r->setProperty ("expression", d);
            if (v.hasProperty ("improvise")) r->setProperty ("improvise", (bool) v["improvise"]);
            const juce::StringArray parts { "piano", "melody", "counter", "chords", "pad", "arp", "bass", "drums" };
            if (parts.contains (v["part"].toString()) && rv["part"].toString() == "auto") r->setProperty ("part", v["part"]);
            if (findInstrument (v["instrument"].toString()) != nullptr && rv["instrument"].toString() == "auto") r->setProperty ("instrument", v["instrument"]);
            if (v["intent"].isObject()) r->setProperty ("intent", Intent::fromVar (v["intent"]).toVar());
            if (v["intensity"].isArray()) r->setProperty ("intensity", v["intensity"]);
            auto local = createLocalProvider();
            local->shouldStop = shouldStop;
            const auto perfJson = local->perform (sessionJson, juce::JSON::toString (rv, true), error);
            if (perfJson.isEmpty()) return {};
            juce::var pv; juce::JSON::parse (perfJson, pv);
            if (auto* po = pv.getDynamicObject())
            {
                po->setProperty ("provider", getName() + juce::String::fromUTF8 (" plan, played by lim\xc3\xb3n con sal."));
                juce::Array<juce::var> notes;
                if (v["summary"].toString().isNotEmpty()) notes.add ("Plan by " + getName() + ": " + v["summary"].toString().substring (0, 400));
                if (v["reasoning"].toString().isNotEmpty()) notes.add ("Why: " + v["reasoning"].toString().substring (0, 600));
                if (auto* old = pv["notes"].getArray()) for (auto& n : *old) notes.add (n);
                po->setProperty ("notes", notes);
            }
            return juce::JSON::toString (pv, true);
        }

        const ProviderKind& kind;
        ProviderSettings settings;
        juce::String apiKey;
    };

    std::vector<ProviderKind>& registry()
    {
        static std::vector<ProviderKind> kinds = []
        {
            std::vector<ProviderKind> v;
            ProviderKind local;
            local.id = "local"; local.local = true;
            local.name = juce::String::fromUTF8 ("Local musician (offline)");
            local.description = "Plays on this computer. No account, no key, no network.";
            local.create = [] (const ProviderSettings&, const juce::String&) { return createLocalProvider(); };
            v.push_back (local);

            ProviderKind a;
            a.id = "anthropic"; a.name = "Claude (Anthropic API)"; a.needsKey = true;
            a.description = "Claude models reason about the session and return a composition plan or a performance. Needs your Anthropic API key.";
            a.defaultModel = "claude-sonnet-5-5"; a.defaultEndpoint = "https://api.anthropic.com";
            a.suggestedModels = { "claude-opus-5-5", "claude-sonnet-5-5", "claude-haiku-5-5" };
            v.push_back (a);

            ProviderKind o;
            o.id = "openai"; o.name = "OpenAI-compatible API"; o.needsKey = true; o.keyOptional = true; o.needsEndpoint = true;
            o.description = "Any server that speaks the OpenAI chat API: OpenAI, or a local model through Ollama (http://localhost:11434/v1) or LM Studio (http://localhost:1234/v1). A key only if the server wants one.";
            o.defaultEndpoint = "https://api.openai.com/v1";
            o.suggestedModels = {};
            v.push_back (o);
            // the remote kinds share one implementation
            for (auto& k : v)
                if (! k.local)
                {
                    const auto id = k.id;
                    k.create = [id] (const ProviderSettings& s, const juce::String& key) -> std::unique_ptr<Provider>
                    {
                        return std::make_unique<RemoteProvider> (*findProviderKind (id), s, key);
                    };
                }
            return v;
        }();
        return kinds;
    }
}

const std::vector<ProviderKind>& providerKinds() { return registry(); }

const ProviderKind* findProviderKind (const juce::String& id)
{
    for (auto& k : registry()) if (k.id == id) return &k;
    return nullptr;
}

void registerProviderKind (ProviderKind k)
{
    auto& r = registry();
    for (auto& x : r) if (x.id == k.id) { x = std::move (k); return; }
    r.push_back (std::move (k));
}

std::unique_ptr<Provider> createProvider (const ProviderSettings& s, const juce::String& apiKey, juce::String& why)
{
    const auto* k = findProviderKind (s.kind);
    if (k == nullptr || k->local || k->create == nullptr) return createLocalProvider();
    if (! s.enabled) { why = k->name + " isn't switched on, so the local musician plays."; return createLocalProvider(); }
    if (s.model.trim().isEmpty()) { why = k->name + ": no model chosen, so the local musician plays."; return createLocalProvider(); }
    if (k->needsKey && ! k->keyOptional && apiKey.isEmpty()) { why = k->name + ": no API key saved, so the local musician plays."; return createLocalProvider(); }
    return k->create (s, apiKey);
}

}
