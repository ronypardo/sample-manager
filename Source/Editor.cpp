// Interfaz de Sample Manager. Las medidas y colores siguen el boceto aprobado (1280 px de ancho).
#include "Plugin.h"
#include <algorithm>
#include <map>

namespace
{
const juce::Colour bg (0xff111318), panel (0xff1a1d24), line (0xff2a2e38), rowLine (0xff222630), edge (0xff3a3f4c),
                   fg (0xffe8eaf0), muted (0xffa4abba), accent (0xff5ee0c0), gold (0xffffc94d),
                   selectedRow (0xff262a36), hover (0xff232733), lilac (0xffc3b1f5), bottomBg (0xff171a21);

struct HeaderColour { const char* name; juce::uint32 back, front; };
const HeaderColour headerColours[] = {
    { "Azul", 0xff17496b, 0xffffffff }, { "Morado claro", 0xffc3b1f5, 0xff1c1433 }, { "Ciruela", 0xff5a2d6e, 0xffffffff },
    { "Verde petr\xc3\xb3leo", 0xff0f5752, 0xffffffff }, { "Grafito", 0xff262a36, 0xffffffff } };

const char* const fieldKeys[6] = { "name", "author", "bpm", "key", "comment", "tag" };
const char* const fieldTitles[6] = { "Nombre", "Autor", "BPM", "Nota", "Comentario", "Etiqueta" };

// Las etiquetas fijas de la cabecera del boceto
const char* const chipNames[10] = { "Bass", "Drums", "Kick", "Snare", "Percusi\xc3\xb3n", "Synth", "Voz", "Guitarra", "Limpio", "Seco" };

constexpr int headerHeight = 124, bottomHeight = 92, sideWidth = 200, metaWidth = 288,
              columnsHeight = 46, rowHeight = 65, similarStrip = 68;

// Tamanos en puntos, como los px del boceto
juce::Font font (float size, bool bold = false)
{
    const int style = bold ? juce::Font::bold : juce::Font::plain;
   #if JUCE_WINDOWS
    juce::FontOptions o ("Segoe UI", 10.0f, style);
   #else
    juce::FontOptions o (10.0f, style);
   #endif
    return juce::Font (o.withPointHeight (size));
}

int textWidth (const juce::Font& f, const juce::String& s)
{
    return (int) std::ceil (juce::GlyphArrangement::getStringWidth (f, s));
}

juce::String dash() { return tr8 ("\xe2\x80\x94"); }

juce::String fieldOf (const Sample& s, int i)
{
    switch (i) { case 0: return s.name; case 1: return s.author; case 2: return s.bpm;
                 case 3: return s.key;  case 4: return s.comment; default: return s.tag; }
}

bool tagIn (const Sample& s, const juce::String& list)
{
    return s.tag.isNotEmpty() && juce::StringArray::fromTokens (list, ",", "").contains (s.tag, true);
}

bool matchesChip (const Sample& s, const juce::String& chip)
{
    const auto words = s.name + " " + s.comment + " " + s.tag;
    if (chip == "Bass")                  return tagIn (s, "Bass,Bajo,808");
    if (chip == "Drums")                 return tagIn (s, "Drums,Drum");
    if (chip == tr8 (chipNames[4]))      return tagIn (s, "Perc,Conga,Hi-Hat,Clap") || s.tag.equalsIgnoreCase (chip);
    if (chip == "Limpio")                return words.containsIgnoreCase ("limpi") || words.containsIgnoreCase ("clean");
    if (chip == "Seco")                  return words.containsIgnoreCase ("seco") || words.containsIgnoreCase ("seca") || words.containsIgnoreCase ("dry");
    return s.tag.equalsIgnoreCase (chip);
}

juce::Colour colourFor (const Sample& s)
{
    static const std::pair<const char*, juce::uint32> known[] = {
        { "bajo", 0xff8e3f8a }, { "bass", 0xff8e3f8a }, { "kick", 0xffb34a2c }, { "drum", 0xff3c7d1f }, { "drums", 0xff3c7d1f },
        { "voz", 0xff2f7a5c }, { "synth", 0xff3d5f9e }, { "snare", 0xff66449e }, { "guitarra", 0xff8a5a00 },
        { "perc", 0xff1f7478 }, { "808", 0xffa33b5c }, { "conga", 0xff9a5b24 } };
    const auto key = s.tag.isNotEmpty() ? s.tag : s.file.getParentDirectory().getFileName();
    for (auto& k : known)
        if (key.equalsIgnoreCase (k.first)) return juce::Colour (k.second);
    static const juce::uint32 c[] = { 0xff8e3f8a, 0xffb34a2c, 0xff3c7d1f, 0xff2f7a5c, 0xff3d5f9e, 0xff66449e, 0xff8a5a00, 0xff1f7478, 0xffa33b5c };
    return juce::Colour (c[(juce::uint32) key.hashCode() % 9]);
}

// Barras repartidas por igual, con las alturas reales del audio
void drawWave (juce::Graphics& g, const std::vector<float>& peaks, juce::Rectangle<float> area, float spacing, float barWidth)
{
    if (peaks.empty() || area.getWidth() < 4) return;
    const int size = (int) peaks.size();
    const int bars = juce::jlimit (1, size, (int) (area.getWidth() / spacing));
    const float step = area.getWidth() / (float) bars;
    for (int i = 0; i < bars; ++i)
    {
        float v = 0;
        const int from = i * size / bars, to = juce::jmax (from + 1, (i + 1) * size / bars);
        for (int j = from; j < to; ++j) v = juce::jmax (v, peaks[(size_t) j]);
        const float h = juce::jmax (1.2f, juce::jmin (1.0f, v) * area.getHeight());
        g.fillRect (area.getX() + ((float) i + 0.5f) * step - barWidth * 0.5f, area.getCentreY() - h * 0.5f, barWidth, h);
    }
}

void drawStar (juce::Graphics& g, juce::Rectangle<float> r, bool filled, juce::Colour colour)
{
    juce::Path p;
    p.addStar (r.getCentre().translated (0, 1.0f), 5, r.getWidth() * 0.21f, r.getWidth() * 0.45f);
    g.setColour (colour);
    if (filled) g.fillPath (p);
    g.strokePath (p, juce::PathStrokeType (1.7f, juce::PathStrokeType::curved));
}

void drawCheckbox (juce::Graphics& g, juce::Rectangle<float> r, bool on)
{
    g.setColour (on ? accent : juce::Colours::white);
    g.fillRoundedRectangle (r, 3.0f);
    if (! on) return;
    juce::Path tick;
    tick.startNewSubPath (r.getX() + r.getWidth() * 0.22f, r.getCentreY());
    tick.lineTo (r.getX() + r.getWidth() * 0.42f, r.getBottom() - r.getHeight() * 0.28f);
    tick.lineTo (r.getRight() - r.getWidth() * 0.2f, r.getY() + r.getHeight() * 0.28f);
    g.setColour (bg);
    g.strokePath (tick, juce::PathStrokeType (2.6f));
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
};

struct Theme : juce::LookAndFeel_V4
{
    Theme()
    {
        setColour (juce::PopupMenu::backgroundColourId, hover);
        setColour (juce::PopupMenu::textColourId, fg);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, edge);
        setColour (juce::PopupMenu::highlightedTextColourId, fg);
        setColour (juce::TextEditor::backgroundColourId, panel);
        setColour (juce::TextEditor::textColourId, fg);
        setColour (juce::TextEditor::highlightColourId, juce::Colour (0xff4a4370));
        setColour (juce::CaretComponent::caretColourId, fg);
        setColour (juce::Label::textColourId, fg);
        setColour (juce::Label::textWhenEditingColourId, fg);
        setColour (juce::Label::backgroundWhenEditingColourId, bg);
        setColour (juce::Label::outlineWhenEditingColourId, lilac);
        setColour (juce::ListBox::backgroundColourId, bg);
        setColour (juce::ScrollBar::thumbColourId, edge);
    }
    juce::Font getPopupMenuFont() override { return font (13.0f); }
    int getDefaultScrollbarWidth() override { return 8; }
    void fillTextEditorBackground (juce::Graphics& g, int w, int h, juce::TextEditor& e) override
    {
        if (dynamic_cast<juce::Label*> (e.getParentComponent()) != nullptr) { g.fillAll (bg); return; }
        g.setColour (panel);
        g.fillRoundedRectangle (0, 0, (float) w, (float) h, 8.0f);
    }
    void drawTextEditorOutline (juce::Graphics& g, int w, int h, juce::TextEditor& e) override
    {
        const bool cell = dynamic_cast<juce::Label*> (e.getParentComponent()) != nullptr;
        g.setColour (cell ? lilac : edge);
        g.drawRoundedRectangle (0.5f, 0.5f, (float) w - 1, (float) h - 1, cell ? 6.0f : 8.0f, 1.0f);
    }
};

// Boton con la forma del boceto
struct Pill : juce::Button
{
    juce::Colour fill = panel, border = edge, ink = fg, starColour = gold;
    float radius = 8.0f, textSize = 13.0f;
    bool dashed = false, bold = false, withStar = false;

    explicit Pill (const juce::String& label = {}) : juce::Button (label)
    {
        setButtonText (label);
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }
    int idealWidth (int padding = 16) const
    {
        return textWidth (font (textSize, bold), getButtonText()) + padding * 2 + (withStar ? 28 : 0);
    }
    void look (juce::Colour f, juce::Colour b, juce::Colour i) { fill = f; border = b; ink = i; repaint(); }
    void paintButton (juce::Graphics& g, bool over, bool) override
    {
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        const float rad = juce::jmin (radius, r.getHeight() * 0.5f);
        g.setColour (fill);
        g.fillRoundedRectangle (r, rad);
        if (over) { g.setColour (juce::Colours::white.withAlpha (0.06f)); g.fillRoundedRectangle (r, rad); }
        if (dashed)
        {
            juce::Path outline, dashes;
            outline.addRoundedRectangle (r, rad);
            const float pattern[] = { 4.0f, 3.0f };
            juce::PathStrokeType (1.0f).createDashedStroke (dashes, outline, pattern, 2);
            g.setColour (border);
            g.fillPath (dashes);
        }
        else if (! border.isTransparent()) { g.setColour (border); g.drawRoundedRectangle (r, rad, 1.0f); }

        auto content = getLocalBounds();
        if (withStar)
        {
            content = content.withSizeKeepingCentre (idealWidth() - 32, getHeight());
            drawStar (g, content.removeFromLeft (20).toFloat().withSizeKeepingCentre (20, 20), true, starColour);
            content.removeFromLeft (8);
        }
        g.setColour (ink);
        g.setFont (font (textSize, bold));
        g.drawText (getButtonText(), content, juce::Justification::centred, false);
    }
};

struct TitleButton : juce::Button
{
    juce::Colour ink = juce::Colours::white;
    bool open = false;
    TitleButton() : juce::Button ("Sample Manager") { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void paintButton (juce::Graphics& g, bool, bool) override
    {
        const auto f = font (18.0f, true);
        const juce::String name ("Sample Manager");
        g.setColour (ink);
        g.setFont (f);
        g.drawText (name, getLocalBounds(), juce::Justification::centredLeft, false);
        const float x = (float) textWidth (f, name) + 11.0f, y = (float) getHeight() * 0.5f, d = open ? -2.5f : 2.5f;
        juce::Path chevron;
        chevron.startNewSubPath (x, y - d);
        chevron.lineTo (x + 5.0f, y + d);
        chevron.lineTo (x + 10.0f, y - d);
        g.strokePath (chevron, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
};

struct CheckLabel : juce::Button
{
    juce::Colour ink = juce::Colours::white;
    CheckLabel() : juce::Button ("Metadatos") { setClickingTogglesState (true); setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void paintButton (juce::Graphics& g, bool, bool) override
    {
        drawCheckbox (g, { 0.0f, (float) getHeight() * 0.5f - 10.0f, 20.0f, 20.0f }, getToggleState());
        g.setColour (ink);
        g.setFont (font (13.0f));
        g.drawText ("Metadatos", getLocalBounds().withTrimmedLeft (28), juce::Justification::centredLeft, false);
    }
};

// Texto editable: doble clic edita; arrastrar saca el archivo del programa
struct EditCell : juce::Label
{
    juce::String raw;
    bool showDash = true;
    juce::File file;
    std::function<void()> onSelect;
    std::function<void (juce::String)> onCommit;

    EditCell()
    {
        setEditable (false, true, false);
        setBorderSize ({ 0, 0, 0, 0 });
        setMinimumHorizontalScale (1.0f);
        onTextChange = [this]
        {
            auto v = getText().trim();
            if (v == dash()) v.clear();
            if (v != raw && onCommit) { raw = v; onCommit (v); }
            display();
        };
    }
    void set (const juce::String& value) { if (isBeingEdited()) return; raw = value; display(); }
    void display() { setText (raw.isEmpty() && showDash ? dash() : raw, juce::dontSendNotification); }
    void editorShown (juce::TextEditor* e) override
    {
        e->setIndents (4, 0);
        e->setJustification (juce::Justification::centredLeft);
        e->setText (raw, false);
        e->selectAll();
    }
    void editorAboutToBeHidden (juce::TextEditor*) override
    {
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<juce::Component> (this)]
        {
            if (auto* cell = dynamic_cast<EditCell*> (safe.getComponent())) if (! cell->isBeingEdited()) cell->display();
        });
    }
    void mouseDown (const juce::MouseEvent& e) override { if (onSelect) onSelect(); juce::Label::mouseDown (e); }
    void mouseDrag (const juce::MouseEvent& e) override { if (! isBeingEdited() && e.getDistanceFromDragStart() > 6) dragOut (file, this); }
};

struct SoundCell : juce::Component
{
    Row row;
    std::function<void()> onPlay, onTogglePack;
    bool dragged = false;

    SoundCell() { setMouseCursor (juce::MouseCursor::DraggingHandCursor); }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        if (row.child) r.removeFromLeft (18);
        const auto colour = colourFor (row.s);
        const float h = r.getHeight();

        if (row.pack)
        {
            auto cap = r.removeFromLeft (44);
            for (float x : { 14.0f, 7.5f, 1.0f })
            {
                juce::Rectangle<float> pill (cap.getX() + x, cap.getY() + 1, 28.0f, h - 2);
                g.setColour (colour);
                g.fillRoundedRectangle (pill, 14.0f);
                g.setColour (bg);
                g.drawRoundedRectangle (pill, 14.0f, 2.0f);
            }
            juce::Path arrow;
            const float x = cap.getX(), y = cap.getCentreY();
            if (row.open) arrow.addTriangle (x + 8, y - 4, x + 22, y - 4, x + 15, y + 6);
            else          arrow.addTriangle (x + 10, y - 7, x + 22, y, x + 10, y + 7);
            g.setColour (juce::Colours::white);
            g.fillPath (arrow);
            r.removeFromLeft (6);
        }

        g.setColour (colour);
        g.fillRoundedRectangle (r, row.pack ? 18.0f : 14.0f);
        auto inner = r.withTrimmedLeft (8).withTrimmedRight (10);
        g.setColour (juce::Colours::white);
        if (! row.pack)
        {
            const auto icon = inner.removeFromLeft (22).withSizeKeepingCentre (22, 22);
            const float x = icon.getX(), y = icon.getY(), k = 22.0f / 24.0f;
            juce::Path p;
            if (row.s.loop)
            {
                p.addCentredArc (x + 12 * k, y + 12 * k, 8 * k, 8 * k, 0, juce::MathConstants<float>::halfPi, juce::MathConstants<float>::pi * 2.17f, true);
                p.startNewSubPath (x + 17 * k, y + 2 * k);
                p.lineTo (x + 17 * k, y + 6 * k);
                p.lineTo (x + 13 * k, y + 6 * k);
            }
            else
            {
                p.startNewSubPath (x + 4 * k, y + 12 * k);
                p.lineTo (x + 19 * k, y + 12 * k);
                p.startNewSubPath (x + 13 * k, y + 6 * k);
                p.lineTo (x + 19 * k, y + 12 * k);
                p.lineTo (x + 13 * k, y + 18 * k);
            }
            g.strokePath (p, juce::PathStrokeType (2.3f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            inner.removeFromLeft (8);
        }
        drawWave (g, row.s.peaks, inner.withSizeKeepingCentre (inner.getWidth(), 36.0f), 2.45f, 1.4f);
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
    StarCell() { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void paint (juce::Graphics& g) override
    {
        drawStar (g, getLocalBounds().toFloat().withSizeKeepingCentre (20, 20), on, on ? gold : juce::Colour (0xff8d98b5));
    }
    void mouseUp (const juce::MouseEvent&) override { if (onClick) onClick(); }
};

// Reparto de columnas: fijas + flexibles (Nombre 1.4, Autor 0.8, Comentario 1.2)
struct Columns
{
    juce::Range<int> star, sound, field[6];

    Columns (int width, const bool* visible)
    {
        const int fixed[6] = { 0, 0, 44, 40, 0, 68 };
        const float flex[6] = { 1.4f, 0.8f, 0.0f, 0.0f, 1.2f, 0.0f };
        const float minimum[6] = { 90.0f, 60.0f, 0.0f, 0.0f, 80.0f, 0.0f };
        int used = 32 + 44 + 10 + 220, soundWidth = 220;
        float total = 0, needed = 0;
        for (int i = 0; i < 6; ++i)
            if (visible[i]) { used += 10 + fixed[i]; total += flex[i]; needed += minimum[i]; }
        float room = (float) (width - used);
        if (room < needed)
        {
            const int cut = juce::jmin (70, (int) (needed - room));
            soundWidth -= cut;
            room += (float) cut;
        }
        int x = 16;
        auto next = [&x] (int w) { juce::Range<int> r (x, x + w); x += w + 10; return r; };
        star = next (44);
        sound = next (soundWidth);
        for (int i = 0; i < 6; ++i)
            if (visible[i])
                field[i] = next (flex[i] > 0 ? juce::jmax (30, (int) (room * flex[i] / juce::jmax (1.0f, total))) : fixed[i]);
    }
};

struct RowView : juce::Component
{
    StarCell star;
    SoundCell sound;
    EditCell cells[6];
    bool visible[6] = {};
    bool selected = false;
    std::function<void()> onSelect;

    RowView()
    {
        addAndMakeVisible (star);
        addAndMakeVisible (sound);
        for (int i = 0; i < 6; ++i)
        {
            cells[i].setFont (font (i == 0 ? 15.0f : 13.0f));
            if (i == 4) cells[i].setColour (juce::Label::textColourId, muted);
            addChildComponent (cells[i]);
        }
    }
    void resized() override
    {
        const Columns c (getWidth(), visible);
        star.setBounds (c.star.getStart(), 10, c.star.getLength(), 44);
        sound.setBounds (c.sound.getStart(), 6, c.sound.getLength(), 52);
        for (int i = 0; i < 6; ++i)
        {
            cells[i].setVisible (visible[i]);
            if (! visible[i]) continue;
            juce::Rectangle<int> r (c.field[i].getStart(), 20, c.field[i].getLength(), 24);
            if (i == 5) r = { c.field[i].getStart() + 9, 21, c.field[i].getLength() - 14, 22 };
            cells[i].setBounds (r);
        }
    }
    void paint (juce::Graphics& g) override
    {
        if (selected) { g.setColour (selectedRow); g.fillRect (0, 0, getWidth(), getHeight() - 1); }
        g.setColour (rowLine);
        g.fillRect (0, getHeight() - 1, getWidth(), 1);
        if (visible[5])
        {
            const Columns c (getWidth(), visible);
            g.setColour (colourFor (sound.row.s));
            g.drawRoundedRectangle ((float) c.field[5].getStart() + 0.5f, 19.5f, (float) c.field[5].getLength() - 1, 25.0f, 10.0f, 1.0f);
        }
    }
    void mouseDown (const juce::MouseEvent&) override { if (onSelect) onSelect(); }
};

// Barra de columnas: clic derecho para mostrar u ocultar
struct ColumnBar : juce::Component
{
    bool visible[6] = { true, true, true, true, true, true };
    std::function<void (int)> onMenu;
    void paint (juce::Graphics& g) override
    {
        g.fillAll (panel);
        g.setColour (line);
        g.fillRect (0, getHeight() - 1, getWidth(), 1);
        const Columns c (getWidth(), visible);
        g.setColour (muted);
        g.setFont (font (13.0f));
        auto draw = [&] (const juce::String& t, juce::Range<int> r)
        {
            g.drawText (t, r.getStart(), 0, r.getLength() + 8, getHeight() - 1, juce::Justification::centredLeft, false);
        };
        draw (tr8 ("\xe2\x98\x85"), c.star.movedToStartAt (c.star.getStart() + 1));
        draw ("Sonido", c.sound);
        for (int i = 0; i < 6; ++i)
            if (visible[i]) draw (fieldTitles[i], c.field[i]);
    }
    void mouseDown (const juce::MouseEvent& e) override { if (e.mods.isPopupMenu() && onMenu) onMenu (e.x); }
};

// Capa para los menus propios: clic fuera = cerrar
struct Overlay : juce::Component
{
    juce::Component* card = nullptr;
    std::function<void()> onDismiss;
    void paint (juce::Graphics& g) override
    {
        if (card == nullptr) return;
        juce::Path p;
        p.addRoundedRectangle (card->getBounds().toFloat(), 14.0f);
        juce::DropShadow (juce::Colours::black.withAlpha (0.55f), 36, { 0, 14 }).drawForPath (g, p);
    }
    void mouseDown (const juce::MouseEvent&) override { if (onDismiss) onDismiss(); }
};

struct SettingsCard : juce::Component
{
    bool grouping = true, standalone = false;
    int colour = 0;
    std::function<void()> onGrouping, onAudio;
    std::function<void (int)> onColour;

    int wantedHeight() const { return standalone ? 224 : 176; }
    juce::Rectangle<int> swatch (int i) const { return { 16 + i * 47, 116, 44, 44 }; }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (panel);
        g.fillRoundedRectangle (r, 16.0f);
        g.setColour (edge);
        g.drawRoundedRectangle (r, 16.0f, 1.0f);
        g.setColour (fg);
        g.setFont (font (13.0f));
        g.drawText ("Agrupar en packs", 16, 16, 180, 44, juce::Justification::centredLeft);
        drawCheckbox (g, { (float) getWidth() - 38.0f, 27.0f, 22.0f, 22.0f }, grouping);
        g.setColour (line);
        g.fillRect (16, 72, getWidth() - 32, 1);
        g.setColour (muted);
        g.drawText (tr8 ("Color de cabecera \xc2\xb7 ") + tr8 (headerColours[colour].name), 16, 84, getWidth() - 32, 20,
                    juce::Justification::centredLeft);
        for (int i = 0; i < 5; ++i)
        {
            const auto s = swatch (i).toFloat().reduced (1.5f);
            g.setColour (juce::Colour (headerColours[i].back));
            g.fillEllipse (s);
            g.setColour (i == colour ? juce::Colours::white : edge);
            g.drawEllipse (s, 3.0f);
            if (i == colour)
            {
                g.setColour (juce::Colour (headerColours[i].front));
                g.setFont (font (16.0f, true));
                g.drawText (tr8 ("\xe2\x9c\x93"), swatch (i), juce::Justification::centred);
            }
        }
        if (standalone)
        {
            g.setColour (line);
            g.fillRect (16, 172, getWidth() - 32, 1);
            g.setColour (fg);
            g.setFont (font (13.0f));
            g.drawText ("Ajustes de audio...", 16, 178, getWidth() - 32, 38, juce::Justification::centredLeft);
        }
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (e.y >= 16 && e.y < 60) { if (onGrouping) onGrouping(); return; }
        for (int i = 0; i < 5; ++i)
            if (swatch (i).contains (e.getPosition())) { if (onColour) onColour (i); return; }
        if (standalone && e.y > 176 && onAudio) onAudio();
    }
};

struct ColumnCard : juce::Component
{
    bool visible[6] = {};
    std::function<void (int)> onToggle;
    std::function<void()> onClose;
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (hover);
        g.fillRoundedRectangle (r, 8.0f);
        g.setColour (juce::Colour (0xff4a5061));
        g.drawRoundedRectangle (r, 8.0f, 1.0f);
        g.setFont (font (13.0f));
        for (int i = 0; i < 6; ++i)
        {
            if (visible[i]) { g.setColour (accent); g.drawText (tr8 ("\xe2\x9c\x93"), 16, 6 + i * 44, 16, 44, juce::Justification::centredLeft); }
            g.setColour (fg);
            g.drawText (fieldTitles[i], 40, 6 + i * 44, getWidth() - 50, 44, juce::Justification::centredLeft);
        }
        g.setColour (juce::Colour (0xff4a5061));
        g.fillRect (6, 270, getWidth() - 12, 1);
        g.setColour (muted);
        g.drawText ("Cerrar", 0, 271, getWidth(), 43, juce::Justification::centred);
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        const int i = (e.y - 6) / 44;
        if (e.y >= 270) { if (onClose) onClose(); }
        else if (i >= 0 && i < 6 && onToggle) onToggle (i);
    }
};

struct BigWave : juce::Component
{
    Sample sample;
    double progress = 0;
    BigWave() { setMouseCursor (juce::MouseCursor::DraggingHandCursor); }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (juce::Colour (0xffe89a1c));
        drawWave (g, sample.peaks, r, 6.5f, 4.2f);
        g.setColour (juce::Colours::white);
        if (progress > 0) g.fillRect (r.getX() + (float) progress * r.getWidth(), r.getY(), 1.5f, r.getHeight());
    }
    void mouseDrag (const juce::MouseEvent& e) override { if (e.getDistanceFromDragStart() > 6) dragOut (sample.file, this); }
};

struct PlayButton : juce::Button
{
    bool playing = false;
    PlayButton() : juce::Button ("Reproducir") { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void paintButton (juce::Graphics& g, bool over, bool) override
    {
        g.setColour (over ? juce::Colours::white : fg);
        g.fillEllipse (getLocalBounds().toFloat());
        const float cx = (float) getWidth() * 0.5f, cy = (float) getHeight() * 0.5f;
        g.setColour (bg);
        if (playing) { g.fillRect (cx - 6, cy - 6, 12.0f, 12.0f); return; }
        juce::Path p;
        p.addTriangle (cx - 5, cy - 7, cx - 5, cy + 7, cx + 7, cy);
        g.fillPath (p);
    }
};

struct FolderList : juce::ListBoxModel
{
    juce::StringArray folders;
    std::vector<int> counts;   // [0] = todos
    int chosen = 0;
    std::function<void (int)> onPick, onMenu;
    int getNumRows() override { return folders.size() + 1; }
    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool) override
    {
        if (row == chosen) { g.setColour (hover); g.fillRoundedRectangle (0, 0, (float) w, (float) h - 4, 6); }
        g.setFont (font (13.0f));
        g.setColour (fg);
        g.drawText (row == 0 ? juce::String ("Todos") : juce::File (folders[row - 1]).getFileName(), 10, 0, w - 54, h - 4,
                    juce::Justification::centredLeft);
        g.setColour (muted);
        if (row < (int) counts.size())
            g.drawText (juce::String (counts[(size_t) row]), w - 60, 0, 50, h - 4, juce::Justification::centredRight);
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
    bool visible[6] = { true, true, true, true, true, true };
    std::function<void (juce::String, juce::String)> onEdit;
    juce::Image shown;
    std::unique_ptr<juce::FileChooser> chooser;
    EditCell cells[6];

    MetaPanel()
    {
        for (int i = 0; i < 6; ++i)
        {
            cells[i].setFont (i == 0 ? font (15.0f, true) : font (13.0f));
            cells[i].onCommit = [this, i] (juce::String v) { if (has && onEdit) onEdit (fieldKeys[i], v); };
            addChildComponent (cells[i]);
        }
    }
    void set (const Sample* s)
    {
        const auto before = sample.file;
        has = s != nullptr;
        sample = has ? *s : Sample();
        shown = sample.image.isNotEmpty() ? juce::ImageFileFormat::loadFrom (juce::File (sample.image)) : sample.art;
        for (int i = 0; i < 6; ++i)
        {
            if (before != sample.file && cells[i].isBeingEdited()) cells[i].hideEditor (true);
            cells[i].showDash = has;
            cells[i].set (fieldOf (sample, i));
        }
        resized();
        repaint();
    }
    juce::Rectangle<int> imageArea() const { return { 16, 44, getWidth() - 32, 160 }; }

    // Orden del boceto: Nombre, Autor, BPM, Nota, Tipo, Formato, Comentario, Etiqueta
    template <typename Fn> int forEachLine (Fn fn) const
    {
        int y = 214;
        if (visible[0]) { fn (0, y); y += 32; }
        for (int i : { 1, 2, 3, -1, -2, 4, 5 })
            if (i < 0 || visible[i]) { fn (i, y); y += 26; }
        return y;
    }
    void resized() override
    {
        for (int i = 0; i < 6; ++i) cells[i].setVisible (visible[i]);
        forEachLine ([this] (int i, int y)
        {
            if (i == 0) cells[0].setBounds (16, y, getWidth() - 32, 24);
            else if (i > 0) cells[i].setBounds (114, y, getWidth() - 130, 22);
        });
    }
    void paint (juce::Graphics& g) override
    {
        g.fillAll (bg);
        g.setColour (line);
        g.fillRect (0, 0, 1, getHeight());
        g.setColour (muted);
        g.setFont (font (13.0f, true));
        g.drawText ("Metadatos", 16, 16, 200, 18, juce::Justification::centredLeft);
        const auto img = imageArea();
        g.setColour (hover);
        g.fillRoundedRectangle (img.toFloat(), 8);
        g.setColour (muted);
        g.setFont (font (13.0f));
        if (shown.isValid()) g.drawImage (shown, img.toFloat(), juce::RectanglePlacement::centred);
        else g.drawText ("Imagen del audio", img, juce::Justification::centred);

        const int end = forEachLine ([this, &g] (int i, int y)
        {
            if (i == 0) return;
            g.setColour (muted);
            g.drawText (i == -1 ? "Tipo" : i == -2 ? "Formato" : fieldTitles[i], 16, y, 90, 22, juce::Justification::centredLeft);
            if (i >= 0 || ! has) return;
            g.setColour (fg);
            const juce::String value = i == -1 ? juce::String (sample.loop ? "Loop" : "One Shot")
                                               : sample.format + ", " + juce::String (sample.rate / 1000.0, 1) + " kHz";
            g.drawText (value, 114, y, getWidth() - 130, 22, juce::Justification::centredLeft);
        });
        g.setColour (muted);
        g.drawText ("Doble clic en un dato para editarlo", 16, end + 6, getWidth() - 32, 22, juce::Justification::centredLeft);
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

// Una tarjeta de "Sonidos similares"
struct SimilarCard : juce::Component
{
    Sample s;
    int match = 0;
    StarCell star;
    bool dragged = false;
    std::function<void()> onPlay;

    SimilarCard() { addAndMakeVisible (star); setMouseCursor (juce::MouseCursor::DraggingHandCursor); }
    void resized() override { star.setBounds (12, 10, 44, 44); }
    juce::Rectangle<int> waveArea() const { return { 296, 10, juce::jmax (0, getWidth() - 308), 44 }; }
    void paint (juce::Graphics& g) override
    {
        g.setColour (panel);
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 10.0f);
        g.setColour (accent);
        g.setFont (font (14.0f, true));
        g.drawText (juce::String (match) + " %", 68, 0, 48, getHeight(), juce::Justification::centredLeft);
        g.setColour (fg);
        g.setFont (font (14.0f));
        g.drawText (s.name, 124, 14, 160, 20, juce::Justification::centredLeft);
        const auto dot = tr8 (" \xc2\xb7 ");
        juce::String info;
        if (s.bpm.isNotEmpty()) info << s.bpm << dot;
        if (s.key.isNotEmpty()) info << s.key << dot;
        info << (s.loop ? "Loop" : "One Shot");
        g.setColour (muted);
        g.setFont (font (12.0f));
        g.drawText (info, 124, 34, 160, 17, juce::Justification::centredLeft);
        const auto w = waveArea().toFloat();
        g.setColour (colourFor (s));
        g.fillRoundedRectangle (w, 12.0f);
        g.setColour (juce::Colours::white);
        drawWave (g, s.peaks, w.reduced (10.0f, 6.0f), 4.0f, 1.6f);
    }
    void mouseDown (const juce::MouseEvent&) override { dragged = false; }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! dragged && e.getDistanceFromDragStart() > 6) { dragged = true; dragOut (s.file, this); }
    }
    void mouseUp (const juce::MouseEvent&) override { if (! dragged && onPlay) onPlay(); }
};

struct SimilarPage : juce::Component
{
    Sample reference;
    Pill back { "Volver a la biblioteca" };
    juce::OwnedArray<SimilarCard> cards;

    SimilarPage() { addAndMakeVisible (back); }
    void layout (int width, int minHeight)
    {
        const int cardWidth = (width - 64 - 8) / 2;
        for (int i = 0; i < cards.size(); ++i)
            cards[i]->setBounds (32 + (i % 2) * (cardWidth + 8), 158 + (i / 2) * 72, cardWidth, 64);
        const int w = back.idealWidth();
        back.setBounds (width - 32 - w, 32, w, 44);
        setSize (width, juce::jmax (minHeight, 158 + ((cards.size() + 1) / 2) * 72 + 40));
    }
    void paint (juce::Graphics& g) override
    {
        g.fillAll (bg);
        g.setColour (fg);
        g.setFont (font (22.0f, true));
        g.drawText ("Sonidos similares a " + reference.name, 32, 32, getWidth() - 320, 44, juce::Justification::centredLeft);
        const auto dot = tr8 (" \xc2\xb7 ");
        juce::String info ("Original: ");
        if (reference.bpm.isNotEmpty()) info << reference.bpm << " BPM" << dot;
        if (reference.key.isNotEmpty()) info << reference.key << dot;
        info << (reference.loop ? "Loop" : "One Shot");
        g.setColour (muted);
        g.setFont (font (14.0f));
        g.drawText (info, 32, 92, getWidth() - 64, 20, juce::Justification::centredLeft);
        g.drawText (juce::String (cards.size()) + " resultados. Arrastra la onda directo al DAW", 32, 124, getWidth() - 64, 20,
                    juce::Justification::centredLeft);
    }
};

class Editor : public juce::AudioProcessorEditor,
               public juce::ListBoxModel,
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
        const int mask = (int) proc.library.getSetting ("visible", 63);
        for (int i = 0; i < 6; ++i) columnBar.visible[i] = meta.visible[i] = (mask & (1 << i)) != 0;

        addAndMakeVisible (title);
        title.onClick = [this] { showSettings(); };

        search.setFont (font (13.3f));
        search.setJustification (juce::Justification::centredLeft);
        search.setIndents (14, 0);
        search.setTextToShowWhenEmpty ("Buscar por nombre, autor o etiqueta", juce::Colour (0xff767c8b));
        search.onTextChange = [this] { refresh(); };
        addAndMakeVisible (search);

        for (auto* b : { &bpmButton, &keyButton, &loopButton, &shotButton, &favButton, &addButton, &similarButton })
            addAndMakeVisible (b);
        bpmButton.onClick = [this] { showBpmMenu(); };
        keyButton.onClick = [this] { showKeyMenu(); };
        loopButton.onClick = [this] { onlyLoop = ! onlyLoop; onlyShot = false; refresh(); };
        shotButton.onClick = [this] { onlyShot = ! onlyShot; onlyLoop = false; refresh(); };
        favButton.onClick = [this] { onlyFav = ! onlyFav; refresh(); resized(); };
        favButton.withStar = true;

        metaButton.setToggleState (showMeta, juce::dontSendNotification);
        metaButton.onClick = [this]
        {
            showMeta = metaButton.getToggleState();
            proc.library.setSetting ("meta", showMeta);
            resized();
        };
        addAndMakeVisible (metaButton);

        addButton.look (juce::Colours::transparentBlack, accent, accent);
        addButton.dashed = true;
        addButton.radius = 6.0f;
        addButton.onClick = [this] { chooseFolder(); };

        similarButton.look (accent, juce::Colours::transparentBlack, juce::Colour (0xff0c1f1a));
        similarButton.bold = true;
        similarButton.onClick = [this] { openSimilar(); };

        playButton.onClick = [this]
        {
            if (proc.transport.isPlaying()) proc.stop();
            else if (selected.isNotEmpty()) proc.play (juce::File (selected));
        };
        addAndMakeVisible (playButton);

        folderModel.onPick = [this] (int row)
        {
            folderModel.chosen = row;
            folderFilter = row == 0 ? juce::String() : folderModel.folders[row - 1];
            folderBox.repaint();
            refresh();
        };
        folderModel.onMenu = [this] (int row)
        {
            const auto path = folderModel.folders[row - 1];
            juce::PopupMenu m;
            m.addItem ("Quitar carpeta de la lista", [this, path]
            {
                folderFilter.clear();
                folderModel.chosen = 0;
                proc.library.removeFolder (path);
            });
            m.showMenuAsync ({});
        };
        folderBox.setModel (&folderModel);
        folderBox.setRowHeight (48);
        folderBox.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
        addAndMakeVisible (folderBox);

        addAndMakeVisible (columnBar);
        columnBar.onMenu = [this] (int x) { showColumnMenu (x); };
        table.setModel (this);
        table.setRowHeight (rowHeight);
        addAndMakeVisible (table);

        meta.onEdit = [this] (juce::String field, juce::String value) { setFieldLater (selected, field, value); };
        addChildComponent (meta);
        addAndMakeVisible (bigWave);

        similarView.setViewedComponent (&similarPage, false);
        similarView.setScrollBarsShown (true, false);
        similarPage.back.onClick = [this] { similarTo.clear(); refresh(); resized(); };
        addChildComponent (similarView);

        proc.library.addChangeListener (this);
        setResizable (true, proc.wrapperType != juce::AudioProcessor::wrapperType_Standalone);
        setResizeLimits (1060, 600, 2600, 1600);
        int height = 900;
        if (auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
            height = juce::jlimit (600, 900, display->userArea.getHeight() - 60);
        setSize (1280, height);
        reload();
        startTimerHz (30);
    }

    ~Editor() override
    {
        proc.library.removeChangeListener (this);
        similarView.setViewedComponent (nullptr, false);
        table.setModel (nullptr);
        folderBox.setModel (nullptr);
        setLookAndFeel (nullptr);
    }

    // En el .exe usa la barra de titulo normal de Windows (sin la franja gris con "Options")
    void parentHierarchyChanged() override
    {
        if (proc.wrapperType != juce::AudioProcessor::wrapperType_Standalone) return;
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<juce::Component> (this)]
        {
            if (safe == nullptr) return;
            if (auto* window = safe->findParentComponentOfClass<juce::DocumentWindow>())
                if (! window->isUsingNativeTitleBar()) window->setUsingNativeTitleBar (true);
        });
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
        g.setColour (bottomBg);
        g.fillRect (0, getHeight() - bottomHeight, getWidth(), bottomHeight);
        g.setColour (line);
        g.fillRect (0, getHeight() - bottomHeight, getWidth(), 1);
        g.fillRect (sideWidth - 1, headerHeight, 1, getHeight() - headerHeight - bottomHeight);
        g.setColour (muted);
        g.setFont (font (13.0f, true));
        g.drawText ("Carpetas", 16, headerHeight + 16, 160, 18, juce::Justification::centredLeft);
    }

    void paintOverChildren (juce::Graphics& g) override
    {
        if (rows.empty() && similarTo.isEmpty() && overlay == nullptr)
        {
            g.setColour (muted);
            g.setFont (font (16.0f));
            const juce::String message = proc.library.isScanning() ? juce::String ("Leyendo tus audios...")
                : all.empty() ? tr8 ("Arrastra aqu\xc3\xad carpetas o audios\no usa \"+ Agregar carpeta\"")
                              : juce::String ("No hay sonidos con estos filtros");
            g.drawFittedText (message, tableArea, juce::Justification::centred, 2);
        }
        if (dropping)
        {
            g.setColour (accent);
            g.drawRect (getLocalBounds(), 3);
        }
    }

    void resized() override
    {
        overlay.reset();
        settingsCard.reset();
        columnCard.reset();
        title.open = false;

        auto r = getLocalBounds();
        r.removeFromTop (headerHeight);

        auto top = juce::Rectangle<int> (16, 12, getWidth() - 32, 44);
        title.setBounds (top.removeFromLeft (208));
        top.removeFromLeft (12);
        auto fromRight = [&top] (juce::Component& c, int w) { c.setBounds (top.removeFromRight (w)); top.removeFromRight (12); };
        fromRight (metaButton, 92);
        fromRight (favButton, favButton.idealWidth());
        fromRight (shotButton, shotButton.idealWidth());
        fromRight (loopButton, loopButton.idealWidth());
        fromRight (keyButton, keyButton.idealWidth());
        fromRight (bpmButton, bpmButton.idealWidth());
        search.setBounds (top);
        layoutChips();

        auto bottom = r.removeFromBottom (bottomHeight);
        playButton.setBounds (16, bottom.getY() + 22, 48, 48);
        bigWave.setBounds (80, bottom.getY() + 18, getWidth() - 96, 56);

        auto side = r.removeFromLeft (sideWidth);
        side.removeFromTop (45);
        side = side.withTrimmedLeft (16).withTrimmedRight (17).withTrimmedBottom (12);
        const int foldersHeight = juce::jmin (folderModel.getNumRows() * 48, juce::jmax (48, side.getHeight() - 52));
        folderBox.setBounds (side.removeFromTop (foldersHeight));
        side.removeFromTop (4);
        addButton.setBounds (side.removeFromTop (44));

        meta.setVisible (showMeta && similarTo.isEmpty());
        if (showMeta) meta.setBounds (r.removeFromRight (metaWidth));
        columnBar.setBounds (r.removeFromTop (columnsHeight));
        tableArea = r;
        layoutTable();

        similarView.setBounds (getLocalBounds());
        similarView.setVisible (similarTo.isNotEmpty());
        if (similarTo.isNotEmpty()) {
            similarView.toFront (false);
            similarPage.layout (getWidth() - similarView.getScrollBarThickness(), getHeight());
        }
        repaint();
    }

    // ---------- tabla ----------
    int getNumRows() override { return (int) rows.size(); }
    void paintListBoxItem (int, juce::Graphics&, int, int, bool) override {}
    void selectedRowsChanged (int row) override
    {
        if (row < 0 || row >= (int) rows.size()) return;
        show (rows[(size_t) row].s);
        table.updateContent();
    }

    juce::Component* refreshComponentForRow (int row, bool, juce::Component* existing) override
    {
        auto* view = dynamic_cast<RowView*> (existing);
        if (row < 0 || row >= (int) rows.size()) { delete existing; return nullptr; }
        if (view == nullptr) { delete existing; view = new RowView(); }

        const auto item = rows[(size_t) row];
        const auto path = item.s.file.getFullPathName();
        const juce::Component::SafePointer<Editor> safe (this);

        for (int i = 0; i < 6; ++i)
        {
            auto& cell = view->cells[i];
            if (cell.file != item.s.file && cell.isBeingEdited()) cell.hideEditor (true);
            view->visible[i] = columnBar.visible[i];
            cell.file = item.s.file;
            cell.onSelect = [this, row] { table.selectRow (row); };
            cell.onCommit = [safe, path, i] (juce::String v) { if (safe != nullptr) safe->setFieldLater (path, fieldKeys[i], v); };
            cell.set (fieldOf (item.s, i));
        }
        view->selected = path == selected;
        view->onSelect = [this, row] { table.selectRow (row); };

        view->star.on = item.s.favorite;
        view->star.onClick = [safe, path, on = item.s.favorite]
        {
            juce::MessageManager::callAsync ([safe, path, on] { if (safe != nullptr) safe->proc.library.setFavorite (path, ! on); });
        };
        view->sound.row = item;
        view->sound.onPlay = [this, row, path] { table.selectRow (row); proc.play (juce::File (path)); };
        view->sound.onTogglePack = [safe, key = item.packKey]
        {
            juce::MessageManager::callAsync ([safe, key]
            {
                if (safe == nullptr) return;
                if (safe->openPacks.contains (key)) safe->openPacks.removeString (key); else safe->openPacks.add (key);
                safe->refresh();
            });
        };
        view->resized();
        view->star.repaint();
        view->sound.repaint();
        view->repaint();
        return view;
    }

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override { reload(); }
    void timerCallback() override
    {
        const bool playing = proc.transport.isPlaying();
        const auto length = proc.transport.getLengthInSeconds();
        bigWave.progress = playing && length > 0 ? proc.transport.getCurrentPosition() / length : 0;
        if (playButton.playing != playing) { playButton.playing = playing; playButton.repaint(); }
        bigWave.repaint();
    }

    void setFieldLater (const juce::String& path, const juce::String& field, const juce::String& value)
    {
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<Editor> (this), path, field, value]
                                         { if (safe != nullptr) safe->proc.library.setField (path, field, value); });
    }

    void reload()
    {
        all = proc.library.snapshot();
        folderModel.folders = proc.library.getFolders();
        folderModel.counts.assign ((size_t) folderModel.folders.size() + 1, 0);
        folderModel.counts[0] = (int) all.size();
        for (int i = 0; i < folderModel.folders.size(); ++i)
        {
            const juce::File dir (folderModel.folders[i]);
            for (auto& s : all)
                if (s.file.isAChildOf (dir)) ++folderModel.counts[(size_t) i + 1];
        }
        folderModel.chosen = juce::jmax (0, folderModel.folders.indexOf (folderFilter) + 1);
        folderBox.updateContent();
        folderBox.repaint();

        // Las diez del boceto, y despues las etiquetas propias que no encajen en ninguna
        juce::StringArray names, extra;
        for (auto* n : chipNames) names.add (tr8 (n));
        for (auto& s : all)
        {
            if (s.tag.isEmpty()) continue;
            bool covered = false;
            for (auto& n : names) covered = covered || matchesChip (s, n);
            if (! covered) extra.addIfNotAlreadyThere (s.tag, true);
        }
        extra.sort (true);
        names.addArray (extra);
        chips.clear();
        for (auto& name : names)
        {
            auto* b = chips.add (new Pill (name));
            b->radius = 22.0f;
            b->onClick = [this, b]
            {
                chipFilter = chipFilter == b->getButtonText() ? juce::String() : b->getButtonText();
                refresh();
            };
            addAndMakeVisible (b);
        }
        refresh();
        resized();
    }

    void layoutChips()
    {
        int x = 16;
        for (auto* b : chips)
        {
            const int w = b->idealWidth();
            b->setVisible (x + w <= getWidth() - 16);
            b->setBounds (x, 68, w, 44);
            x += w + 8;
        }
    }

    void styleHeader()
    {
        const juce::Colour front (headerColours[colour].front);
        title.ink = front;
        metaButton.ink = front;
        for (auto* b : chips)
        {
            const bool on = chipFilter == b->getButtonText();
            b->look (on ? front : juce::Colours::transparentBlack, front, on ? juce::Colour (headerColours[colour].back) : front);
        }
        const juce::Colour onBg (0xff173a33);
        loopButton.look (onlyLoop ? onBg : panel, onlyLoop ? accent : edge, fg);
        shotButton.look (onlyShot ? onBg : panel, onlyShot ? accent : edge, fg);
        favButton.starColour = onlyFav ? juce::Colour (0xff221a00) : gold;
        favButton.look (onlyFav ? gold : panel, onlyFav ? gold : edge, onlyFav ? juce::Colour (0xff221a00) : fg);
        int favourites = 0;
        for (auto& s : all) if (s.favorite) ++favourites;
        favButton.setButtonText ("Favoritos (" + juce::String (favourites) + ")");
        bpmButton.setButtonText (juce::String ("BPM: ") + bpmName (bpmRange));
        keyButton.setButtonText ("Nota: " + (keyFilter.isEmpty() ? juce::String ("todas") : keyFilter));
        title.repaint();
        metaButton.repaint();
    }

    static juce::String bpmName (int range)
    {
        const char* names[] = { "todos", "menos de 90", "90 - 109", "110 - 129", "130 o m\xc3\xa1s" };
        return tr8 (names[juce::jlimit (0, 4, range)]);
    }

    void showBpmMenu()
    {
        juce::PopupMenu m;
        for (int i = 0; i < 5; ++i) m.addItem (i + 1, bpmName (i), true, bpmRange == i);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (bpmButton).withStandardItemHeight (32),
                         [safe = juce::Component::SafePointer<Editor> (this)] (int result)
                         {
                             if (safe == nullptr || result < 1) return;
                             safe->bpmRange = result - 1;
                             safe->refresh();
                             safe->resized();
                         });
    }

    void showKeyMenu()
    {
        juce::StringArray keys;
        for (auto& s : all)
            if (s.key.isNotEmpty()) keys.addIfNotAlreadyThere (s.key);
        keys.sort (true);
        juce::PopupMenu m;
        m.addItem (1, "todas", true, keyFilter.isEmpty());
        for (int i = 0; i < keys.size(); ++i) m.addItem (i + 2, keys[i], true, keyFilter == keys[i]);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (keyButton).withStandardItemHeight (32),
                         [safe = juce::Component::SafePointer<Editor> (this), keys] (int result)
                         {
                             if (safe == nullptr || result < 1) return;
                             safe->keyFilter = result == 1 ? juce::String() : keys[result - 2];
                             safe->refresh();
                             safe->resized();
                         });
    }

    bool passes (const Sample& s) const
    {
        if (folderFilter.isNotEmpty() && ! s.file.isAChildOf (juce::File (folderFilter))) return false;
        const auto q = search.getText().trim();
        if (q.isNotEmpty() && ! (s.name + " " + s.author + " " + s.tag + " " + s.comment).containsIgnoreCase (q)) return false;
        if (chipFilter.isNotEmpty() && ! matchesChip (s, chipFilter)) return false;
        if (onlyLoop && ! s.loop) return false;
        if (onlyShot && s.loop) return false;
        if (onlyFav && ! s.favorite) return false;
        const float bpm = s.bpm.getFloatValue();
        if (bpmRange > 0 && (bpm <= 0 || (bpmRange == 1 && bpm >= 90) || (bpmRange == 2 && (bpm < 90 || bpm >= 110))
                             || (bpmRange == 3 && (bpm < 110 || bpm >= 130)) || (bpmRange == 4 && bpm < 130))) return false;
        return keyFilter.isEmpty() || s.key == keyFilter;
    }

    void refresh()
    {
        rows.clear();
        // Packs: mismo nombre sin el numero final, en la misma carpeta. Como en el boceto, van arriba.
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
        std::stable_partition (order.begin(), order.end(), [&groups] (const juce::String& k) { return groups[k].size() > 1; });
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

        const Sample* current = nullptr;
        for (auto& row : rows)
            if (row.s.file.getFullPathName() == selected) current = &row.s;
        if (current == nullptr && ! rows.empty()) current = &rows.front().s;
        if (current != nullptr) show (*current);
        else { selected.clear(); meta.set (nullptr); bigWave.sample = {}; }

        styleHeader();
        layoutTable();
        rebuildSimilar();
        repaint();
    }

    void layoutTable()
    {
        const int wanted = (int) rows.size() * rowHeight;
        const int available = juce::jmax (0, tableArea.getHeight() - similarStrip);
        table.setBounds (tableArea.withHeight (juce::jmin (wanted, available)));
        table.updateContent();
        similarButton.setBounds (tableArea.getX() + 16, table.getBottom() + 12, similarButton.idealWidth (18), 44);
        similarButton.setVisible (! rows.empty());
        columnBar.repaint();
    }

    void show (const Sample& s)
    {
        selected = s.file.getFullPathName();
        meta.set (&s);
        bigWave.sample = s;
        bigWave.repaint();
    }

    void openSimilar()
    {
        if (selected.isEmpty()) return;
        similarTo = selected;
        rebuildSimilar();
        similarView.setViewPosition (0, 0);
        resized();
    }

    void rebuildSimilar()
    {
        if (similarTo.isEmpty()) return;
        const Sample* ref = nullptr;
        for (auto& s : all) if (s.file.getFullPathName() == similarTo) ref = &s;
        if (ref == nullptr) { similarTo.clear(); similarView.setVisible (false); return; }

        std::vector<std::pair<int, const Sample*>> found;
        for (auto& s : all)
        {
            if (&s == ref) continue;
            double d = 0;
            for (size_t i = 0; i < s.features.size(); ++i)
                d += std::pow ((double) s.features[i] - ref->features[i], 2.0) * (i < 16 ? 0.25 : 1.0);
            found.push_back ({ juce::roundToInt (100.0 * std::exp (-std::sqrt (d) * 0.8)), &s });
        }
        std::stable_sort (found.begin(), found.end(), [] (const auto& a, const auto& b) { return a.first > b.first; });
        if (found.size() > 100) found.resize (100);

        similarPage.reference = *ref;
        similarPage.cards.clear();
        const juce::Component::SafePointer<Editor> safe (this);
        for (auto& f : found)
        {
            auto* card = similarPage.cards.add (new SimilarCard());
            card->s = *f.second;
            card->match = f.first;
            const auto path = card->s.file.getFullPathName();
            card->star.on = card->s.favorite;
            card->star.onClick = [safe, path, on = card->s.favorite]
            {
                juce::MessageManager::callAsync ([safe, path, on] { if (safe != nullptr) safe->proc.library.setFavorite (path, ! on); });
            };
            card->onPlay = [this, path]
            {
                if (proc.transport.isPlaying() && playingPath == path) { proc.stop(); return; }
                playingPath = path;
                proc.play (juce::File (path));
            };
            similarPage.addAndMakeVisible (card);
        }
        similarPage.layout (juce::jmax (600, getWidth() - similarView.getScrollBarThickness()), getHeight());
        similarPage.repaint();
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

    void closeMenus()
    {
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<Editor> (this)]
        {
            if (safe == nullptr) return;
            safe->overlay.reset();
            safe->settingsCard.reset();
            safe->columnCard.reset();
            safe->title.open = false;
            safe->title.repaint();
            safe->repaint();
        });
    }

    void openOverlay (juce::Component& card)
    {
        overlay = std::make_unique<Overlay>();
        overlay->card = &card;
        overlay->onDismiss = [this] { closeMenus(); };
        overlay->setBounds (getLocalBounds());
        overlay->addAndMakeVisible (card);
        addAndMakeVisible (*overlay);
        repaint();
    }

    void showSettings()
    {
        overlay.reset();
        columnCard.reset();
        settingsCard = std::make_unique<SettingsCard>();
        settingsCard->grouping = grouping;
        settingsCard->colour = colour;
        settingsCard->standalone = proc.wrapperType == juce::AudioProcessor::wrapperType_Standalone;
        settingsCard->setBounds (16, 64, 264, settingsCard->wantedHeight());
        settingsCard->onGrouping = [this]
        {
            grouping = ! grouping;
            settingsCard->grouping = grouping;
            settingsCard->repaint();
            proc.library.setSetting ("grouping", grouping);
            refresh();
        };
        settingsCard->onColour = [this] (int i)
        {
            colour = i;
            settingsCard->colour = i;
            settingsCard->repaint();
            proc.library.setSetting ("colour", i);
            styleHeader();
            repaint();
        };
        settingsCard->onAudio = [this]
        {
            closeMenus();
            if (auto* window = findParentComponentOfClass<juce::DocumentWindow>())
                for (auto* child : window->getChildren())
                    if (auto* b = dynamic_cast<juce::TextButton*> (child))
                        if (b->getButtonText() == "Options") b->triggerClick();
        };
        openOverlay (*settingsCard);
        title.open = true;
        title.repaint();
    }

    void showColumnMenu (int x)
    {
        overlay.reset();
        settingsCard.reset();
        columnCard = std::make_unique<ColumnCard>();
        for (int i = 0; i < 6; ++i) columnCard->visible[i] = columnBar.visible[i];
        columnCard->setBounds (juce::jlimit (0, getWidth() - 190, columnBar.getX() + x), columnBar.getY() + 34, 190, 320);
        columnCard->onClose = [this] { closeMenus(); };
        columnCard->onToggle = [this] (int i)
        {
            const bool now = ! columnBar.visible[i];
            columnBar.visible[i] = meta.visible[i] = columnCard->visible[i] = now;
            int mask = 0;
            for (int k = 0; k < 6; ++k) if (columnBar.visible[k]) mask |= 1 << k;
            proc.library.setSetting ("visible", mask);
            columnCard->repaint();
            columnBar.repaint();
            meta.resized();
            meta.repaint();
            table.updateContent();
        };
        openOverlay (*columnCard);
    }

    SampleManagerProcessor& proc;
    Theme theme;
    TitleButton title;
    juce::TextEditor search;
    Pill bpmButton { "BPM: todos" }, keyButton { "Nota: todas" }, loopButton { "Loop" }, shotButton { "One Shot" },
         favButton { "Favoritos (0)" }, addButton { "+ Agregar carpeta" }, similarButton { "Buscar sonidos similares" };
    CheckLabel metaButton;
    PlayButton playButton;
    juce::OwnedArray<Pill> chips;
    FolderList folderModel;
    juce::ListBox folderBox;
    ColumnBar columnBar;
    juce::ListBox table;
    MetaPanel meta;
    BigWave bigWave;
    SimilarPage similarPage;
    juce::Viewport similarView;
    std::unique_ptr<SettingsCard> settingsCard;
    std::unique_ptr<ColumnCard> columnCard;
    std::unique_ptr<Overlay> overlay;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Rectangle<int> tableArea;
    std::vector<Sample> all;
    std::vector<Row> rows;
    juce::StringArray openPacks;
    juce::String selected, similarTo, folderFilter, chipFilter, keyFilter, playingPath;
    int bpmRange = 0, colour = 0;
    bool grouping = true, showMeta = false, dropping = false, onlyLoop = false, onlyShot = false, onlyFav = false;
};
} // namespace

juce::AudioProcessorEditor* SampleManagerProcessor::createEditor() { return new Editor (*this); }
