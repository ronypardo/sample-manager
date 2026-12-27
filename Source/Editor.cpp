#include "Plugin.h"
#include <map>

namespace
{
const juce::Colour bg (0xff111318), panel (0xff1a1d24), line (0xff2a2e38), text (0xffe8eaf0),
                   muted (0xffa4abba), accent (0xff5ee0c0), gold (0xffffc94d);

struct HeaderColour { const char* name; juce::uint32 back, front; };
const HeaderColour headerColours[] = {
    { "Azul", 0xff17496b, 0xffffffff }, { "Morado claro", 0xffc3b1f5, 0xff1c1433 }, { "Ciruela", 0xff5a2d6e, 0xffffffff },
    { "Verde petr\xc3\xb3leo", 0xff0f5752, 0xffffffff }, { "Grafito", 0xff262a36, 0xffffffff } };

enum ColumnId { colFav = 1, colSound, colName, colAuthor, colBpm, colKey, colComment, colTag, colMatch };

juce::Font font (float size, bool bold = false)
{
    return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain));
}

juce::Colour colourFor (const Sample& s)
{
    static const juce::uint32 c[] = { 0xff8e3f8a, 0xffb34a2c, 0xff3c7d1f, 0xff2f7a5c, 0xff3d5f9e, 0xff66449e, 0xff8a5a00, 0xff1f7478, 0xffa33b5c };
    const auto key = s.tag.isNotEmpty() ? s.tag : s.file.getParentDirectory().getFileName();
    return juce::Colour (c[(juce::uint32) key.hashCode() % 9]);
}

void drawWave (juce::Graphics& g, const std::vector<float>& peaks, juce::Rectangle<float> area)
{
    if (peaks.empty() || area.getWidth() < 4) return;
    const int bars = juce::jmin ((int) (area.getWidth() / 2.0f), (int) peaks.size());
    for (int i = 0; i < bars; ++i)
    {
        float v = 0;
        for (int j = i * (int) peaks.size() / bars; j < (i + 1) * (int) peaks.size() / bars; ++j) v = juce::jmax (v, peaks[(size_t) j]);
        const float h = juce::jmax (1.0f, juce::jmin (1.0f, v) * area.getHeight());
        g.fillRect (area.getX() + (float) i * area.getWidth() / (float) bars, area.getCentreY() - h * 0.5f, 1.4f, h);
    }
}

juce::Path star (juce::Rectangle<float> r)
{
    juce::Path p;
    p.addStar (r.getCentre(), 5, r.getWidth() * 0.22f, r.getWidth() * 0.5f);
    return p;
}

void dragOut (const juce::File& file, juce::Component* from)
{
    if (file.existsAsFile())
        juce::DragAndDropContainer::performExternalDragDropOfFiles ({ file.getFullPathName() }, false, from);
}

struct Row
{
    Sample s;
    bool pack = false, open = false, child = false;
    juce::String packKey;
    int match = -1;
};

struct Theme : juce::LookAndFeel_V4
{
    Theme()
    {
        setColour (juce::PopupMenu::backgroundColourId, panel);
        setColour (juce::PopupMenu::textColourId, text);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, line);
        setColour (juce::TextButton::buttonColourId, panel);
        setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff173a33));
        setColour (juce::TextButton::textColourOffId, text);
        setColour (juce::TextButton::textColourOnId, text);
        setColour (juce::ComboBox::backgroundColourId, panel);
        setColour (juce::ComboBox::textColourId, text);
        setColour (juce::ComboBox::outlineColourId, line);
        setColour (juce::TextEditor::backgroundColourId, panel);
        setColour (juce::TextEditor::textColourId, text);
        setColour (juce::TextEditor::outlineColourId, line);
        setColour (juce::Label::textColourId, text);
        setColour (juce::Label::textWhenEditingColourId, text);
        setColour (juce::Label::backgroundWhenEditingColourId, bg);
        setColour (juce::ListBox::backgroundColourId, bg);
        setColour (juce::TableHeaderComponent::backgroundColourId, panel);
        setColour (juce::TableHeaderComponent::textColourId, muted);
        setColour (juce::TableHeaderComponent::highlightColourId, line);
        setColour (juce::ToggleButton::textColourId, text);
        setColour (juce::ToggleButton::tickColourId, accent);
    }
};

// Celda de texto: doble clic edita; arrastrar saca el archivo del programa
struct EditCell : juce::Label
{
    std::function<void()> onSelect;
    std::function<void (juce::String)> onCommit;
    juce::File file;

    EditCell()
    {
        setEditable (false, true, false);
        onTextChange = [this] { if (onCommit) onCommit (getText()); };
    }
    void mouseDown (const juce::MouseEvent& e) override { if (onSelect) onSelect(); juce::Label::mouseDown (e); }
    void mouseDrag (const juce::MouseEvent& e) override { if (! isBeingEdited() && e.getDistanceFromDragStart() > 6) dragOut (file, this); }
};

struct SoundCell : juce::Component
{
    Row row;
    std::function<void()> onPlay, onTogglePack;
    bool dragged = false;

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (2.0f, 6.0f);
        if (row.child) r.removeFromLeft (18);
        const auto colour = colourFor (row.s);
        const float h = r.getHeight();

        if (row.pack)
        {
            auto cap = r.removeFromLeft (42);
            for (float x : { 13.0f, 6.5f, 0.0f })
            {
                juce::Rectangle<float> pill (cap.getX() + x, cap.getY(), 28.0f, h);
                g.setColour (colour);
                g.fillRoundedRectangle (pill, 14.0f);
                g.setColour (bg);
                g.drawRoundedRectangle (pill, 14.0f, 1.8f);
            }
            juce::Path arrow;
            const float cx = cap.getX() + 14.0f, cy = cap.getCentreY();
            if (row.open) arrow.addTriangle (cx - 7, cy - 4, cx + 7, cy - 4, cx, cy + 7);
            else          arrow.addTriangle (cx - 4, cy - 7, cx - 4, cy + 7, cx + 7, cy);
            g.setColour (juce::Colours::white);
            g.fillPath (arrow);
            r.removeFromLeft (4);
        }

        g.setColour (colour);
        g.fillRoundedRectangle (r, row.pack ? 18.0f : 14.0f);
        auto inner = r.reduced (8.0f, 6.0f);
        g.setColour (juce::Colours::white);
        if (! row.pack)
        {
            auto icon = inner.removeFromLeft (20).withSizeKeepingCentre (14, 14);
            juce::Path p;
            if (row.s.loop)
            {
                p.addCentredArc (icon.getCentreX(), icon.getCentreY(), 6, 6, 0, 1.2f, 6.6f, true);
                g.strokePath (p, juce::PathStrokeType (2.0f));
                juce::Path tip;
                tip.addTriangle (icon.getRight() - 6, icon.getY(), icon.getRight() + 1, icon.getY() + 1, icon.getRight() - 2, icon.getY() + 7);
                g.fillPath (tip);
            }
            else
                g.drawArrow ({ icon.getX(), icon.getCentreY(), icon.getRight(), icon.getCentreY() }, 2.2f, 8.0f, 6.0f);
            inner.removeFromLeft (6);
        }
        drawWave (g, row.s.peaks, inner);
    }

    void mouseDown (const juce::MouseEvent&) override { dragged = false; }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! dragged && e.getDistanceFromDragStart() > 6) { dragged = true; dragOut (row.s.file, this); }
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (dragged) return;
        const int capEnd = (row.child ? 18 : 0) + 46;
        if (row.pack && e.x < capEnd) { if (onTogglePack) onTogglePack(); }
        else if (onPlay) onPlay();
    }
};

struct StarCell : juce::Component
{
    bool on = false;
    std::function<void()> onClick;
    void paint (juce::Graphics& g) override
    {
        auto p = star (getLocalBounds().toFloat().withSizeKeepingCentre (20, 20));
        g.setColour (on ? gold : muted);
        if (on) g.fillPath (p); else g.strokePath (p, juce::PathStrokeType (1.6f));
    }
    void mouseUp (const juce::MouseEvent&) override { if (onClick) onClick(); }
};

struct BigWave : juce::Component
{
    Sample sample;
    double progress = 0;
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().withTrimmedBottom (14.0f);
        g.setColour (juce::Colour (0xffe89a1c));
        drawWave (g, sample.peaks, r);
        g.setColour (juce::Colours::white);
        if (progress > 0) g.fillRect (r.getX() + (float) progress * r.getWidth(), r.getY(), 1.5f, r.getHeight());
        g.setColour (muted);
        g.setFont (font (12.0f));
        g.drawText (sample.name, getLocalBounds(), juce::Justification::bottomLeft);
    }
    void mouseDrag (const juce::MouseEvent& e) override { if (e.getDistanceFromDragStart() > 6) dragOut (sample.file, this); }
};

struct FolderList : juce::ListBoxModel
{
    juce::StringArray folders;
    std::function<void (int)> onPick;
    std::function<void (int)> onMenu;
    int getNumRows() override { return folders.size() + 1; }
    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
    {
        if (selected) { g.setColour (juce::Colour (0xff232733)); g.fillRoundedRectangle (2, 2, (float) w - 4, (float) h - 4, 6); }
        g.setColour (text);
        g.setFont (font (14.0f));
        g.drawText (row == 0 ? juce::String ("Todos") : juce::File (folders[row - 1]).getFileName(), 10, 0, w - 20, h, juce::Justification::centredLeft);
    }
    void listBoxItemClicked (int row, const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu() && row > 0) { if (onMenu) onMenu (row); }
        else if (onPick) onPick (row);
    }
};

// Panel de metadatos: imagen (clic o arrastrar) y datos editables
struct MetaPanel : juce::Component, juce::FileDragAndDropTarget
{
    Sample sample;
    bool has = false;
    std::function<void (juce::String, juce::String)> onEdit;
    juce::Image shown;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::OwnedArray<juce::Label> values;
    const char* titles[6] = { "Nombre", "Autor", "BPM", "Nota", "Comentario", "Etiqueta" };
    const char* keys[6] = { "name", "author", "bpm", "key", "comment", "tag" };

    MetaPanel()
    {
        for (int i = 0; i < 6; ++i)
        {
            auto* l = values.add (new juce::Label());
            l->setEditable (false, true, false);
            l->onTextChange = [this, i] { if (has && onEdit) onEdit (keys[i], values[i]->getText()); };
            addAndMakeVisible (l);
        }
    }
    void set (const Sample* s)
    {
        has = s != nullptr;
        sample = has ? *s : Sample();
        shown = sample.image.isNotEmpty() ? juce::ImageFileFormat::loadFrom (juce::File (sample.image)) : sample.art;
        const juce::String data[6] = { sample.name, sample.author, sample.bpm, sample.key, sample.comment, sample.tag };
        for (int i = 0; i < 6; ++i)
            if (! values[i]->isBeingEdited()) values[i]->setText (data[i], juce::dontSendNotification);
        repaint();
    }
    juce::Rectangle<int> imageArea() const { return getLocalBounds().reduced (14).removeFromTop (170); }
    void resized() override
    {
        auto r = getLocalBounds().reduced (14);
        r.removeFromTop (182);
        for (auto* v : values) { auto row = r.removeFromTop (30); row.removeFromLeft (88); v->setBounds (row); }
    }
    void paint (juce::Graphics& g) override
    {
        g.fillAll (bg);
        g.setColour (line);
        g.drawVerticalLine (0, 0, (float) getHeight());
        auto img = imageArea();
        g.setColour (juce::Colour (0xff232733));
        g.fillRoundedRectangle (img.toFloat(), 8);
        g.setColour (muted);
        g.setFont (font (13.0f));
        if (shown.isValid()) g.drawImage (shown, img.toFloat(), juce::RectanglePlacement::centred);
        else g.drawFittedText ("Imagen del audio\n(clic o arrastra una)", img, juce::Justification::centred, 2);

        auto r = getLocalBounds().reduced (14);
        r.removeFromTop (182);
        for (auto* t : titles) g.drawText (t, r.removeFromTop (30), juce::Justification::centredLeft);
        if (! has) return;
        r.removeFromTop (8);
        g.drawText (juce::String ("Tipo: ") + (sample.loop ? "Loop" : "One Shot"), r.removeFromTop (22), juce::Justification::centredLeft);
        g.drawText ("Formato: " + sample.format + ", " + juce::String (sample.rate / 1000.0, 1) + " kHz, "
                        + juce::String (sample.seconds, 2) + " s", r.removeFromTop (22), juce::Justification::centredLeft);
        g.drawText ("Doble clic en un dato para editarlo", r.removeFromTop (30), juce::Justification::centredLeft);
    }
    void setImage (const juce::File& f) { if (has && f.existsAsFile() && onEdit) onEdit ("image", f.getFullPathName()); }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (! has || ! imageArea().contains (e.getPosition())) return;
        chooser = std::make_unique<juce::FileChooser> ("Elegir imagen", juce::File(), "*.png;*.jpg;*.jpeg;*.gif");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& c) { setImage (c.getResult()); });
    }
    bool isInterestedInFileDrag (const juce::StringArray& f) override { return has && juce::File (f[0]).hasFileExtension ("png;jpg;jpeg;gif"); }
    void filesDropped (const juce::StringArray& f, int, int) override { setImage (juce::File (f[0])); }
};

class Editor : public juce::AudioProcessorEditor,
               public juce::TableListBoxModel,
               public juce::FileDragAndDropTarget,
               private juce::ChangeListener,
               private juce::Timer
{
public:
    explicit Editor (SampleManagerProcessor& p) : juce::AudioProcessorEditor (p), proc (p)
    {
        setLookAndFeel (&theme);
        grouping = (bool) proc.library.getSetting ("grouping", true);
        showMeta = (bool) proc.library.getSetting ("meta", false);
        colour = juce::jlimit (0, 4, (int) proc.library.getSetting ("colour", 0));

        for (auto* b : { &title, &loopButton, &shotButton, &favButton, &metaButton, &addButton, &similarButton, &playButton })
            addAndMakeVisible (b);
        title.setButtonText (tr8 ("Sample Manager  \xe2\x96\xbe"));
        title.onClick = [this] { showSettings(); };
        for (auto* b : { &loopButton, &shotButton, &favButton, &metaButton }) { b->setClickingTogglesState (true); b->onClick = [this] { refresh(); }; }
        metaButton.setToggleState (showMeta, juce::dontSendNotification);
        metaButton.onClick = [this]
        {
            showMeta = metaButton.getToggleState();
            proc.library.setSetting ("meta", showMeta);
            resized();
        };
        addButton.onClick = [this] { chooseFolder(); };
        similarButton.onClick = [this] { toggleSimilar(); };
        playButton.onClick = [this]
        {
            if (proc.transport.isPlaying()) proc.stop();
            else if (selected.isNotEmpty()) proc.play (juce::File (selected));
        };

        search.setTextToShowWhenEmpty ("Buscar por nombre, autor o etiqueta", muted);
        search.onTextChange = [this] { refresh(); };
        addAndMakeVisible (search);

        bpmBox.addItemList ({ "BPM: todos", "Menos de 90", "90 - 109", "110 - 129", "130 o mas" }, 1);
        bpmBox.setSelectedId (1, juce::dontSendNotification);
        keyBox.addItem ("Nota: todas", 1);
        keyBox.setSelectedId (1, juce::dontSendNotification);
        for (auto* c : { &bpmBox, &keyBox }) { addAndMakeVisible (c); c->onChange = [this] { refresh(); }; }

        folderModel.onPick = [this] (int row) { folderFilter = row == 0 ? juce::String() : folderModel.folders[row - 1]; similarTo.clear(); refresh(); };
        folderModel.onMenu = [this] (int row)
        {
            const auto path = folderModel.folders[row - 1];
            juce::PopupMenu m;
            m.addItem ("Quitar carpeta de la lista", [this, path] { folderFilter.clear(); proc.library.removeFolder (path); });
            m.showMenuAsync ({});
        };
        folderBox.setModel (&folderModel);
        folderBox.setRowHeight (36);
        addAndMakeVisible (folderBox);

        auto& h = table.getHeader();
        const int fixed = juce::TableHeaderComponent::visible;
        const int optional = juce::TableHeaderComponent::visible | juce::TableHeaderComponent::appearsOnColumnMenu | juce::TableHeaderComponent::resizable;
        h.addColumn (tr8 ("\xe2\x98\x85"), colFav, 40, 40, 40, fixed);
        h.addColumn ("Sonido", colSound, 230, 160, 420, fixed | juce::TableHeaderComponent::resizable);
        h.addColumn ("Parecido", colMatch, 70, 60, 90, fixed);
        h.addColumn ("Nombre", colName, 200, 90, 500, optional);
        h.addColumn ("Autor", colAuthor, 100, 60, 300, optional);
        h.addColumn ("BPM", colBpm, 54, 40, 90, optional);
        h.addColumn ("Nota", colKey, 54, 40, 90, optional);
        h.addColumn ("Comentario", colComment, 160, 80, 500, optional);
        h.addColumn ("Etiqueta", colTag, 90, 60, 200, optional);
        const auto saved = proc.library.getSetting ("columns", "").toString();
        if (saved.isNotEmpty()) h.restoreFromString (saved);
        h.setColumnVisible (colMatch, false);
        h.setPopupMenuActive (true);
        h.setStretchToFitActive (true);
        table.setModel (this);
        table.setRowHeight (62);
        table.setHeaderHeight (34);
        addAndMakeVisible (table);

        meta.onEdit = [this] (juce::String field, juce::String value) { proc.library.setField (selected, field, value); };
        addChildComponent (meta);
        addAndMakeVisible (bigWave);

        proc.library.addChangeListener (this);
        setResizable (true, true);
        setResizeLimits (900, 560, 2600, 1600);
        setSize (1280, 800);
        reload();
        startTimerHz (30);
    }

    ~Editor() override
    {
        proc.library.setSetting ("columns", table.getHeader().toString());
        proc.library.removeChangeListener (this);
        table.setModel (nullptr);
        folderBox.setModel (nullptr);
        setLookAndFeel (nullptr);
    }

    // ---------- arrastrar hacia dentro ----------
    bool isInterestedInFileDrag (const juce::StringArray& files) override
    {
        for (auto& p : files)
            if (juce::File (p).isDirectory() || juce::File (p).hasFileExtension ("wav;mp3;aif;aiff;flac;ogg")) return true;
        return false;
    }
    void fileDragEnter (const juce::StringArray&, int, int) override { dropping = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { dropping = false; repaint(); }
    void filesDropped (const juce::StringArray& files, int, int) override
    {
        dropping = false;
        repaint();
        proc.library.addPaths (files);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (bg);
        g.setColour (juce::Colour (headerColours[colour].back));
        g.fillRect (0, 0, getWidth(), headerHeight);
        g.setColour (juce::Colour (0xff171a21));
        g.fillRect (0, getHeight() - 84, getWidth(), 84);
        g.setColour (muted);
        g.setFont (font (13.0f));
        g.drawText ("Carpetas", 16, headerHeight + 8, 180, 22, juce::Justification::centredLeft);
    }

    void paintOverChildren (juce::Graphics& g) override
    {
        if (rows.empty())
        {
            g.setColour (muted);
            g.setFont (font (18.0f));
            g.drawFittedText (proc.library.isScanning() ? "Leyendo tus audios..."
                                  : "Arrastra aqu" + tr8 ("\xc3\xad") + " carpetas o audios\no usa \"+ Agregar carpeta\"",
                              table.getBounds(), juce::Justification::centred, 2);
        }
        if (dropping)
        {
            g.setColour (accent);
            g.drawRect (getLocalBounds(), 3);
        }
    }

    void resized() override
    {
        auto r = getLocalBounds();
        auto head = r.removeFromTop (headerHeight).reduced (12, 8);
        auto top = head.removeFromTop (38);
        title.setBounds (top.removeFromLeft (196));
        top.removeFromLeft (8);
        metaButton.setBounds (top.removeFromRight (100));
        top.removeFromRight (6);
        favButton.setBounds (top.removeFromRight (110));
        top.removeFromRight (6);
        shotButton.setBounds (top.removeFromRight (86));
        top.removeFromRight (6);
        loopButton.setBounds (top.removeFromRight (70));
        top.removeFromRight (6);
        keyBox.setBounds (top.removeFromRight (120));
        top.removeFromRight (6);
        bpmBox.setBounds (top.removeFromRight (130));
        top.removeFromRight (8);
        search.setBounds (top);
        head.removeFromTop (8);
        chipArea = head;
        layoutChips();

        auto bottom = r.removeFromBottom (84).reduced (16, 12);
        playButton.setBounds (bottom.removeFromLeft (80).withSizeKeepingCentre (80, 40));
        bottom.removeFromLeft (16);
        similarButton.setBounds (bottom.removeFromRight (230).withSizeKeepingCentre (230, 40));
        bottom.removeFromRight (16);
        bigWave.setBounds (bottom);

        auto side = r.removeFromLeft (210);
        side.removeFromTop (32);
        addButton.setBounds (side.removeFromBottom (48).reduced (12, 6));
        folderBox.setBounds (side.reduced (8, 0));
        meta.setVisible (showMeta);
        if (showMeta) meta.setBounds (r.removeFromRight (280));
        table.setBounds (r);
        table.getHeader().resizeAllColumnsToFit (table.getVisibleContentWidth());
    }

    // ---------- tabla ----------
    int getNumRows() override { return (int) rows.size(); }
    void paintRowBackground (juce::Graphics& g, int row, int w, int h, bool isSelected) override
    {
        if (isSelected) g.fillAll (juce::Colour (0xff262a36));
        g.setColour (juce::Colour (0xff222630));
        if (row >= 0) g.fillRect (0, h - 1, w, 1);
    }
    void paintCell (juce::Graphics& g, int row, int column, int w, int h, bool) override
    {
        if (column != colMatch || row >= (int) rows.size() || rows[(size_t) row].match < 0) return;
        g.setColour (accent);
        g.setFont (font (14.0f, true));
        g.drawText (juce::String (rows[(size_t) row].match) + " %", 4, 0, w - 8, h, juce::Justification::centredLeft);
    }
    void selectedRowsChanged (int row) override
    {
        if (row >= 0 && row < (int) rows.size()) show (rows[(size_t) row].s);
    }

    juce::Component* refreshComponentForCell (int row, int column, bool, juce::Component* existing) override
    {
        if (row >= (int) rows.size() || column == colMatch) { delete existing; return nullptr; }
        const auto item = rows[(size_t) row];
        const auto path = item.s.file.getFullPathName();

        if (column == colFav)
        {
            auto* c = dynamic_cast<StarCell*> (existing);
            if (c == nullptr) { delete existing; c = new StarCell(); }
            c->on = item.s.favorite;
            c->onClick = [this, path, on = item.s.favorite] { proc.library.setFavorite (path, ! on); };
            c->repaint();
            return c;
        }
        if (column == colSound)
        {
            auto* c = dynamic_cast<SoundCell*> (existing);
            if (c == nullptr) { delete existing; c = new SoundCell(); }
            c->row = item;
            c->onPlay = [this, row, path] { table.selectRow (row); proc.play (juce::File (path)); };
            c->onTogglePack = [this, key = item.packKey, safe = juce::Component::SafePointer<Editor> (this)]
            {
                if (openPacks.contains (key)) openPacks.removeString (key); else openPacks.add (key);
                juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->refresh(); });
            };
            c->repaint();
            return c;
        }

        auto* c = dynamic_cast<EditCell*> (existing);
        if (c == nullptr) { delete existing; c = new EditCell(); }
        const char* field = column == colName ? "name" : column == colAuthor ? "author" : column == colBpm ? "bpm"
                          : column == colKey ? "key" : column == colComment ? "comment" : "tag";
        const juce::String value = column == colName ? item.s.name : column == colAuthor ? item.s.author : column == colBpm ? item.s.bpm
                                 : column == colKey ? item.s.key : column == colComment ? item.s.comment : item.s.tag;
        c->file = item.s.file;
        c->onSelect = [this, row] { table.selectRow (row); };
        c->onCommit = [path, field, safe = juce::Component::SafePointer<Editor> (this)] (juce::String v)
        {
            juce::MessageManager::callAsync ([safe, path, field, v]
                                             { if (safe != nullptr) safe->proc.library.setField (path, field, v); });
        };
        if (! c->isBeingEdited()) c->setText (value, juce::dontSendNotification);
        return c;
    }

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override { reload(); }
    void timerCallback() override
    {
        const bool playing = proc.transport.isPlaying();
        const auto length = proc.transport.getLengthInSeconds();
        bigWave.progress = playing && length > 0 ? proc.transport.getCurrentPosition() / length : 0;
        playButton.setButtonText (playing ? "Parar" : "Play");
        bigWave.repaint();
    }

    void reload()
    {
        all = proc.library.snapshot();
        folderModel.folders = proc.library.getFolders();
        folderBox.updateContent();
        folderBox.repaint();

        juce::StringArray keys, tags;
        for (auto& s : all)
        {
            if (s.key.isNotEmpty()) keys.addIfNotAlreadyThere (s.key);
            if (s.tag.isNotEmpty()) tags.addIfNotAlreadyThere (s.tag);
        }
        keys.sort (true);
        tags.sort (true);
        const auto currentKey = keyBox.getText();
        keyBox.clear (juce::dontSendNotification);
        keyBox.addItem ("Nota: todas", 1);
        for (int i = 0; i < keys.size(); ++i) keyBox.addItem (keys[i], i + 2);
        keyBox.setSelectedId (juce::jmax (0, keys.indexOf (currentKey)) + (keys.contains (currentKey) ? 2 : 1), juce::dontSendNotification);

        chips.clear();
        for (int i = 0; i < juce::jmin (12, tags.size()); ++i)
        {
            auto* b = chips.add (new juce::TextButton (tags[i]));
            b->setClickingTogglesState (true);
            b->setToggleState (chipFilter == tags[i], juce::dontSendNotification);
            b->onClick = [this, b]
            {
                chipFilter = b->getToggleState() ? b->getButtonText() : juce::String();
                for (auto* other : chips) if (other != b) other->setToggleState (false, juce::dontSendNotification);
                refresh();
            };
            addAndMakeVisible (b);
        }
        layoutChips();
        refresh();
    }

    void layoutChips()
    {
        auto r = chipArea;
        for (auto* b : chips) { b->setBounds (r.removeFromLeft (92).reduced (3, 0)); }
    }

    bool passes (const Sample& s) const
    {
        if (folderFilter.isNotEmpty() && ! s.file.isAChildOf (juce::File (folderFilter))) return false;
        const auto q = search.getText().trim();
        if (q.isNotEmpty() && ! (s.name + " " + s.author + " " + s.tag + " " + s.comment).containsIgnoreCase (q)) return false;
        if (chipFilter.isNotEmpty() && s.tag != chipFilter) return false;
        if (loopButton.getToggleState() && ! s.loop) return false;
        if (shotButton.getToggleState() && s.loop) return false;
        if (favButton.getToggleState() && ! s.favorite) return false;
        const int range = bpmBox.getSelectedId();
        const float bpm = s.bpm.getFloatValue();
        if (range > 1 && (bpm <= 0 || (range == 2 && bpm >= 90) || (range == 3 && (bpm < 90 || bpm >= 110))
                          || (range == 4 && (bpm < 110 || bpm >= 130)) || (range == 5 && bpm < 130))) return false;
        return keyBox.getSelectedId() <= 1 || s.key == keyBox.getText();
    }

    void refresh()
    {
        rows.clear();
        const bool similar = similarTo.isNotEmpty();
        table.getHeader().setColumnVisible (colMatch, similar);
        if (similar)
        {
            const Sample* ref = nullptr;
            for (auto& s : all) if (s.file.getFullPathName() == similarTo) ref = &s;
            if (ref != nullptr)
            {
                for (auto& s : all)
                {
                    if (&s == ref) continue;
                    double d = 0;
                    for (size_t i = 0; i < s.features.size(); ++i)
                        d += std::pow ((double) s.features[i] - ref->features[i], 2.0) * (i < 16 ? 0.25 : 1.0);
                    Row row;
                    row.s = s;
                    row.match = juce::roundToInt (100.0 * std::exp (-std::sqrt (d) * 0.8));
                    rows.push_back (row);
                }
                std::stable_sort (rows.begin(), rows.end(), [] (const Row& a, const Row& b) { return a.match > b.match; });
                if (rows.size() > 100) rows.resize (100);
            }
        }
        else
        {
            // Packs: mismo nombre sin el numero final, en la misma carpeta
            std::map<juce::String, std::vector<const Sample*>> groups;
            std::vector<juce::String> order;
            for (auto& s : all)
            {
                if (! passes (s)) continue;
                const auto base = s.name.trimCharactersAtEnd ("0123456789 _-#()");
                const auto key = grouping && base.isNotEmpty() && base != s.name
                                     ? s.file.getParentDirectory().getFullPathName() + "|" + base : s.file.getFullPathName();
                if (groups[key].empty()) order.push_back (key);
                groups[key].push_back (&s);
            }
            for (auto& key : order)
            {
                const auto& items = groups[key];
                Row first;
                first.s = *items.front();
                first.pack = items.size() > 1;
                first.open = first.pack && openPacks.contains (key);
                first.packKey = key;
                rows.push_back (first);
                if (first.open)
                    for (size_t i = 1; i < items.size(); ++i)
                    {
                        Row child;
                        child.s = *items[i];
                        child.child = true;
                        rows.push_back (child);
                    }
            }
        }
        similarButton.setButtonText (similar ? "Volver a la biblioteca" : "Buscar sonidos similares");
        table.updateContent();
        table.repaint();

        bool found = false;
        for (auto& s : all)
            if (s.file.getFullPathName() == selected) { show (s); found = true; }
        if (! found)
        {
            if (! rows.empty()) show (rows.front().s);
            else { selected.clear(); meta.set (nullptr); bigWave.sample = {}; }
        }
        repaint();
    }

    void show (const Sample& s)
    {
        selected = s.file.getFullPathName();
        meta.set (&s);
        bigWave.sample = s;
        bigWave.repaint();
    }

    void toggleSimilar()
    {
        similarTo = similarTo.isNotEmpty() ? juce::String() : selected;
        table.deselectAllRows();
        refresh();
    }

    void chooseFolder()
    {
        chooser = std::make_unique<juce::FileChooser> ("Elegir carpeta de samples");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                              [this] (const juce::FileChooser& c)
                              {
                                  if (c.getResult().isDirectory()) proc.library.addPaths ({ c.getResult().getFullPathName() });
                              });
    }

    void showSettings()
    {
        juce::PopupMenu m;
        m.addItem ("Agrupar en packs", true, grouping, [this]
        {
            grouping = ! grouping;
            proc.library.setSetting ("grouping", grouping);
            refresh();
        });
        m.addSeparator();
        m.addSectionHeader ("Color de cabecera");
        for (int i = 0; i < 5; ++i)
            m.addColouredItem (i + 100, tr8 (headerColours[i].name),
                               juce::Colour (headerColours[i].back).brighter (i == 1 ? 0.0f : 0.9f), true, colour == i);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (title).withStandardItemHeight (30),
                         [safe = juce::Component::SafePointer<Editor> (this)] (int result)
                         {
                             if (safe == nullptr || result < 100) return;
                             safe->colour = result - 100;
                             safe->proc.library.setSetting ("colour", safe->colour);
                             safe->repaint();
                         });
    }

    static constexpr int headerHeight = 100;
    SampleManagerProcessor& proc;
    Theme theme;
    juce::TextButton title, loopButton { "Loop" }, shotButton { "One Shot" }, favButton { "Favoritos" }, metaButton { "Metadatos" },
                     addButton { "+ Agregar carpeta" }, similarButton, playButton { "Play" };
    juce::TextEditor search;
    juce::ComboBox bpmBox, keyBox;
    juce::OwnedArray<juce::TextButton> chips;
    juce::Rectangle<int> chipArea;
    FolderList folderModel;
    juce::ListBox folderBox;
    juce::TableListBox table;
    MetaPanel meta;
    BigWave bigWave;
    std::unique_ptr<juce::FileChooser> chooser;
    std::vector<Sample> all;
    std::vector<Row> rows;
    juce::StringArray openPacks;
    juce::String selected, similarTo, folderFilter, chipFilter;
    bool grouping = true, showMeta = false, dropping = false;
    int colour = 0;
};
} // namespace

juce::AudioProcessorEditor* SampleManagerProcessor::createEditor() { return new Editor (*this); }
