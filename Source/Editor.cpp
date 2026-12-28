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

constexpr int headerBase = 104, chipRowStep = 32, chipWidth = 68, chipHeight = 26, bottomHeight = 92, sideWidth = 200, metaWidth = 288,
              columnsHeight = 46, rowHeight = 65, similarStrip = 60;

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
    int count = 1;
    juce::String packKey;
    juce::StringArray members;   // archivos que representa un pack cerrado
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
    explicit CheckLabel (const juce::String& label) : juce::Button (label) { setClickingTogglesState (true); setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void paintButton (juce::Graphics& g, bool, bool) override
    {
        drawCheckbox (g, { 0.0f, (float) getHeight() * 0.5f - 10.0f, 20.0f, 20.0f }, getToggleState());
        g.setColour (ink);
        g.setFont (font (13.0f));
        g.drawText (getName(), getLocalBounds().withTrimmedLeft (28), juce::Justification::centredLeft, false);
    }
};

// Texto editable: doble clic edita; arrastrar saca el archivo del programa
struct RowEvents
{
    std::function<void (const juce::MouseEvent&)> press, drag, release;
};

struct EditCell : juce::Label
{
    RowEvents events;
    juce::String raw;
    bool showDash = true;
    juce::File file;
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
    void mouseDown (const juce::MouseEvent& e) override { if (events.press) events.press (e); juce::Label::mouseDown (e); }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (isBeingEdited()) return;
        if (events.drag) events.drag (e);
        else if (e.getDistanceFromDragStart() > 6) dragOut (file, this);
    }
    void mouseUp (const juce::MouseEvent& e) override { if (events.release) events.release (e); juce::Label::mouseUp (e); }
};

struct SoundCell : juce::Component
{
    Row row;
    RowEvents events;
    std::function<void()> onTogglePack;
    bool onCap = false;

    SoundCell() { setMouseCursor (juce::MouseCursor::DraggingHandCursor); }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        if (row.child) r.removeFromLeft (18);
        const auto colour = colourFor (row.s);
        const float h = r.getHeight();

        if (row.pack)
        {
            // dos muestras = dos capas; tres o mas = tres capas
            const int layers = juce::jmin (3, row.count);
            auto cap = r.removeFromLeft (layers == 2 ? 37.5f : 44.0f);
            for (int layer = layers - 1; layer >= 0; --layer)
            {
                const float x = 1.0f + 6.5f * (float) layer;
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

    void mouseDown (const juce::MouseEvent& e) override
    {
        onCap = row.pack && ! e.mods.isPopupMenu() && e.x < (row.child ? 18 : 0) + 46;
        if (! onCap && events.press) events.press (e);
    }
    void mouseDrag (const juce::MouseEvent& e) override { if (! onCap && events.drag) events.drag (e); }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (! onCap) { if (events.release) events.release (e); }
        else if (e.getDistanceFromDragStart() <= 6 && onTogglePack) onTogglePack();
    }
};

struct StarCell : juce::Component
{
    bool on = false;
    std::function<void()> onClick;
    RowEvents events;
    StarCell() { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void paint (juce::Graphics& g) override
    {
        drawStar (g, getLocalBounds().toFloat().withSizeKeepingCentre (20, 20), on, on ? gold : juce::Colour (0xff8d98b5));
    }
    void mouseDown (const juce::MouseEvent& e) override { if (e.mods.isPopupMenu() && events.press) events.press (e); }
    void mouseUp (const juce::MouseEvent& e) override { if (! e.mods.isPopupMenu() && onClick) onClick(); }
};

// Reparto de columnas: fijas + flexibles (Nombre 1.4, Autor 0.8, Comentario 1.2)
struct Columns
{
    juce::Range<int> star, sound, field[6];

    Columns (int width, const bool* visible)
    {
        // Los anchos se calculan como si estuvieran todas; el hueco de las ocultas se lo queda Nombre
        const int fixed[6] = { 0, 0, 44, 40, 0, 68 };
        const float flex[6] = { 1.4f, 0.8f, 0.0f, 0.0f, 1.2f, 0.0f };
        const float total = 3.4f, needed = 230.0f;
        const int used = 32 + 44 + 10 + 220 + 6 * 10 + 44 + 40 + 68;
        int soundWidth = 220;
        float room = (float) (width - used);
        if (room < needed)
        {
            const int cut = juce::jmin (70, (int) (needed - room));
            soundWidth -= cut;
            room += (float) cut;
        }
        star = { 16, 60 };
        sound = { 70, 70 + soundWidth };
        const int firstX = sound.getEnd() + 10;
        int right = width - 16;
        for (int i = 5; i >= 1; --i)
        {
            if (! visible[i]) continue;
            const int w = flex[i] > 0 ? juce::jmax (30, (int) (room * flex[i] / total)) : fixed[i];
            field[i] = { right - w, right };
            right -= w + 10;
        }
        field[0] = { firstX, juce::jmax (firstX + 30, right) };
    }
};

struct RowView : juce::Component
{
    StarCell star;
    SoundCell sound;
    EditCell cells[6];
    bool visible[6] = {};
    bool selected = false;
    RowEvents events;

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
    void mouseDown (const juce::MouseEvent& e) override { if (events.press) events.press (e); }
    void mouseDrag (const juce::MouseEvent& e) override { if (events.drag) events.drag (e); }
    void mouseUp (const juce::MouseEvent& e) override { if (events.release) events.release (e); }
};

// Barra de columnas: clic derecho para mostrar u ocultar
struct ColumnBar : juce::Component
{
    bool visible[6] = { true, true, true, true, true, true };
    int rowWidth = 0;   // ancho real de las filas, para que coincidan
    std::function<void (int)> onMenu;
    void paint (juce::Graphics& g) override
    {
        g.fillAll (panel);
        g.setColour (line);
        g.fillRect (0, getHeight() - 1, getWidth(), 1);
        const Columns c (rowWidth > 0 ? rowWidth : getWidth(), visible);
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

struct RenameCard : juce::Component
{
    int count = 0;
    juce::TextEditor name;
    Pill cancel { "Cancelar" }, accept { "Renombrar" };

    RenameCard()
    {
        name.setFont (font (14.0f));
        name.setJustification (juce::Justification::centredLeft);
        name.setIndents (12, 0);
        name.onTextChange = [this] { repaint(); };
        accept.look (accent, juce::Colours::transparentBlack, juce::Colour (0xff0c1f1a));
        accept.bold = true;
        addAndMakeVisible (name);
        addAndMakeVisible (cancel);
        addAndMakeVisible (accept);
    }
    void resized() override
    {
        name.setBounds (20, 52, getWidth() - 40, 44);
        accept.setBounds (getWidth() - 20 - 112, getHeight() - 60, 112, 40);
        cancel.setBounds (accept.getX() - 8 - 96, accept.getY(), 96, 40);
    }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (hover);
        g.fillRoundedRectangle (r, 16.0f);
        g.setColour (edge);
        g.drawRoundedRectangle (r, 16.0f, 1.0f);
        g.setColour (fg);
        g.setFont (font (15.0f, true));
        g.drawText ("Renombrar " + juce::String (count) + " sonidos", 20, 16, getWidth() - 40, 24, juce::Justification::centredLeft);
        const auto base = name.getText().trim();
        g.setFont (font (13.0f));
        g.setColour (muted);
        g.drawText (tr8 ("Quedar\xc3\xa1n: ") + base + " 01, " + base + tr8 (" 02\xe2\x80\xa6"), 20, 104, getWidth() - 40, 20,
                    juce::Justification::centredLeft);
        g.drawText ("Cambia el nombre de los archivos originales.", 20, 126, getWidth() - 40, 20, juce::Justification::centredLeft);
    }
};

struct BigWave : juce::Component
{
    Sample sample;
    double progress = 0;
    std::function<void (juce::File)> onMenu;
    BigWave() { setMouseCursor (juce::MouseCursor::DraggingHandCursor); }
    void mouseDown (const juce::MouseEvent& e) override { if (e.mods.isPopupMenu() && onMenu) onMenu (sample.file); }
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
    int chosen = 0, dropRow = -1;
    std::function<void (int)> onPick, onMenu;
    int getNumRows() override { return folders.size() + 1; }
    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool) override
    {
        if (row == chosen) { g.setColour (hover); g.fillRoundedRectangle (0, 0, (float) w, (float) h - 4, 6); }
        if (row == dropRow) { g.setColour (accent); g.drawRoundedRectangle (1.0f, 1.0f, (float) w - 2, (float) h - 6, 6.0f, 2.0f); }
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
    bool dragged = false, selected = false;
    std::function<void()> onPlay;
    std::function<void (juce::File)> onMenu;

    SimilarCard() { addAndMakeVisible (star); setMouseCursor (juce::MouseCursor::DraggingHandCursor); }
    void resized() override { star.setBounds (12, 10, 44, 44); }
    juce::Rectangle<int> waveArea() const { return { 296, 10, juce::jmax (0, getWidth() - 308), 44 }; }
    void paint (juce::Graphics& g) override
    {
        g.setColour (selected ? selectedRow : panel);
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
    void mouseDown (const juce::MouseEvent& e) override { dragged = false; if (e.mods.isPopupMenu() && onMenu) onMenu (s.file); }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! dragged && e.getDistanceFromDragStart() > 6) { dragged = true; dragOut (s.file, this); }
    }
    void mouseUp (const juce::MouseEvent& e) override { if (! dragged && ! e.mods.isPopupMenu() && onPlay) onPlay(); }
};

struct SimilarPage : juce::Component
{
    Sample reference;
    Pill back { "Volver a la biblioteca" };
    juce::OwnedArray<SimilarCard> cards;
    std::function<bool (const juce::KeyPress&)> onKey;

    SimilarPage() { addAndMakeVisible (back); setWantsKeyboardFocus (true); }
    bool keyPressed (const juce::KeyPress& key) override { return onKey && onKey (key); }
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

        if (auto* saved = proc.library.getSetting ("searches", {}).getArray())
            for (auto& value : *saved) searches.add (value.toString());
        search.onReturnKey = [this] { rememberSearch (true); };
        search.onFocusLost = [this] { rememberSearch (false); };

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
            else if (selected.isNotEmpty()) audition (selected);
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
        bigWave.onMenu = [this] (juce::File f) { showFileMenu (f, false); };

        table.setMultipleSelectionEnabled (true);
        showFolders = (bool) proc.library.getSetting ("folders", true);
        foldersButton.setToggleState (showFolders, juce::dontSendNotification);
        foldersButton.onClick = [this]
        {
            showFolders = foldersButton.getToggleState();
            proc.library.setSetting ("folders", showFolders);
            resized();
        };
        addAndMakeVisible (foldersButton);
        dragHint.setFont (font (13.0f, true));
        dragHint.setJustificationType (juce::Justification::centred);
        dragHint.setColour (juce::Label::backgroundColourId, hover);
        dragHint.setColour (juce::Label::outlineColourId, accent);
        dragHint.setInterceptsMouseClicks (false, false);
        addChildComponent (dragHint);

        similarView.setViewedComponent (&similarPage, false);
        similarView.setWantsKeyboardFocus (false);
        similarPage.onKey = [this] (const juce::KeyPress& key) { return keyPressed (key); };
        setWantsKeyboardFocus (true);
        similarView.setScrollBarsShown (true, false);
        similarPage.back.onClick = [this] { similarTo.clear(); refresh(); resized(); };
        addChildComponent (similarView);

        proc.library.addChangeListener (this);
        setResizable (true, proc.wrapperType != juce::AudioProcessor::wrapperType_Standalone);
        setResizeLimits (1160, 600, 2600, 1600);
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
            if (auto* editor = dynamic_cast<Editor*> (safe.getComponent()))
                if (editor->isShowing()) editor->table.grabKeyboardFocus();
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
    void filesDropped (const juce::StringArray& files, int x, int y) override
    {
        dropping = false;
        repaint();
        const int folder = folderRowAt ({ x, y });
        bool ours = folder > 0;
        for (auto& p : files)
        {
            bool known = false;
            for (auto& s : all) known = known || s.file == juce::File (p);
            ours = ours && known;
        }
        if (ours) moveTo (files, juce::File (folderModel.folders[folder - 1]));
        else proc.library.addPaths (files);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (bg);
        g.setColour (juce::Colour (headerColours[colour].back));
        g.fillRect (0, 0, getWidth(), headerHeight);
        g.setColour (bottomBg);
        const int left = showFolders ? sideWidth : 0;
        g.fillRect (left, getHeight() - bottomHeight, getWidth() - left, bottomHeight);
        g.setColour (line);
        g.fillRect (left, getHeight() - bottomHeight, getWidth() - left, 1);
        if (! showFolders) return;
        g.fillRect (sideWidth - 1, headerHeight, 1, getHeight() - headerHeight);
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
                : all.empty() ? tr8 ("Arrastra aqu\xc3\xad carpetas o audios\no usa \"+ Agregar\"")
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
        if (renameCard == nullptr)   // la ventana de renombrar no se cierra si la lista se actualiza
        {
            overlay.reset();
            settingsCard.reset();
            columnCard.reset();
            title.open = false;
        }

        auto r = getLocalBounds();

        auto top = juce::Rectangle<int> (16, 12, getWidth() - 32, 44);
        title.setBounds (top.removeFromLeft (192));
        top.removeFromLeft (12);
        auto fromRight = [&top] (juce::Component& c, int w) { c.setBounds (top.removeFromRight (w)); top.removeFromRight (12); };
        fromRight (metaButton, 92);
        fromRight (foldersButton, 86);
        fromRight (favButton, favButton.idealWidth());
        fromRight (shotButton, shotButton.idealWidth());
        fromRight (loopButton, loopButton.idealWidth());
        fromRight (keyButton, keyButton.idealWidth());
        fromRight (bpmButton, bpmButton.idealWidth());
        search.setBounds (top);
        headerHeight = layoutChips();
        r.removeFromTop (headerHeight);

        auto side = r.removeFromLeft (showFolders ? sideWidth : 0);
        auto bottom = r.removeFromBottom (bottomHeight);
        playButton.setBounds (bottom.getX() + 16, bottom.getY() + 22, 48, 48);
        bigWave.setBounds (bottom.getX() + 80, bottom.getY() + 18, bottom.getWidth() - 96, 56);
        side.removeFromTop (45);
        side = side.withTrimmedLeft (16).withTrimmedRight (17).withTrimmedBottom (12);
        const int foldersHeight = juce::jmin (folderModel.getNumRows() * 48, juce::jmax (48, side.getHeight() - 52));
        folderBox.setBounds (side.removeFromTop (foldersHeight));
        side.removeFromTop (4);
        addButton.setBounds (side.removeFromTop (44));
        folderBox.setVisible (showFolders);
        addButton.setVisible (showFolders);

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
        if (overlay != nullptr)
        {
            overlay->setBounds (getLocalBounds());
            if (renameCard != nullptr) renameCard->setCentrePosition (getLocalBounds().getCentre());
            overlay->toFront (false);
        }
        repaint();
    }

    // ---------- tabla ----------
    int getNumRows() override { return (int) rows.size(); }
    void paintListBoxItem (int, juce::Graphics&, int, int, bool) override {}
    void selectedRowsChanged (int row) override
    {
        if (syncing) return;
        marked = selectedPaths();
        if (row >= 0 && row < (int) rows.size() && table.isRowSelected (row))
        {
            show (rows[(size_t) row].s);
            if (! byMouse) audition (selected);
        }
        table.updateContent();
    }

    juce::StringArray rowPaths (int row) const
    {
        const auto& item = rows[(size_t) row];
        if (item.pack && ! item.open) return item.members;
        return juce::StringArray (item.s.file.getFullPathName());
    }

    juce::StringArray selectedPaths() const
    {
        juce::StringArray result;
        const auto set = table.getSelectedRows();
        for (int i = 0; i < set.size(); ++i)
            if (set[i] >= 0 && set[i] < (int) rows.size()) result.addArray (rowPaths (set[i]));
        return result;
    }

    // Raton sobre una fila, como en Windows: clic, Ctrl+clic, Shift+clic, clic derecho y arrastre
    void pressRow (int row, const juce::MouseEvent& e)
    {
        if (row < 0 || row >= (int) rows.size()) return;
        pressedRow = row;
        pressedWasSelected = table.isRowSelected (row);
        dragging = externalDrag = false;
        const auto item = rows[(size_t) row];
        byMouse = true;
        if (! pressedWasSelected) table.selectRowsBasedOnModifierKeys (row, e.mods, false);
        byMouse = false;
        table.grabKeyboardFocus();
        if (e.mods.isPopupMenu()) { showFileMenu (item.s.file, true); return; }
        if (table.isRowSelected (row) && ! (pressedWasSelected && e.mods.isCommandDown()))
        {
            show (item.s);
            audition (item.s.file.getFullPathName());
        }
    }

    // Mientras el raton siga dentro del programa se puede soltar en una carpeta;
    // al salir de la ventana pasa a ser un arrastre de Windows (hacia el DAW o el Explorador)
    void dragRow (const juce::MouseEvent& e)
    {
        if (externalDrag || e.mods.isPopupMenu() || e.getDistanceFromDragStart() < 6) return;
        if (pressedRow < 0 || pressedRow >= (int) rows.size()) return;
        dragging = true;
        auto paths = table.isRowSelected (pressedRow) ? selectedPaths() : rowPaths (pressedRow);
        const auto pos = e.getEventRelativeTo (this).getPosition();

        if (! getLocalBounds().contains (pos))
        {
            externalDrag = true;
            endDragHint();
            if (table.getNumSelectedRows() <= 1)
                paths = juce::StringArray (rows[(size_t) pressedRow].s.file.getFullPathName());
            juce::DragAndDropContainer::performExternalDragDropOfFiles (paths, false, e.eventComponent);
            return;
        }
        folderModel.dropRow = folderRowAt (pos);
        folderBox.repaint();
        dragHint.setText ((folderModel.dropRow > 0 ? "Mover " : "") + juce::String (paths.size())
                              + (paths.size() == 1 ? " sonido" : " sonidos"), juce::dontSendNotification);
        dragHint.setBounds (pos.x + 14, pos.y + 10, 150, 28);
        dragHint.setVisible (true);
        dragHint.toFront (false);
    }

    void releaseRow (const juce::MouseEvent& e)
    {
        if (dragging)
        {
            const int folder = externalDrag ? -1 : folderRowAt (e.getEventRelativeTo (this).getPosition());
            const auto paths = pressedRow >= 0 && pressedRow < (int) rows.size()
                                   ? (table.isRowSelected (pressedRow) ? selectedPaths() : rowPaths (pressedRow))
                                   : juce::StringArray();
            dragging = false;
            endDragHint();
            if (folder > 0 && ! paths.isEmpty())
                juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<Editor> (this), paths,
                                                  dir = juce::File (folderModel.folders[folder - 1])]
                                                 { if (safe != nullptr) safe->moveTo (paths, dir); });
            return;
        }
        if (pressedWasSelected && ! e.mods.isPopupMenu() && pressedRow < (int) rows.size())
        {
            byMouse = true;
            table.selectRowsBasedOnModifierKeys (pressedRow, e.mods, true);
            byMouse = false;
        }
    }

    void endDragHint()
    {
        dragHint.setVisible (false);
        folderModel.dropRow = -1;
        folderBox.repaint();
    }

    int folderRowAt (juce::Point<int> position)
    {
        if (! showFolders || similarTo.isNotEmpty()) return -1;
        const auto p = folderBox.getLocalPoint (this, position);
        if (! folderBox.getLocalBounds().contains (p)) return -1;
        const int row = folderBox.getRowContainingPosition (p.x, p.y);
        return row > 0 && row <= folderModel.folders.size() ? row : -1;
    }

    void moveTo (const juce::StringArray& paths, const juce::File& folder)
    {
        std::vector<Library::FileMove> moves;
        for (auto& p : paths)
        {
            const juce::File from (p);
            if (from.getParentDirectory() != folder) moves.push_back ({ from, folder.getChildFile (from.getFileName()) });
        }
        if (moves.empty()) return;
        applyMoves (moves, false);
    }

    void applyMoves (const std::vector<Library::FileMove>& moves, bool renaming)
    {
        proc.stop();
        int failed = 0;
        const auto result = proc.library.moveFiles (moves, renaming, failed);
        marked = result;
        if (! result.isEmpty()) selected = result[0];
        reload();
        if (failed > 0)
            juce::NativeMessageBox::showAsync (juce::MessageBoxOptions()
                .withIconType (juce::MessageBoxIconType::WarningIcon)
                .withTitle ("Sample Manager")
                .withMessage ("No se pudieron cambiar " + juce::String (failed)
                              + tr8 (" archivos. Puede que est\xc3\xa9n abiertos en otro programa."))
                .withButton ("OK")
                .withAssociatedComponent (this), nullptr);
    }

    void showFileMenu (const juce::File& file, bool fromList)
    {
        if (! file.existsAsFile()) return;
        juce::PopupMenu m;
        m.setLookAndFeel (&theme);
        m.addItem (tr8 ("Abrir ubicaci\xc3\xb3n en Windows"), [file] { file.revealToUser(); });
        const auto paths = fromList ? selectedPaths() : juce::StringArray();
        if (paths.size() > 1)
            m.addItem ("Renombrar " + juce::String (paths.size()) + " sonidos...",
                       [safe = juce::Component::SafePointer<Editor> (this), paths]
                       { if (safe != nullptr) safe->showRename (paths); });
        m.showMenuAsync (juce::PopupMenu::Options().withStandardItemHeight (32));
    }

    // Nombre propuesto: lo que tienen en comun los nombres originales
    static juce::String commonName (const juce::StringArray& paths)
    {
        const juce::File first (paths[0]);
        auto base = first.getFileNameWithoutExtension();
        for (auto& p : paths)
        {
            const auto other = juce::File (p).getFileNameWithoutExtension();
            int i = 0;
            while (i < base.length() && i < other.length()
                   && juce::CharacterFunctions::toLowerCase (base[i]) == juce::CharacterFunctions::toLowerCase (other[i])) ++i;
            base = base.substring (0, i);
        }
        base = base.trimCharactersAtEnd ("0123456789 _-#(.");
        if (base.length() < 2) base = first.getFileNameWithoutExtension().trimCharactersAtEnd ("0123456789 _-#(.");
        return base.length() < 2 ? first.getParentDirectory().getFileName() : base;
    }

    void showRename (const juce::StringArray& paths)
    {
        overlay.reset();
        settingsCard.reset();
        columnCard.reset();
        renameCard = std::make_unique<RenameCard>();
        renameCard->count = paths.size();
        renameCard->name.setText (commonName (paths), false);
        renameCard->setSize (400, 220);
        renameCard->setCentrePosition (getLocalBounds().getCentre());
        const juce::Component::SafePointer<Editor> safe (this);
        const auto accept = [safe, paths]
        {
            juce::MessageManager::callAsync ([safe, paths] { if (safe != nullptr) safe->renameAll (paths); });
        };
        renameCard->accept.onClick = accept;
        renameCard->name.onReturnKey = accept;
        renameCard->cancel.onClick = [this] { closeMenus(); };
        renameCard->name.onEscapeKey = [this] { closeMenus(); };
        openOverlay (*renameCard);
        // El foco se pide cuando el menu ya se ha cerrado del todo
        juce::Timer::callAfterDelay (120, [safe]
        {
            if (safe == nullptr || safe->renameCard == nullptr) return;
            safe->renameCard->name.grabKeyboardFocus();
            safe->renameCard->name.selectAll();
        });
    }

    void renameAll (const juce::StringArray& paths)
    {
        if (renameCard == nullptr) return;
        const auto base = juce::File::createLegalFileName (renameCard->name.getText().trim()).trim();
        if (base.isEmpty()) return;
        overlay.reset();
        renameCard.reset();
        std::vector<Library::FileMove> moves;
        const int digits = paths.size() > 99 ? 3 : 2;
        for (int i = 0; i < paths.size(); ++i)
        {
            const juce::File from (paths[i]);
            const auto name = base + " " + juce::String (i + 1).paddedLeft ('0', digits) + from.getFileExtension();
            moves.push_back ({ from, from.getSiblingFile (name) });
        }
        applyMoves (moves, true);
        table.grabKeyboardFocus();
    }

    void audition (const juce::String& path)
    {
        playingPath = path;
        proc.play (juce::File (path));
    }

    bool keyPressed (const juce::KeyPress& key) override
    {
        const bool up = key == juce::KeyPress::upKey, down = key == juce::KeyPress::downKey;
        if (similarTo.isNotEmpty())
        {
            int step = up ? -2 : down ? 2 : key == juce::KeyPress::leftKey ? -1 : key == juce::KeyPress::rightKey ? 1 : 0;
            auto& cards = similarPage.cards;
            if (step == 0 || cards.isEmpty()) return false;
            chooseSimilar (similarIndex < 0 ? 0 : juce::jlimit (0, cards.size() - 1, similarIndex + step));
            return true;
        }
        if ((! up && ! down) || rows.empty()) return false;
        const int current = table.getSelectedRow();
        table.selectRow (juce::jlimit (0, (int) rows.size() - 1, current < 0 ? 0 : current + (up ? -1 : 1)));
        table.grabKeyboardFocus();
        return true;
    }

    void chooseSimilar (int index)
    {
        auto& cards = similarPage.cards;
        if (index < 0 || index >= cards.size()) return;
        similarIndex = index;
        for (int i = 0; i < cards.size(); ++i) { cards[i]->selected = i == index; cards[i]->repaint(); }
        const auto area = cards[index]->getBounds();
        const int top = similarView.getViewPositionY(), height = similarView.getViewHeight();
        if (area.getY() < top) similarView.setViewPosition (0, area.getY() - 12);
        else if (area.getBottom() > top + height) similarView.setViewPosition (0, area.getBottom() + 12 - height);
        audition (cards[index]->s.file.getFullPathName());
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
            cell.events = rowEvents (row);
            cell.onCommit = [safe, path, i] (juce::String v) { if (safe != nullptr) safe->setFieldLater (path, fieldKeys[i], v); };
            cell.set (fieldOf (item.s, i));
        }
        view->selected = table.isRowSelected (row);
        view->events = rowEvents (row);
        view->star.events = view->events;

        view->star.on = item.s.favorite;
        view->star.onClick = [safe, path, on = item.s.favorite]
        {
            juce::MessageManager::callAsync ([safe, path, on] { if (safe != nullptr) safe->proc.library.setFavorite (path, ! on); });
        };
        view->sound.row = item;
        view->sound.events = view->events;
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
    RowEvents rowEvents (int row)
    {
        return { [this, row] (const juce::MouseEvent& e) { pressRow (row, e); },
                 [this] (const juce::MouseEvent& e) { dragRow (e); },
                 [this] (const juce::MouseEvent& e) { releaseRow (e); } };
    }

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

        rebuildChips();
        refresh();
        resized();
    }

    // Las diez del boceto, despues las etiquetas de tus sonidos y al final tus busquedas guardadas
    void rebuildChips()
    {
        juce::StringArray names, tags;
        for (auto* n : chipNames) names.add (tr8 (n));
        for (auto& s : all)
            if (s.tag.isNotEmpty() && ! names.contains (s.tag, true)) tags.addIfNotAlreadyThere (s.tag, true);
        tags.sort (true);
        names.addArray (tags);
        for (auto& q : searches) names.addIfNotAlreadyThere (q, true);

        // Se reutilizan los botones existentes para no perder un clic en curso
        juce::OwnedArray<Pill> next;
        for (auto& name : names)
        {
            Pill* b = nullptr;
            for (int i = 0; i < chips.size() && b == nullptr; ++i)
                if (chips[i]->getButtonText() == name) b = chips.removeAndReturn (i);
            if (b == nullptr)
            {
                b = new Pill (name);
                b->radius = 10.0f;
                b->onClick = [this, b]
                {
                    if (juce::ModifierKeys::currentModifiers.isPopupMenu()) { showChipMenu (b->getButtonText()); return; }
                    chipFilter = chipFilter == b->getButtonText() ? juce::String() : b->getButtonText();
                    refresh();
                };
                addAndMakeVisible (b);
            }
            next.add (b);
        }
        chips.swapWith (next);
    }

    void showChipMenu (const juce::String& name)
    {
        if (! searches.contains (name, true)) return;
        juce::PopupMenu m;
        m.addItem (tr8 ("Quitar b\xc3\xbasqueda guardada"), [safe = juce::Component::SafePointer<Editor> (this), name]
        {
            if (safe == nullptr) return;
            safe->searches.removeString (name, true);
            if (safe->chipFilter == name) safe->chipFilter.clear();
            safe->storeSearches();
        });
        m.showMenuAsync ({});
    }

    void rememberSearch (bool select)
    {
        const auto q = search.getText().trim();
        if (q.length() < 2 || q.length() > 30 || (! select && rows.empty())) return;
        bool exists = searches.contains (q, true);
        for (auto* n : chipNames) exists = exists || q.equalsIgnoreCase (tr8 (n));
        for (auto& s : all) exists = exists || s.tag.equalsIgnoreCase (q);
        if (! exists) searches.add (q);
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<Editor> (this), q, select]
        {
            if (safe == nullptr) return;
            if (select)
            {
                for (auto* b : safe->chips) if (b->getButtonText().equalsIgnoreCase (q)) safe->chipFilter = b->getButtonText();
                safe->search.setText ({}, false);
            }
            safe->storeSearches();
            if (select)
            {
                for (auto* b : safe->chips) if (b->getButtonText().equalsIgnoreCase (q)) safe->chipFilter = b->getButtonText();
                safe->refresh();
            }
        });
    }

    void storeSearches()
    {
        juce::Array<juce::var> values;
        for (auto& q : searches) values.add (q);
        proc.library.setSetting ("searches", values);
        rebuildChips();
        refresh();
        resized();
    }

    // Coloca las etiquetas en filas y devuelve el alto de la cabecera
    int layoutChips()
    {
        int x = 16, y = 66;
        for (auto* b : chips)
        {
            const int w = juce::jmax (chipWidth, b->idealWidth (8));
            if (x + w > getWidth() - 16) { x = 16; y += chipRowStep; }
            const bool fits = y < 66 + 3 * chipRowStep;
            b->setVisible (fits);
            b->setBounds (x, y, w, chipHeight);
            x += w + 8;
        }
        return headerBase + juce::jmin (2, (y - 66) / chipRowStep) * chipRowStep;
    }

    void styleHeader()
    {
        const juce::Colour front (headerColours[colour].front);
        title.ink = front;
        metaButton.ink = front;
        foldersButton.ink = front;
        foldersButton.repaint();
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
        if (chipFilter.isNotEmpty())
        {
            const bool saved = searches.contains (chipFilter, true);
            const bool found = saved ? (s.name + " " + s.author + " " + s.tag + " " + s.comment).containsIgnoreCase (chipFilter)
                                     : matchesChip (s, chipFilter);
            if (! found) return false;
        }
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
            first.count = (int) items.size();
            for (auto* item : items) first.members.add (item->file.getFullPathName());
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
        syncing = true;
        layoutTable();
        int index = -1;
        for (int i = 0; i < (int) rows.size(); ++i)
            if (rows[(size_t) i].s.file.getFullPathName() == selected) { index = i; break; }
        juce::SparseSet<int> chosenRows;
        for (int i = 0; i < (int) rows.size(); ++i)
            if (marked.contains (rows[(size_t) i].s.file.getFullPathName())) chosenRows.addRange ({ i, i + 1 });
        if (chosenRows.isEmpty() && index >= 0) chosenRows.addRange ({ index, index + 1 });
        table.setSelectedRows (chosenRows, juce::dontSendNotification);
        syncing = false;
        table.updateContent();
        rebuildSimilar();
        repaint();
    }

    void layoutTable()
    {
        const int wanted = (int) rows.size() * rowHeight;
        const int available = juce::jmax (0, tableArea.getHeight() - similarStrip);
        table.setBounds (tableArea.withHeight (juce::jmin (wanted, available)));
        table.updateContent();
        similarButton.setBounds (tableArea.getRight() - 16 - 184, tableArea.getBottom() - 52, 184, 44);
        columnBar.rowWidth = table.getVisibleContentWidth();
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
        similarIndex = -1;
        rebuildSimilar();
        similarView.setViewPosition (0, 0);
        resized();
        similarPage.grabKeyboardFocus();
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
            card->onMenu = [this] (juce::File file) { showFileMenu (file, false); };
            card->star.onClick = [safe, path, on = card->s.favorite]
            {
                juce::MessageManager::callAsync ([safe, path, on] { if (safe != nullptr) safe->proc.library.setFavorite (path, ! on); });
            };
            const int index = similarPage.cards.size() - 1;
            card->selected = index == similarIndex;
            card->onPlay = [this, index, path]
            {
                similarPage.grabKeyboardFocus();
                if (similarIndex == index && proc.transport.isPlaying() && playingPath == path) { proc.stop(); return; }
                chooseSimilar (index);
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
            safe->renameCard.reset();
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
        renameCard.reset();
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
        renameCard.reset();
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
         favButton { "Favoritos (0)" }, addButton { "+ Agregar" }, similarButton { "Similares" };
    CheckLabel metaButton { "Metadatos" }, foldersButton { "Carpetas" };
    juce::Label dragHint;
    std::unique_ptr<RenameCard> renameCard;
    juce::StringArray marked;
    int pressedRow = -1;
    bool showFolders = true, byMouse = false, pressedWasSelected = false, dragging = false, externalDrag = false;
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
    juce::StringArray searches;
    int headerHeight = headerBase, similarIndex = -1;
    bool syncing = false;
    std::vector<Sample> all;
    std::vector<Row> rows;
    juce::StringArray openPacks;
    juce::String selected, similarTo, folderFilter, chipFilter, keyFilter, playingPath;
    int bpmRange = 0, colour = 0;
    bool grouping = true, showMeta = false, dropping = false, onlyLoop = false, onlyShot = false, onlyFav = false;
};
} // namespace

juce::AudioProcessorEditor* SampleManagerProcessor::createEditor() { return new Editor (*this); }
