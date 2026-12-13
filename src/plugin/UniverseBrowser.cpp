#include "plugin/UniverseBrowser.h"
#include "plugin/AtomsphereLookAndFeel.h"

namespace atomsphere::plugin
{
UniverseBrowser::UniverseBrowser(UniverseLibrary source, Handler callback)
    : library(std::move(source)), handle(std::move(callback))
{
    setTitle("Universes");
    for (auto* button : { &open, &save, &close, &recent, &favourites, &folders, &load, &pin, &forget })
        addAndMakeVisible(*button);
    open.onClick = [this] { handle(Command::open, {}); };
    save.onClick = [this] { handle(Command::saveAs, {}); };
    close.onClick = [this] { handle(Command::close, {}); };
    open.setTooltip("Open a Universe from disk on the selected A/B side.");
    save.setTooltip("Save the current A/B side to a Universe file.");
    for (auto* tab : { &recent, &favourites, &folders })
    {
        tab->setRadioGroupId(1);
        tab->setClickingTogglesState(true);
        tab->setColour(juce::TextButton::buttonOnColourId, theme::accent);
        tab->setColour(juce::TextButton::textColourOnId, theme::background);
        tab->onClick = [this] { filter(); };
    }
    recent.setToggleState(true, juce::dontSendNotification);
    search.setTitle("Search Universes");
    search.setExplicitFocusOrder(1);
    search.setColour(juce::TextEditor::textColourId, theme::text);
    search.setTextToShowWhenEmpty("Search name or folder", theme::muted);
    search.setColour(juce::TextEditor::backgroundColourId, theme::background);
    search.setColour(juce::TextEditor::outlineColourId, theme::border);
    search.setColour(juce::TextEditor::focusedOutlineColourId, theme::accent);
    search.onTextChange = [this] { filter(); };
    search.onReturnKey = [this] { loadRow(list.getSelectedRow()); };
    search.onEscapeKey = [this] { handle(Command::close, {}); };
    addAndMakeVisible(search);
    list.setModel(this);
    list.setExplicitFocusOrder(2);
    list.setRowHeight(41);
    list.setColour(juce::ListBox::backgroundColourId, theme::background);
    addAndMakeVisible(list);
    empty.setJustificationType(juce::Justification::centred);
    empty.setColour(juce::Label::textColourId, theme::muted);
    empty.setInterceptsMouseClicks(false, false);
    addAndMakeVisible(empty);
    load.onClick = [this] { loadRow(list.getSelectedRow()); };
    load.setColour(juce::TextButton::buttonColourId, theme::accent);
    load.setColour(juce::TextButton::textColourOffId, theme::background);
    pin.onClick = [this] { edit(UniverseLibrary::Action::toggleFavourite); };
    forget.onClick = [this] { edit(UniverseLibrary::Action::forget); };
    forget.setTooltip("Remove the listing. The file stays on disk.");
    filter();
}

UniverseBrowser::~UniverseBrowser()
{
    list.setModel(nullptr);
}

void UniverseBrowser::resized()
{
    auto area = getLocalBounds().reduced(10);
    auto actions = area.removeFromTop(30);
    close.setBounds(actions.removeFromRight(66));
    actions.removeFromRight(8);
    save.setBounds(actions.removeFromRight(92));
    actions.removeFromRight(6);
    open.setBounds(actions.removeFromRight(98));
    area.removeFromTop(10);
    auto filters = area.removeFromTop(29);
    recent.setBounds(filters.removeFromLeft(70).reduced(1, 0));
    favourites.setBounds(filters.removeFromLeft(91).reduced(1, 0));
    folders.setBounds(filters.removeFromLeft(85).reduced(1, 0));
    search.setBounds(filters.withTrimmedLeft(10));
    auto row = area.removeFromBottom(30);
    load.setBounds(row.removeFromRight(124));
    pin.setBounds(row.removeFromLeft(144));
    forget.setBounds(row.withTrimmedLeft(6).removeFromLeft(76));
    list.setBounds(area.reduced(0, 10));
    empty.setBounds(list.getBounds().reduced(12));
}

void UniverseBrowser::paint(juce::Graphics& g)
{
    g.setColour(theme::panel);
    g.fillRoundedRectangle(getLocalBounds().toFloat(), 8);
    g.setColour(theme::text);
    g.setFont(juce::FontOptions(20));
    g.drawText("Universes", 12, 10, 160, 30, juce::Justification::centredLeft);
}

void UniverseBrowser::paintListBoxItem(int row, juce::Graphics& g, int width, int height, bool selected)
{
    if (row < 0 || row >= getNumRows())
        return;
    const auto& item = rows[row];
    g.fillAll(selected ? theme::border : theme::background);
    if (selected)
    {
        g.setColour(theme::accent);
        g.fillRect(0, 0, 3, height);
    }
    if (item.favourite)
    {
        juce::Path star;
        star.addStar({ static_cast<float>(width - 20), height * 0.5f }, 5, 4, 9);
        g.setColour(theme::accent);
        g.fillPath(star);
    }
    g.setColour(theme::text);
    g.setFont(juce::FontOptions(16));
    g.drawText(item.file.getFileNameWithoutExtension(), 12, 2, width - 48, 20, juce::Justification::centredLeft);
    g.setColour(theme::muted);
    g.setFont(juce::FontOptions(12));
    const auto directory = item.file.getParentDirectory();
    const auto path = directory.getFullPathName();
    const auto caption = juce::GlyphArrangement::getStringWidth(g.getCurrentFont(), path) <= width - 48
        ? path : directory.getFileName() + "   (" + directory.getParentDirectory().getFullPathName() + ")";
    g.drawText(caption, 12, 22, width - 48, 16, juce::Justification::centredLeft);
}

juce::String UniverseBrowser::getTooltipForRow(int row)
{
    return row >= 0 && row < getNumRows() ? rows[row].file.getFullPathName() : juce::String{};
}

void UniverseBrowser::filter(const juce::File& keep)
{
    using View = UniverseLibrary::View;
    const auto view = favourites.getToggleState() ? View::favourites : folders.getToggleState() ? View::folders : View::recent;
    rows = library.matching(view, search.getText());
    list.deselectAllRows();
    list.updateContent();
    const auto match = std::ranges::find(rows, keep, &UniverseLibrary::Entry::file);
    if (!rows.empty())
        list.selectRow(match == rows.end() ? 0 : static_cast<int>(match - rows.begin()));
    selectedRowsChanged(list.getSelectedRow());
    empty.setVisible(rows.empty());
    empty.setText(search.getText().trim().isNotEmpty() ? "No matching Universes"
                  : view == View::favourites ? "Select a recent Universe and choose Add favourite."
                  : "Open a file or save your first Universe to see it here.", juce::dontSendNotification);
}

void UniverseBrowser::selectedRowsChanged(int row)
{
    const bool valid = row >= 0 && row < getNumRows();
    for (auto* button : { &load, &pin, &forget })
        button->setEnabled(valid);
    load.setAlpha(valid ? 1.0f : 0.5f);
    pin.setButtonText(valid && rows[row].favourite ? "Remove favourite" : "Add favourite");
}

void UniverseBrowser::loadRow(int row)
{
    if (row >= 0 && row < getNumRows())
        handle(Command::load, rows[row].file);
}

void UniverseBrowser::edit(UniverseLibrary::Action action)
{
    const int row = list.getSelectedRow();
    if (row < 0 || row >= getNumRows())
        return;
    const auto file = rows[row].file;
    // Re-read before a change in case another instance updated the index.
    UniverseLibrary latest(library.index);
    if (!latest.update(file, action))
    {
        juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
            "Universes", "Could not update the library.", "Close", this);
        return;
    }
    library = std::move(latest);
    filter(file);
}
}
