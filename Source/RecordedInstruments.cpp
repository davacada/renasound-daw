#include "RecordedInstruments.h"
#include "SoundInstrument.h"
#include "BinaryData.h"

namespace rs::recorded
{

namespace
{
    // the built-in ones are unpacked next to RENASOUND's settings; a new set (another app version) unpacks again
    juce::File builtInFolder()
    {
       #if JUCE_MAC
        const char* sub = "Application Support/Renasound";
       #else
        const char* sub = "Renasound";
       #endif
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile (sub).getChildFile ("Recorded Instruments");
    }

    juce::File unpackBuiltIns()
    {
        auto dir = builtInFolder();
        const auto stamp = juce::String (BinaryData::RecordedInstruments_zipSize);
        auto stampFile = dir.getChildFile (".version");
        if (stampFile.loadFileAsString() == stamp) return dir;

        dir.createDirectory();
        juce::MemoryInputStream in (BinaryData::RecordedInstruments_zip, (size_t) BinaryData::RecordedInstruments_zipSize, false);
        juce::ZipFile zip (in);
        if (zip.uncompressTo (dir, true).wasOk()) stampFile.replaceWithText (stamp);
        return dir;
    }

    void addFrom (const juce::File& root, bool builtIn, std::vector<Instrument>& out)
    {
        std::vector<Instrument> found;
        for (const auto& d : juce::RangedDirectoryIterator (root, false, "*", juce::File::findDirectories))
        {
            auto sfzs = d.getFile().findChildFiles (juce::File::findFiles, false, "*.sfz");
            if (sfzs.isEmpty()) continue;
            found.push_back ({ d.getFile().getFileName(), sfzs.getFirst(), builtIn });
        }
        std::sort (found.begin(), found.end(), [] (auto& a, auto& b) { return a.name.compareNatural (b.name) < 0; });
        out.insert (out.end(), found.begin(), found.end());
    }
}

juce::File Instrument::firstSample() const
{
    // the first sample the SFZ names
    for (auto line : juce::StringArray::fromLines (sfz.loadFileAsString()))
        if (line.contains ("sample="))
        {
            auto rest = line.fromFirstOccurrenceOf ("sample=", false, false);
            // a file name can have spaces: up to the next "opcode="
            auto end = rest.length();
            for (int i = 0; i < rest.length(); ++i)
                if (rest[i] == ' ')
                {
                    const auto word = rest.substring (i + 1).upToFirstOccurrenceOf (" ", false, false);
                    if (word.containsChar ('=')) { end = i; break; }
                }
            return sfz.getSiblingFile (rest.substring (0, end).trim());
        }
    return {};
}

std::vector<Instrument> list()
{
    std::vector<Instrument> out;
    addFrom (unpackBuiltIns(), true, out);
    addFrom (soundinst::instrumentsFolder(), false, out);
    return out;
}

} // namespace rs::recorded
