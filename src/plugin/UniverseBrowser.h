#pragma once

#include "plugin/UniverseLibrary.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace atomsphere::plugin
{
class UniverseBrowser final : public juce::Component, private juce::ListBoxModel
{
public:
    enum class Command { open, saveAs, load, close };
    using Handler = std::function<void(Command, juce::File)>;
    UniverseBrowser(UniverseLibrary, Handler);
    ~UniverseBrowser() override;
    void resized() override;
    void paint(juce::Graphics&) override;

private:
    int getNumRows() override { return static_cast<int>(rows.size()); }
    void paintListBoxItem(int, juce::Graphics&, int, int, bool) override;
    juce::String getTooltipForRow(int) override;
    void selectedRowsChanged(int) override;
    void listBoxItemDoubleClicked(int row, const juce::MouseEvent&) override { loadRow(row); }
    void returnKeyPressed(int row) override { loadRow(row); }
    void loadRow(int);
    void filter(const juce::File& keep = {});
    void edit(UniverseLibrary::Action);

    UniverseLibrary library;
    Handler handle;
    std::vector<UniverseLibrary::Entry> rows;
    juce::TextButton open { "Open file..." }, save { "Save as..." }, close { "Close" };
    juce::TextButton recent { "Recent" }, favourites { "Favourites" }, folders { "By folder" };
    juce::TextEditor search;
    juce::ListBox list { "Universe files" };
    juce::Label empty;
    juce::TextButton load { "Load selected" }, pin { "Add favourite" }, forget { "Forget" };
};
}
