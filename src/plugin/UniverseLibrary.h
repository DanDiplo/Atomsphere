#pragma once

#include <juce_core/juce_core.h>
#include <algorithm>

namespace atomsphere::plugin
{
// A per-user index of explicitly opened or saved files. Accessed on the
// message thread only, outside project and Universe state.
struct UniverseLibrary
{
    struct Entry { juce::File file; bool favourite; };
    std::vector<Entry> entries;
    juce::File index;

    explicit UniverseLibrary(juce::File location = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getChildFile("Atomsphere/Library.xml")) : index(std::move(location))
    {
        if (index.getSize() <= 0 || index.getSize() > 1024 * 1024)
            return;
        if (auto xml = juce::XmlDocument::parse(index))
            if (xml->hasTagName("Universes"))
                for (auto* child : xml->getChildWithTagNameIterator("Universe"))
                {
                    const auto path = child->getStringAttribute("path");
                    if (juce::File::isAbsolutePath(path) && path.endsWithIgnoreCase(".atomsphere"))
                        entries.push_back({ juce::File(path), child->getBoolAttribute("favourite") });
                    if (entries.size() == capacity)
                        break;
                }
    }

    enum class View { recent, favourites, folders };
    std::vector<Entry> matching(View view, const juce::String& query) const
    {
        std::vector<Entry> result;
        const auto term = query.trim();
        for (const auto& entry : entries)
            if ((view != View::favourites || entry.favourite)
                && (term.isEmpty() || entry.file.getFullPathName().containsIgnoreCase(term)))
                result.push_back(entry);
        if (view == View::folders)
            std::ranges::sort(result, [](const auto& a, const auto& b) {
                const int directory = a.file.getParentDirectory().getFullPathName().compareNatural(b.file.getParentDirectory().getFullPathName());
                return directory == 0 ? a.file.getFileName().compareNatural(b.file.getFileName()) < 0 : directory < 0;
            });
        return result;
    }

    enum class Action { remember, toggleFavourite, forget };

    bool update(const juce::File& file, Action action = Action::remember)
    {
        auto found = std::ranges::find(entries, file, &Entry::file);
        const bool favourite = found != entries.end() && found->favourite;
        if (found != entries.end() && action == Action::toggleFavourite)
            found->favourite = !favourite;
        else
        {
            if (found != entries.end())
                entries.erase(found);
            if (action != Action::forget)
                entries.insert(entries.begin(), { file, action == Action::toggleFavourite || favourite });
        }
        if (entries.size() > capacity)
        {
            auto oldest = std::find_if(entries.rbegin(), entries.rend(), [](const auto& item) { return !item.favourite; });
            if (oldest == entries.rend() || oldest.base() == entries.begin() + 1)
                return false;
            entries.erase(std::prev(oldest.base()));
        }
        juce::XmlElement xml("Universes");
        for (const auto& entry : entries)
        {
            auto* child = xml.createNewChildElement("Universe");
            child->setAttribute("path", entry.file.getFullPathName());
            child->setAttribute("favourite", entry.favourite);
        }
        return index.getParentDirectory().createDirectory().wasOk() && xml.writeTo(index);
    }
    static constexpr std::size_t capacity = 64;
};
}
