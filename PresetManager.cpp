#include "PresetManager.h"

#include <algorithm>

namespace kene
{
namespace
{
    Preset factoryPreset (const char* name, ScratchMode mode, float amount, float speed, float variation)
    {
        Preset p;
        p.name = name;
        p.settings.mode = mode;
        p.settings.amount = amount;
        p.settings.speed = speed;
        p.settings.variation = variation;
        p.factory = true;
        return p;
    }

    constexpr const char* extension = ".kenepreset";
}

juce::File PresetManager::defaultDirectory()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
        .getChildFile ("KENE Audio")
        .getChildFile ("Scratch Generator")
        .getChildFile ("Presets");
}

PresetManager::PresetManager (juce::File userDirectory) : directory (std::move (userDirectory))
{
    refresh();
}

void PresetManager::refresh()
{
    list = {
        factoryPreset ("Default",          ScratchMode::dj,          0.60f, 1.00f, 0.50f),
        factoryPreset ("Classic Baby",     ScratchMode::baby,        0.55f, 1.00f, 0.20f),
        factoryPreset ("Vocal Chop",       ScratchMode::vocal,       0.50f, 1.00f, 0.40f),
        factoryPreset ("Spin It Back",     ScratchMode::backspin,    0.30f, 1.00f, 0.35f),
        factoryPreset ("Transformer Gate", ScratchMode::transformer, 0.75f, 1.00f, 0.30f),
        factoryPreset ("Crab Frenzy",      ScratchMode::crab,        0.70f, 1.50f, 0.45f),
        factoryPreset ("Rewind",           ScratchMode::reverse,     0.40f, 1.00f, 0.40f),
        factoryPreset ("Wild Card",        ScratchMode::random,      0.80f, 1.25f, 0.90f),
    };

    auto files = directory.findChildFiles (juce::File::findFiles, false, juce::String ("*") + extension);
    std::vector<Preset> user;

    for (const auto& file : files)
    {
        const auto xml = juce::XmlDocument::parse (file);

        if (xml == nullptr || ! xml->hasTagName ("KENEPreset"))
            continue;

        Preset p;
        p.name = xml->getStringAttribute ("name", file.getFileNameWithoutExtension());
        p.settings.amount = juce::jlimit (0.0f, 1.0f, (float) xml->getDoubleAttribute ("amount", 0.6));
        p.settings.speed = juce::jlimit (0.25f, 4.0f, (float) xml->getDoubleAttribute ("speed", 1.0));
        p.settings.variation = juce::jlimit (0.0f, 1.0f, (float) xml->getDoubleAttribute ("variation", 0.5));
        p.settings.mode = static_cast<ScratchMode> (juce::jlimit (0, (int) ScratchMode::count - 1,
                                                                  xml->getIntAttribute ("mode", 0)));
        p.dryWet = juce::jlimit (0.0f, 1.0f, (float) xml->getDoubleAttribute ("dryWet", 1.0));
        user.push_back (p);
    }

    std::sort (user.begin(), user.end(),
               [] (const Preset& a, const Preset& b) { return a.name.compareNatural (b.name) < 0; });

    list.insert (list.end(), user.begin(), user.end());
}

int PresetManager::indexOf (const juce::String& name) const
{
    for (size_t i = 0; i < list.size(); ++i)
        if (list[i].name.equalsIgnoreCase (name))
            return (int) i;

    return -1;
}

juce::File PresetManager::fileFor (const juce::String& name) const
{
    return directory.getChildFile (juce::File::createLegalFileName (name) + extension);
}

juce::String PresetManager::save (const juce::String& rawName, const ScratchSettings& settings, float dryWet)
{
    const auto name = rawName.trim();

    if (name.isEmpty() || juce::File::createLegalFileName (name).isEmpty())
        return "Please enter a preset name.";

    const int existing = indexOf (name);

    if (existing >= 0 && list[(size_t) existing].factory)
        return "Factory presets cannot be overwritten.";

    juce::XmlElement xml ("KENEPreset");
    xml.setAttribute ("name", name);
    xml.setAttribute ("amount", (double) settings.amount);
    xml.setAttribute ("speed", (double) settings.speed);
    xml.setAttribute ("variation", (double) settings.variation);
    xml.setAttribute ("mode", (int) settings.mode);
    xml.setAttribute ("dryWet", (double) dryWet);

    if (directory.createDirectory().failed() || ! xml.writeTo (fileFor (name)))
        return "Could not write the preset file.";

    refresh();
    return {};
}

bool PresetManager::remove (const juce::String& name)
{
    const int i = indexOf (name);

    if (i < 0 || list[(size_t) i].factory)
        return false;

    const bool ok = fileFor (list[(size_t) i].name).deleteFile();
    refresh();
    return ok;
}

} // namespace kene
