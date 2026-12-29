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

constexpr int numFields = 7, typeField = 4, commentField = 5, tagField = 6;
const char* const fieldKeys[numFields] = { "name", "author", "bpm", "key", "type", "comment", "tag" };
const char* const fieldTitles[numFields] = { "Nombre", "Autor", "BPM", "Nota", "Tipo", "Comentario", "Etiqueta" };

// Las etiquetas fijas de la cabecera del boceto
const char* const chipNames[10] = { "Bass", "Drums", "Kick", "Snare", "Percusi\xc3\xb3n", "Synth", "Voz", "Guitarra", "Limpio", "Seco" };

constexpr int headerBase = 104, chipRowStep = 32, chipWidth = 68, chipHeight = 26, bottomHeight = 92, sideWidth = 200, metaWidth = 288,
              columnsHeight = 46, rowHeight = 65;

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
                 case 3: return s.key;  case 4: return s.type; case 5: return s.comment; default: return s.tag; }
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

const juce::uint32 palette[9] = { 0xff8e3f8a, 0xffb34a2c, 0xff3c7d1f, 0xff2f7a5c, 0xff3d5f9e, 0xff66449e, 0xff8a5a00, 0xff1f7478, 0xffa33b5c };

juce::Colour colourFor (const Sample& s)
{
    if (s.color.isNotEmpty()) return juce::Colour ((juce::uint32) s.color.getHexValue64());
    static const std::pair<const char*, juce::uint32> known[] = {
        { "bajo", 0xff8e3f8a }, { "bass", 0xff8e3f8a }, { "kick", 0xffb34a2c }, { "drum", 0xff3c7d1f }, { "drums", 0xff3c7d1f },
        { "voz", 0xff2f7a5c }, { "synth", 0xff3d5f9e }, { "snare", 0xff66449e }, { "guitarra", 0xff8a5a00 },
        { "perc", 0xff1f7478 }, { "808", 0xffa33b5c }, { "conga", 0xff9a5b24 } };
    const auto key = s.tag.isNotEmpty() ? s.tag : s.file.getParentDirectory().getFileName();
    for (auto& k : known)
        if (key.equalsIgnoreCase (k.first)) return juce::Colour (k.second);
    return juce::Colour (palette[(juce::uint32) key.hashCode() % 9]);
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
    bool dashed = false, bold = false, withStar = false, closable = false;

    explicit Pill (const juce::String& label = {}) : juce::Button (label)
    {
        setButtonText (label);
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setWantsKeyboardFocus (false);
        setMouseClickGrabsKeyboardFocus (false);
    }
    int idealWidth (int padding = 16) const
    {
        return textWidth (font (textSize, bold), getButtonText()) + padding * 2 + (withStar ? 28 : 0) + (closable ? 18 : 0);
    }
    void look (juce::Colour f, juce::Colour b, juce::Colour i) { fill = f; border = b; ink = i; repaint(); }
    bool onClose() const { return closable && getMouseXYRelative().x >= getWidth() - 24; }
    // onClick llega despues: aqui se recuerda si fue con el boton derecho
    bool rightClick = false;
    void clicked (const juce::ModifierKeys& mods) override { rightClick = mods.isPopupMenu(); }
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
        if (closable)
        {
            const auto x = content.removeFromRight (24).toFloat().withSizeKeepingCentre (8, 8).translated (-3.0f, 0);
            g.drawLine ({ x.getTopLeft(), x.getBottomRight() }, 1.8f);
            g.drawLine ({ x.getTopRight(), x.getBottomLeft() }, 1.8f);
            content.removeFromLeft (6);
        }
        g.drawText (getButtonText(), content, juce::Justification::centred, false);
    }
};

struct TitleButton : juce::Button
{
    juce::Colour ink = juce::Colours::white;
    bool rightClick = false;
    TitleButton() : juce::Button ("Sample Manager")
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setWantsKeyboardFocus (false);
        setMouseClickGrabsKeyboardFocus (false);
    }
    void clicked (const juce::ModifierKeys& mods) override { rightClick = mods.isPopupMenu(); }
    void paintButton (juce::Graphics& g, bool, bool) override
    {
        g.setColour (ink);
        g.setFont (font (18.0f, true));
        g.drawText ("Sample Manager", getLocalBounds(), juce::Justification::centredLeft, false);
    }
};

struct CheckLabel : juce::Button
{
    juce::Colour ink = juce::Colours::white;
    explicit CheckLabel (const juce::String& label) : juce::Button (label)
    {
        setClickingTogglesState (true);
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setWantsKeyboardFocus (false);
        setMouseClickGrabsKeyboardFocus (false);
    }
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

// TAB (o Shift+TAB) pasa la misma edicion al sonido siguiente (o anterior)
struct TabListener : juce::KeyListener
{
    std::function<void (bool)> go;
    bool keyPressed (const juce::KeyPress& key, juce::Component*) override
    {
        if (key.getKeyCode() != juce::KeyPress::tabKey) return false;
        juce::MessageManager::callAsync ([action = go, back = key.getModifiers().isShiftDown()] { if (action) action (back); });
        return true;
    }
};

struct EditCell : juce::Label
{
    TabListener tabKeys;
    std::function<void (bool)> onTab;
    std::function<void()> onMenuShown;
    RowEvents events;
    juce::String raw;
    bool showDash = true;
    juce::File file;
    std::function<void (juce::String)> onCommit;
    std::function<juce::StringArray()> getTargets;   // a que sonidos afecta lo que se escribe
    juce::StringArray targets;
    bool chooses = false;                            // "Tipo": un clic abre las opciones

    EditCell()
    {
        setEditable (false, true, false);
        setBorderSize ({ 0, 0, 0, 0 });
        setMinimumHorizontalScale (1.0f);
        tabKeys.go = [safe = juce::Component::SafePointer<juce::Component> (this)] (bool back)
        {
            auto* cell = dynamic_cast<EditCell*> (safe.getComponent());
            if (cell == nullptr) return;
            const auto next = cell->onTab;
            if (next) next (back);
            if (safe != nullptr) cell->hideEditor (false);
        };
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
        targets = getTargets ? getTargets() : juce::StringArray();
        e->addKeyListener (&tabKeys);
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
    void mouseUp (const juce::MouseEvent& e) override
    {
        const juce::Component::SafePointer<juce::Component> safe (this);
        const bool plain = chooses && ! e.mods.isPopupMenu() && ! e.mods.isCommandDown() && ! e.mods.isShiftDown()
                               && e.getDistanceFromDragStart() <= 6 && ! isBeingEdited();
        if (events.release) events.release (e);
        if (safe == nullptr) return;
        juce::Label::mouseUp (e);
        if (plain) showChoices();
    }

    // Abre el campo para escribir y se asegura de que el teclado quede en el
    void openEditor()
    {
        showEditor();
        for (int delay : { 120, 350, 700 })
            juce::Timer::callAfterDelay (delay, [safe = juce::Component::SafePointer<juce::Component> (this)]
            {
                if (auto* cell = dynamic_cast<EditCell*> (safe.getComponent()))
                    if (auto* e = cell->getCurrentTextEditor())
                        if (! e->hasKeyboardFocus (false)) e->grabKeyboardFocus();
            });
    }

    void commit (const juce::String& v)
    {
        targets = getTargets ? getTargets() : juce::StringArray();
        if (onCommit) onCommit (v);
    }

    void showChoices()
    {
        juce::PopupMenu m;
        m.setLookAndFeel (&getLookAndFeel());
        const juce::Component::SafePointer<juce::Component> safe (this);
        const auto pick = [safe] (const juce::String& v)
        {
            if (auto* cell = dynamic_cast<EditCell*> (safe.getComponent())) cell->commit (v);
        };
        m.addItem ("One Shot", true, raw == "One Shot", [pick] { pick ("One Shot"); });
        m.addItem ("Loop", true, raw == "Loop", [pick] { pick ("Loop"); });
        m.addSeparator();
        m.addItem (tr8 ("Escribir otro\xe2\x80\xa6"), [safe]
        {
            juce::Timer::callAfterDelay (120, [safe]
            {
                if (auto* cell = dynamic_cast<EditCell*> (safe.getComponent())) cell->openEditor();
            });
        });
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withStandardItemHeight (32));
        if (onMenuShown) onMenuShown();
    }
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
            if (! row.s.loop && ! row.s.type.equalsIgnoreCase ("One Shot"))
            {
                // otro tipo escrito a mano: un rombo
                p.startNewSubPath (x + 12 * k, y + 5 * k);
                p.lineTo (x + 19 * k, y + 12 * k);
                p.lineTo (x + 12 * k, y + 19 * k);
                p.lineTo (x + 5 * k, y + 12 * k);
                p.closeSubPath();
            }
            else if (row.s.loop)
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
    juce::Range<int> star, sound, field[numFields];

    Columns (int width, const bool* visible)
    {
        // Los anchos se calculan como si estuvieran todas; el hueco de las ocultas se lo queda Nombre
        const int fixed[numFields] = { 0, 0, 44, 40, 70, 0, 68 };
        const float flex[numFields] = { 1.4f, 0.8f, 0.0f, 0.0f, 0.0f, 1.2f, 0.0f };
        const float total = 3.4f, needed = 230.0f;
        const int used = 32 + 44 + 10 + 220 + 7 * 10 + 44 + 40 + 70 + 68;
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
        for (int i = numFields - 1; i >= 1; --i)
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
    EditCell cells[numFields];
    bool visible[numFields] = {};
    bool selected = false;
    RowEvents events;

    RowView()
    {
        addAndMakeVisible (star);
        addAndMakeVisible (sound);
        for (int i = 0; i < numFields; ++i)
        {
            cells[i].setFont (font (i == 0 ? 15.0f : 13.0f));
            cells[i].chooses = i == typeField;
            if (i == commentField) cells[i].setColour (juce::Label::textColourId, muted);
            addChildComponent (cells[i]);
        }
    }
    void resized() override
    {
        const Columns c (getWidth(), visible);
        star.setBounds (c.star.getStart(), 10, c.star.getLength(), 44);
        sound.setBounds (c.sound.getStart(), 6, c.sound.getLength(), 52);
        for (int i = 0; i < numFields; ++i)
        {
            cells[i].setVisible (visible[i]);
            if (! visible[i]) continue;
            juce::Rectangle<int> r (c.field[i].getStart(), 20, c.field[i].getLength(), 24);
            if (i == tagField) r = { c.field[i].getStart() + 9, 21, c.field[i].getLength() - 14, 22 };
            cells[i].setBounds (r);
        }
    }
    void paint (juce::Graphics& g) override
    {
        if (selected) { g.setColour (selectedRow); g.fillRect (0, 0, getWidth(), getHeight() - 1); }
        g.setColour (rowLine);
        g.fillRect (0, getHeight() - 1, getWidth(), 1);
        if (visible[tagField])
        {
            const Columns c (getWidth(), visible);
            g.setColour (colourFor (sound.row.s));
            g.drawRoundedRectangle ((float) c.field[tagField].getStart() + 0.5f, 19.5f, (float) c.field[tagField].getLength() - 1, 25.0f, 10.0f, 1.0f);
        }
    }
    void mouseDown (const juce::MouseEvent& e) override { if (events.press) events.press (e); }
    void mouseDrag (const juce::MouseEvent& e) override { if (events.drag) events.drag (e); }
    void mouseUp (const juce::MouseEvent& e) override { if (events.release) events.release (e); }
};

// Barra de columnas: clic derecho para mostrar u ocultar
struct ColumnBar : juce::Component
{
    bool visible[numFields] = { true, true, true, true, true, true, true };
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
        for (int i = 0; i < numFields; ++i)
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
    bool grouping = true, standalone = false, canRestore = false;
    int colour = 0;
    std::function<void()> onGrouping, onRename, onShortcuts, onWrite, onRestore, onAudio;
    std::function<void (int)> onColour;
    static constexpr int rowsY = 176, rowStep = 42;

    int wantedHeight() const { return rowsY + (standalone ? 5 : 4) * rowStep + 8; }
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
        g.setColour (line);
        g.fillRect (16, 172, getWidth() - 32, 1);
        g.setFont (font (13.0f));
        const char* rows[] = { "Renombrado", "Atajos", "Escribir datos en los archivos", "Restaurar etiquetas quitadas", "Ajustes de audio..." };
        for (int i = 0; i < (standalone ? 5 : 4); ++i)
        {
            g.setColour (i == 3 && ! canRestore ? muted.withAlpha (0.5f) : fg);
            g.drawText (rows[i], 16, rowsY + 2 + i * rowStep, getWidth() - 32, 40, juce::Justification::centredLeft);
        }
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (e.y >= 16 && e.y < 60) { if (onGrouping) onGrouping(); return; }
        for (int i = 0; i < 5; ++i)
            if (swatch (i).contains (e.getPosition())) { if (onColour) onColour (i); return; }
        if (e.y < rowsY) return;
        const int row = (e.y - rowsY) / rowStep;
        if (row == 0 && onRename) onRename();
        else if (row == 1 && onShortcuts) onShortcuts();
        else if (row == 2 && onWrite) onWrite();
        else if (row == 3 && canRestore && onRestore) onRestore();
        else if (row == 4 && standalone && onAudio) onAudio();
    }
};

// ---------- atajos de teclado ----------
struct Action { const char* id; const char* title; int code; int mods; };
const Action actions[] = {
    { "open", "Abrir ubicaci\xc3\xb3n del archivo", 'A', 0 },
    { "rename", "Renombrar los seleccionados", 'R', 0 },
    { "meta", "Mostrar u ocultar Metadatos", 'M', 0 },
    { "folders", "Mostrar u ocultar Carpetas", 'C', 0 },
    { "similar", "Abrir o cerrar Similares", 'S', 0 },
    { "favourite", "Marcar o quitar favorito", 'F', 0 },
    { "onlyfav", "Ver solo favoritos", 0, 0 },
    { "loop", "Filtro Loop", 'L', 0 },
    { "shot", "Filtro One Shot", 'O', 0 },
    { "play", "Reproducir o detener", ' ', 0 },
    { "search", "Buscar", 'F', juce::ModifierKeys::commandModifier },
    { "clear", "Quitar todos los filtros", 0, 0 },
    { "add", "Agregar carpeta", 0, 0 },
    { "write", "Escribir datos en los archivos", 0, 0 },
    { "settings", "Abrir Ajustes", 0, 0 },
    { "undo", "Deshacer", 'Z', juce::ModifierKeys::commandModifier },
    { "redo", "Rehacer", 'Y', juce::ModifierKeys::commandModifier } };
constexpr int numActions = (int) (sizeof (actions) / sizeof (actions[0]));

struct Shortcut
{
    int code = 0, mods = 0;
    static Shortcut of (const juce::KeyPress& key)
    {
        const int wanted = juce::ModifierKeys::commandModifier | juce::ModifierKeys::shiftModifier | juce::ModifierKeys::altModifier;
        return { (int) juce::CharacterFunctions::toUpperCase ((juce::juce_wchar) key.getKeyCode()), key.getModifiers().getRawFlags() & wanted };
    }
    bool operator== (const Shortcut& o) const { return code == o.code && mods == o.mods; }
    juce::String text() const
    {
        if (code == 0) return {};
        juce::String s;
        if (mods & juce::ModifierKeys::commandModifier) s << "Ctrl+";
        if (mods & juce::ModifierKeys::altModifier) s << "Alt+";
        if (mods & juce::ModifierKeys::shiftModifier) s << "Shift+";
        if (code == juce::KeyPress::spaceKey) return s + "Espacio";
        if (code > 32 && code < 256) return s + juce::String::charToString ((juce::juce_wchar) code);
        return s + juce::KeyPress (code).getTextDescription().toUpperCase();
    }
};

struct ShortcutCard : juce::Component
{
    Shortcut keys[numActions];
    int waiting = -1;
    std::function<void()> onStore, onClose;
    Pill reset { "Restaurar" }, done { "Cerrar" };

    ShortcutCard()
    {
        setWantsKeyboardFocus (true);
        for (auto* b : { &reset, &done }) addAndMakeVisible (b);
        done.look (accent, juce::Colours::transparentBlack, juce::Colour (0xff0c1f1a));
        done.bold = true;
        done.onClick = [this] { if (onClose) onClose(); };
        reset.onClick = [this]
        {
            for (int i = 0; i < numActions; ++i) keys[i] = { actions[i].code, actions[i].mods };
            waiting = -1;
            if (onStore) onStore();
            repaint();
        };
    }
    juce::Rectangle<int> row (int i) const { return { 16, 50 + i * 27, getWidth() - 32, 26 }; }
    void resized() override
    {
        done.setBounds (getWidth() - 16 - 100, getHeight() - 48, 100, 34);
        reset.setBounds (done.getX() - 8 - 110, done.getY(), 110, 34);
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
        g.drawText ("Atajos", 16, 14, 100, 24, juce::Justification::centredLeft);
        g.setColour (muted);
        g.setFont (font (12.0f));
        g.drawText ("Clic en una tecla para cambiarla. Supr la quita.", 100, 14, getWidth() - 116, 24, juce::Justification::centredRight);
        g.setFont (font (13.0f));
        for (int i = 0; i < numActions; ++i)
        {
            const auto area = row (i);
            g.setColour (fg);
            g.drawText (tr8 (actions[i].title), area.withTrimmedRight (130), juce::Justification::centredLeft);
            const auto box = area.withLeft (area.getRight() - 120).reduced (0, 2).toFloat();
            g.setColour (panel);
            g.fillRoundedRectangle (box, 6.0f);
            g.setColour (i == waiting ? accent : edge);
            g.drawRoundedRectangle (box, 6.0f, 1.0f);
            const auto text = keys[i].text();
            g.setColour (i == waiting ? accent : text.isEmpty() ? muted : fg);
            g.drawText (i == waiting ? tr8 ("Pulsa una tecla\xe2\x80\xa6") : text.isEmpty() ? juce::String ("Sin tecla") : text,
                        box.toNearestInt(), juce::Justification::centred);
        }
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        waiting = -1;
        for (int i = 0; i < numActions; ++i)
            if (row (i).contains (e.getPosition())) waiting = i;
        grabKeyboardFocus();
        repaint();
    }
    bool keyPressed (const juce::KeyPress& key) override
    {
        if (waiting < 0)
        {
            if (key == juce::KeyPress::escapeKey && onClose) onClose();
            return true;
        }
        const int code = key.getKeyCode();
        // TAB, Enter y las flechas ya tienen su funcion en la lista
        if (code == juce::KeyPress::tabKey || code == juce::KeyPress::returnKey || code == juce::KeyPress::upKey
            || code == juce::KeyPress::downKey || code == juce::KeyPress::leftKey || code == juce::KeyPress::rightKey)
            return true;
        if (code != juce::KeyPress::escapeKey)
        {
            const bool remove = code == juce::KeyPress::deleteKey || code == juce::KeyPress::backspaceKey;
            const auto wanted = remove ? Shortcut() : Shortcut::of (key);
            if (! remove)
                for (auto& k : keys)
                    if (k == wanted) k = {};   // una tecla solo hace una cosa
            keys[waiting] = wanted;
            if (onStore) onStore();
        }
        waiting = -1;
        repaint();
        return true;
    }
};

// Pide un BPM o una nota propios para el filtro
struct PromptCard : juce::Component
{
    juce::String title, hint, error;
    juce::TextEditor input;
    Pill cancel { "Cancelar" }, accept { "Agregar" };
    PromptCard()
    {
        input.setFont (font (14.0f));
        input.setJustification (juce::Justification::centredLeft);
        input.setIndents (12, 0);
        addAndMakeVisible (input);
        accept.look (accent, juce::Colours::transparentBlack, juce::Colour (0xff0c1f1a));
        accept.bold = true;
        for (auto* b : { &cancel, &accept }) addAndMakeVisible (b);
    }
    void resized() override
    {
        input.setBounds (16, 44, getWidth() - 32, 36);
        accept.setBounds (getWidth() - 16 - 100, getHeight() - 48, 100, 34);
        cancel.setBounds (accept.getX() - 8 - 96, accept.getY(), 96, 34);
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
        g.drawText (title, 16, 12, getWidth() - 32, 24, juce::Justification::centredLeft);
        g.setFont (font (12.0f));
        g.setColour (error.isNotEmpty() ? gold : muted);
        g.drawText (error.isNotEmpty() ? error : hint, 16, 84, getWidth() - 32, 20, juce::Justification::centredLeft);
    }
};

struct ColumnCard : juce::Component
{
    bool visible[numFields] = {};
    std::function<void (int)> onToggle;
    std::function<void()> onClose;
    static constexpr int closeAt = 6 + numFields * 44;
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (hover);
        g.fillRoundedRectangle (r, 8.0f);
        g.setColour (juce::Colour (0xff4a5061));
        g.drawRoundedRectangle (r, 8.0f, 1.0f);
        g.setFont (font (13.0f));
        for (int i = 0; i < numFields; ++i)
        {
            if (visible[i]) { g.setColour (accent); g.drawText (tr8 ("\xe2\x9c\x93"), 16, 6 + i * 44, 16, 44, juce::Justification::centredLeft); }
            g.setColour (fg);
            g.drawText (fieldTitles[i], 40, 6 + i * 44, getWidth() - 50, 44, juce::Justification::centredLeft);
        }
        g.setColour (juce::Colour (0xff4a5061));
        g.fillRect (6, closeAt, getWidth() - 12, 1);
        g.setColour (muted);
        g.drawText ("Cerrar", 0, closeAt + 1, getWidth(), 43, juce::Justification::centred);
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        const int i = (e.y - 6) / 44;
        if (e.y >= closeAt) { if (onClose) onClose(); }
        else if (i >= 0 && i < numFields && onToggle) onToggle (i);
    }
};

// Fila de colores de la misma paleta, para el menu de clic derecho
struct ColourRow : juce::PopupMenu::CustomComponent
{
    std::function<void (juce::String)> onPick;
    ColourRow() : juce::PopupMenu::CustomComponent (false) {}
    void getIdealSize (int& width, int& height) override { width = 10 * 28 + 24; height = 58; }
    juce::Rectangle<int> swatch (int i) const { return { 12 + i * 28, 27, 24, 24 }; }
    void paint (juce::Graphics& g) override
    {
        g.setColour (muted);
        g.setFont (font (12.0f));
        g.drawText ("Color", 12, 6, 200, 16, juce::Justification::centredLeft);
        for (int i = 0; i < 9; ++i)
        {
            g.setColour (juce::Colour (palette[i]));
            g.fillEllipse (swatch (i).toFloat().reduced (1.0f));
        }
        const auto a = swatch (9).toFloat().reduced (2.0f);
        g.setColour (muted);
        g.drawEllipse (a, 1.5f);
        g.drawText ("A", swatch (9), juce::Justification::centred);
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        for (int i = 0; i < 10; ++i)
            if (swatch (i).contains (e.getPosition()))
            {
                if (onPick) onPick (i < 9 ? juce::String::toHexString ((juce::int64) palette[i]) : juce::String());
                triggerMenuItem();
                return;
            }
    }
};

// Como se escribe el nombre final
struct NameFormat
{
    int textCase = 0, separator = 0, digits = 0;   // 0 = como esta / espacio / automatico
    juce::String find, replace;
    juce::String sep() const { return separator == 1 ? "_" : separator == 2 ? "-" : " "; }
    static juce::String caseName (int i)
    {
        const char* names[] = { "Como est\xc3\xa1", "MAY\xc3\x9aSCULAS", "min\xc3\xbasculas", "Cada Palabra" };
        return tr8 (names[juce::jlimit (0, 3, i)]);
    }
    static juce::String sepName (int i) { return i == 1 ? "Guion bajo _" : i == 2 ? "Guion -" : "Espacio"; }
    juce::String apply (juce::String out) const
    {
        if (find.isNotEmpty()) out = out.replace (find, replace, true);
        out = out.removeCharacters ("<>:\"/\\|?*");
        while (out.contains ("  ")) out = out.replace ("  ", " ");
        out = out.trimCharactersAtStart (" ._-").trimCharactersAtEnd (" ._-");
        if (textCase == 1) out = out.toUpperCase();
        if (textCase == 2) out = out.toLowerCase();
        if (textCase == 3)
        {
            juce::String words;
            bool first = true;
            for (int i = 0; i < out.length(); ++i)
            {
                const auto c = out[i];
                words += juce::String::charToString (first ? juce::CharacterFunctions::toUpperCase (c)
                                                           : juce::CharacterFunctions::toLowerCase (c));
                first = c == ' ' || c == '_' || c == '-';
            }
            out = words;
        }
        return separator == 0 ? out : out.replace (" ", sep());
    }
};

// Una opcion de "+ Nombre": como se llama y que escribe
struct Option { juce::String name, text; };

std::vector<Option> defaultOptions()
{
    return { { "Nombre", "{Nombre}" }, { "Carpeta", "{Carpeta}" }, { "Etiqueta", "{Etiqueta}" }, { "BPM", "{BPM}" },
             { "Nota", "{Nota}" }, { "Autor", "{Autor}" }, { "Tipo", "{Tipo}" } };
}

juce::String capitalised (const juce::String& s) { return s.substring (0, 1).toUpperCase() + s.substring (1); }

struct RenameCard : juce::Component
{
    std::vector<Sample> targets;   // en orden alfabetico
    juce::StringArray presets, history;
    std::vector<Option> options;
    NameFormat format;
    bool numbered = true, advanced = false, adding = false;
    int editingOption = -1, editingPreset = -1;
    std::function<void()> onStore, onClose;
    std::function<void (bool)> onTab;
    TabListener tabKeys;
    juce::TextEditor name, start, newName, newText, optionName, optionText, presetText, find, replace;
    Pill cancel { "Cancelar" }, accept { "Renombrar" }, save, plus { "+" }, addOption { "Agregar" }, stopAdding { "Cancelar" },
         optionPick, optionSave { "Guardar" }, optionRemove { "Quitar" },
         presetPick, presetSave { "Guardar" }, presetRemove { "Quitar" },
         casePick, sepPick, digitsPick;
    juce::OwnedArray<Pill> tokens, presetChips, historyChips;
    static constexpr int mainWidth = 520, sideWidth_ = 360, cardHeight = 538, numberY = 184, maxOptions = 20;

    RenameCard()
    {
        for (auto* e : { &name, &start, &newName, &newText, &optionName, &optionText, &presetText, &find, &replace })
        {
            e->setFont (font (13.0f));
            e->setJustification (juce::Justification::centredLeft);
            e->setIndents (10, 0);
        }
        name.setFont (font (14.0f));
        for (auto* e : { &name, &start }) { addAndMakeVisible (e); e->onTextChange = [this] { styleTokens(); repaint(); }; }
        tabKeys.go = [safe = juce::Component::SafePointer<juce::Component> (this)] (bool back)
        {
            auto* card = dynamic_cast<RenameCard*> (safe.getComponent());
            if (card == nullptr) return;
            // Se copia: renombrar destruye la ventana (y con ella la funcion que se esta ejecutando)
            const auto action = card->onTab;
            if (action) action (back);
        };
        name.addKeyListener (&tabKeys);
        start.addKeyListener (&tabKeys);
        start.setInputRestrictions (4, "0123456789");
        start.setText ("1", false);
        accept.look (accent, juce::Colours::transparentBlack, juce::Colour (0xff0c1f1a));
        accept.bold = true;
        save.setButtonText (tr8 ("Guardar este patr\xc3\xb3n"));
        save.textSize = 12.0f;
        save.onClick = [this]
        {
            const auto text = name.getText().trim();
            if (text.isEmpty()) return;
            presets.removeString (text);
            presets.insert (0, text);
            changed();
        };
        cancel.onClick = [this] { if (onClose) onClose(); };
        for (auto* b : { &cancel, &accept, &save }) addAndMakeVisible (b);

        plus.onClick = [this] { showAddMenu(); };
        addAndMakeVisible (plus);
        newName.setTextToShowWhenEmpty ("Nombre", muted);
        newText.setTextToShowWhenEmpty (tr8 ("Lo que escribe (ej: RP {Nota})"), muted);
        for (juce::Component* c : { (juce::Component*) &newName, (juce::Component*) &newText,
                                    (juce::Component*) &addOption, (juce::Component*) &stopAdding })
            addChildComponent (c);
        addOption.onClick = [this]
        {
            const auto n = capitalised (newName.getText().trim());
            const auto value = newText.getText().trim();
            if (n.isEmpty() || value.isEmpty()) return;
            options.push_back ({ n, value });
            adding = false;
            changed();
        };
        newName.onReturnKey = newText.onReturnKey = [this] { addOption.triggerClick(); };
        newName.onEscapeKey = newText.onEscapeKey = [this] { adding = false; changed(); };
        stopAdding.onClick = [this] { adding = false; changed(); };

        // ---- solo en Ajustes ----
        optionName.setTextToShowWhenEmpty ("Nombre del boton", muted);
        optionText.setTextToShowWhenEmpty ("Lo que escribe al pulsarlo", muted);
        presetText.setTextToShowWhenEmpty (tr8 ("El patr\xc3\xb3n, ej: {Carpeta} {Nota}"), muted);
        find.setTextToShowWhenEmpty ("Buscar texto", muted);
        replace.setTextToShowWhenEmpty ("Reemplazar por", muted);
        for (juce::Component* c : { (juce::Component*) &optionPick, (juce::Component*) &optionName, (juce::Component*) &optionText,
                                    (juce::Component*) &optionSave, (juce::Component*) &optionRemove, (juce::Component*) &presetPick,
                                    (juce::Component*) &presetText, (juce::Component*) &presetSave, (juce::Component*) &presetRemove,
                                    (juce::Component*) &casePick, (juce::Component*) &sepPick, (juce::Component*) &digitsPick,
                                    (juce::Component*) &find, (juce::Component*) &replace })
            addChildComponent (c);
        optionPick.onClick = [this]
        {
            juce::StringArray items { tr8 ("Nueva opci\xc3\xb3n") };
            for (auto& o : options) items.add (o.name);
            choose (optionPick, items, editingOption + 1, [this] (int i) { pickOption (i - 1); });
        };
        optionSave.onClick = [this]
        {
            const auto n = capitalised (optionName.getText().trim());
            const auto value = optionText.getText().trim();
            if (n.isEmpty() || value.isEmpty()) return;
            if (editingOption >= 0 && editingOption < (int) options.size()) options[(size_t) editingOption] = { n, value };
            else if ((int) options.size() < maxOptions) { options.push_back ({ n, value }); editingOption = (int) options.size() - 1; }
            pickOption (editingOption);
            changed();
        };
        optionRemove.onClick = [this]
        {
            if (editingOption < 0 || editingOption >= (int) options.size()) return;
            options.erase (options.begin() + editingOption);
            pickOption (-1);
            changed();
        };
        presetPick.onClick = [this]
        {
            juce::StringArray items { tr8 ("Nuevo patr\xc3\xb3n") };
            items.addArray (presets);
            choose (presetPick, items, editingPreset + 1, [this] (int i) { pickPreset (i - 1); });
        };
        presetSave.onClick = [this]
        {
            const auto value = presetText.getText().trim();
            if (value.isEmpty()) return;
            if (editingPreset >= 0 && editingPreset < presets.size()) presets.set (editingPreset, value);
            else { presets.insert (0, value); editingPreset = 0; }
            pickPreset (editingPreset);
            changed();
        };
        presetRemove.onClick = [this]
        {
            if (editingPreset < 0 || editingPreset >= presets.size()) return;
            presets.remove (editingPreset);
            pickPreset (-1);
            changed();
        };
        casePick.onClick = [this]
        {
            juce::StringArray items;
            for (int i = 0; i < 4; ++i) items.add (NameFormat::caseName (i));
            choose (casePick, items, format.textCase, [this] (int i) { format.textCase = i; changed(); });
        };
        sepPick.onClick = [this]
        {
            juce::StringArray items;
            for (int i = 0; i < 3; ++i) items.add (NameFormat::sepName (i));
            choose (sepPick, items, format.separator, [this] (int i) { format.separator = i; changed(); });
        };
        digitsPick.onClick = [this]
        {
            choose (digitsPick, { tr8 ("Autom\xc3\xa1tico"), "1", "01", "001", "0001" }, format.digits,
                    [this] (int i) { format.digits = i; changed(); });
        };
        find.onTextChange = [this] { format.find = find.getText(); if (onStore) onStore(); repaint(); };
        replace.onTextChange = [this] { format.replace = replace.getText(); if (onStore) onStore(); repaint(); };
    }

    void choose (juce::Component& at, const juce::StringArray& items, int current, std::function<void (int)> picked)
    {
        juce::PopupMenu m;
        m.setLookAndFeel (&getLookAndFeel());
        for (int i = 0; i < items.size(); ++i) m.addItem (i + 1, items[i], true, i == current);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (at).withStandardItemHeight (28),
                         [safe = juce::Component::SafePointer<juce::Component> (this), picked] (int result)
                         {
                             if (safe != nullptr && result > 0) picked (result - 1);
                         });
    }

    void pickOption (int i)
    {
        editingOption = i;
        const bool ok = i >= 0 && i < (int) options.size();
        optionName.setText (ok ? options[(size_t) i].name : juce::String(), false);
        optionText.setText (ok ? options[(size_t) i].text : juce::String(), false);
        rebuild();
    }

    void pickPreset (int i)
    {
        editingPreset = i;
        presetText.setText (i >= 0 && i < presets.size() ? presets[i] : juce::String(), false);
        rebuild();
    }

    // El boton "+": volver a poner las que se quitaron, o crear una propia
    void showAddMenu()
    {
        std::vector<Option> missing;
        for (auto& d : defaultOptions())
        {
            bool there = false;
            for (auto& o : options) there = there || o.name == d.name;
            if (! there) missing.push_back (d);
        }
        auto startAdding = [this, safe = juce::Component::SafePointer<juce::Component> (this)]
        {
            adding = true;
            newName.clear();
            newText.clear();
            rebuild();
            // El foco se pide cuando el menu ya se ha cerrado del todo
            for (int delay : { 20, 150, 350 })
                juce::Timer::callAfterDelay (delay, [safe]
                {
                    auto* card = dynamic_cast<RenameCard*> (safe.getComponent());
                    if (card != nullptr && card->adding && ! card->newName.hasKeyboardFocus (true) && ! card->newText.hasKeyboardFocus (true))
                        card->newName.grabKeyboardFocus();
                });
        };
        if (missing.empty()) { startAdding(); return; }
        juce::StringArray items;
        for (auto& o : missing) items.add ("+ " + o.name);
        items.add (tr8 ("Personalizado\xe2\x80\xa6"));
        choose (plus, items, -1, [this, missing, startAdding] (int i)
        {
            if (i < (int) missing.size()) { options.push_back (missing[(size_t) i]); changed(); }
            else startAdding();
        });
    }

    // Un clic pone lo de la opcion en el nombre; otro clic lo quita
    void toggle (const juce::String& value)
    {
        auto text = name.getText();
        const int at = text.indexOfIgnoreCase (value);
        if (at >= 0)
        {
            text = text.substring (0, at) + text.substring (at + value.length());
            while (text.contains ("  ")) text = text.replace ("  ", " ");
            text = text.trim();
        }
        else if (! text.isEmpty() && name.getHighlightedRegion().getLength() == text.length()) text = value;
        else
        {
            text = text.trimEnd();
            text = text.isEmpty() ? value : text + " " + value;
        }
        name.setText (text, false);
        name.moveCaretToEnd();
        name.grabKeyboardFocus();
        styleTokens();
        repaint();
    }

    void styleTokens()
    {
        for (int i = 0; i < tokens.size() && i < (int) options.size(); ++i)
        {
            const bool on = name.getText().containsIgnoreCase (options[(size_t) i].text);
            tokens[i]->look (on ? juce::Colour (0xff173a33) : panel, on ? accent : edge, fg);
        }
    }

    void changed()
    {
        if (onStore) onStore();
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<juce::Component> (this)]
        {
            if (auto* card = dynamic_cast<RenameCard*> (safe.getComponent())) card->rebuild();
        });
    }

    void rebuild()
    {
        tokens.clear();
        int x = 20, y = 100;
        auto place = [this, &x, &y] (juce::Component& c, int w)
        {
            if (x + w > mainWidth - 20) { x = 20; y += 28; }
            c.setBounds (x, y, w, 24);
            c.setVisible (! adding && y <= 156);
            x += w + 5;
        };
        for (auto& option : options)
        {
            auto* b = tokens.add (new Pill ("+ " + option.name));
            b->textSize = 12.0f;
            addChildComponent (b);
            place (*b, juce::jmin (200, b->idealWidth (5)));
            b->onClick = [this, b, value = option.text, label = option.name]
            {
                if (b->rightClick)
                {
                    // clic derecho: aparece la X (ensancha el boton)
                    const bool show = ! b->closable;
                    for (auto* other : tokens) other->closable = false;
                    b->closable = show;
                    layoutTokens();
                    return;
                }
                if (b->onClose())
                {
                    for (size_t i = 0; i < options.size(); ++i)
                        if (options[i].name == label) { options.erase (options.begin() + (int) i); break; }
                    changed();
                    return;
                }
                toggle (value);
            };
        }
        place (plus, 30);
        if ((int) options.size() >= maxOptions) plus.setVisible (false);
        newName.setVisible (adding);
        newText.setVisible (adding);
        addOption.setVisible (adding);
        stopAdding.setVisible (adding);
        styleTokens();

        auto fill = [this] (juce::OwnedArray<Pill>& chips, juce::StringArray& list, int top)
        {
            chips.clear();
            int cx = 20, row = 0;
            for (auto& text : list)
            {
                auto* b = new Pill (text);
                b->textSize = 12.0f;
                b->closable = true;
                const int w = juce::jmin (mainWidth - 40, b->idealWidth (10));
                if (cx + w > mainWidth - 20) { cx = 20; ++row; }
                if (row > 1) { delete b; break; }
                chips.add (b);
                addAndMakeVisible (b);
                b->setBounds (cx, top + row * 30, w, 26);
                cx += w + 8;
                b->onClick = [this, b, &list, text]
                {
                    if (b->onClose()) { list.removeString (text); changed(); return; }
                    name.setText (name.getText() == text ? juce::String() : text, true);
                    name.grabKeyboardFocus();
                };
            }
        };
        fill (presetChips, presets, 240);
        fill (historyChips, history, 326);

        optionPick.setButtonText (editingOption >= 0 && editingOption < (int) options.size() ? options[(size_t) editingOption].name
                                                                                             : tr8 ("Nueva opci\xc3\xb3n"));
        presetPick.setButtonText (editingPreset >= 0 && editingPreset < presets.size() ? presets[editingPreset]
                                                                                        : tr8 ("Nuevo patr\xc3\xb3n"));
        casePick.setButtonText (NameFormat::caseName (format.textCase));
        sepPick.setButtonText (NameFormat::sepName (format.separator));
        const juce::StringArray digitNames { tr8 ("Cifras: auto"), "Cifras: 1", "Cifras: 01", "Cifras: 001", "Cifras: 0001" };
        digitsPick.setButtonText (digitNames[juce::jlimit (0, 4, format.digits)]);
        repaint();
    }

    void layoutTokens()
    {
        int x = 20, y = 100;
        auto place = [&x, &y] (juce::Component& c, int w)
        {
            if (x + w > mainWidth - 20) { x = 20; y += 28; }
            c.setBounds (x, y, w, 24);
            c.setVisible (y <= 156);
            x += w + 5;
        };
        for (auto* b : tokens) { place (*b, juce::jmin (200, b->idealWidth (b->closable ? 10 : 5))); b->repaint(); }
        place (plus, 30);
    }

    juce::String expand (const Sample& s) const
    {
        auto out = name.getText().trim();
        const std::pair<const char*, juce::String> values[] = {
            { "{nombre}", s.file.getFileNameWithoutExtension() }, { "{carpeta}", s.file.getParentDirectory().getFileName() },
            { "{etiqueta}", s.tag }, { "{bpm}", s.bpm }, { "{nota}", s.key }, { "{autor}", s.author }, { "{tipo}", s.type } };
        for (auto& v : values) out = out.replace (v.first, v.second, true);
        return format.apply (out);
    }

    // Los archivos se numeran en orden alfabetico, saltando numeros que ya existan en la carpeta
    std::vector<Library::FileMove> moves() const
    {
        std::vector<Library::FileMove> result;
        juce::StringArray own, taken;
        for (auto& s : targets) own.add (s.file.getFullPathName());
        int number = juce::jmax (0, start.getText().getIntValue());
        const int digits = format.digits > 0 ? format.digits : number + (int) targets.size() > 100 ? 3 : 2;
        for (auto& s : targets)
        {
            const auto base = expand (s);
            if (base.isEmpty()) continue;
            const auto ext = s.file.getFileExtension();
            auto to = s.file.getSiblingFile (base + ext);
            if (numbered)
            {
                do to = s.file.getSiblingFile (base + format.sep() + juce::String (number++).paddedLeft ('0', digits) + ext);
                while (taken.contains (to.getFullPathName(), true) || (to.exists() && ! own.contains (to.getFullPathName(), true)));
            }
            else
            {
                for (int n = 2; taken.contains (to.getFullPathName(), true) || (to.exists() && ! own.contains (to.getFullPathName(), true)); ++n)
                    to = s.file.getSiblingFile (base + " (" + juce::String (n) + ")" + ext);
            }
            taken.add (to.getFullPathName());
            if (to.getFullPathName() != s.file.getFullPathName()) result.push_back ({ s.file, to });
        }
        return result;
    }

    void resized() override
    {
        name.setBounds (20, 50, mainWidth - 40, 40);
        newName.setBounds (20, 100, 130, 28);
        newText.setBounds (158, 100, 190, 28);
        addOption.setBounds (356, 100, 78, 28);
        stopAdding.setBounds (440, 100, 60, 28);
        stopAdding.textSize = 11.0f;
        start.setBounds (mainWidth - 20 - 70, numberY - 4, 70, 30);
        save.setBounds (mainWidth - 20 - 150, 210, 150, 26);
        accept.setBounds (mainWidth - 20 - 112, getHeight() - 50, 112, 38);
        cancel.setBounds (accept.getX() - 8 - 96, accept.getY(), 96, 38);
        accept.setVisible (! targets.empty());
        cancel.setButtonText (targets.empty() ? "Cerrar" : "Cancelar");

        const int x = mainWidth + 16, w = sideWidth_ - 32, half = (w - 8) / 2;
        optionPick.setBounds (x, 50, w, 28);
        optionName.setBounds (x, 84, w, 28);
        optionText.setBounds (x, 118, w, 28);
        optionSave.setBounds (x, 152, half, 28);
        optionRemove.setBounds (x + half + 8, 152, half, 28);
        presetPick.setBounds (x, 220, w, 28);
        presetText.setBounds (x, 254, w, 28);
        presetSave.setBounds (x, 288, half, 28);
        presetRemove.setBounds (x + half + 8, 288, half, 28);
        casePick.setBounds (x, 356, w, 28);
        sepPick.setBounds (x, 390, half, 28);
        digitsPick.setBounds (x + half + 8, 390, half, 28);
        find.setBounds (x, 424, w, 28);
        replace.setBounds (x, 458, w, 28);
        find.setText (format.find, false);
        replace.setText (format.replace, false);
        for (juce::Component* c : { (juce::Component*) &optionPick, (juce::Component*) &optionName, (juce::Component*) &optionText,
                                    (juce::Component*) &optionSave, (juce::Component*) &optionRemove, (juce::Component*) &presetPick,
                                    (juce::Component*) &presetText, (juce::Component*) &presetSave, (juce::Component*) &presetRemove,
                                    (juce::Component*) &casePick, (juce::Component*) &sepPick, (juce::Component*) &digitsPick,
                                    (juce::Component*) &find, (juce::Component*) &replace })
            c->setVisible (advanced);
        rebuild();
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (e.x >= 20 && e.x < 340 && e.y >= numberY && e.y < numberY + 22)
        {
            numbered = ! numbered;
            if (onStore) onStore();
            repaint();
        }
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
        const int count = (int) targets.size();
        g.drawText (count == 0 ? juce::String ("Renombrado")
                               : "Renombrar " + juce::String (count) + (count == 1 ? " sonido" : " sonidos"),
                    20, 16, mainWidth - 40, 24, juce::Justification::centredLeft);
        drawCheckbox (g, { 20.0f, (float) numberY, 22.0f, 22.0f }, numbered);
        g.setFont (font (13.0f));
        g.setColour (fg);
        g.drawText ("Numerar 01, 02, 03...", 50, numberY, 260, 22, juce::Justification::centredLeft);
        g.drawText ("Desde", mainWidth - 160, numberY, 62, 22, juce::Justification::centredRight);
        g.setColour (muted);
        g.drawText ("Mis patrones", 20, 212, 200, 20, juce::Justification::centredLeft);
        g.drawText ("Usados antes", 20, 302, 200, 20, juce::Justification::centredLeft);
        g.setFont (font (12.0f));
        if (adding) g.drawText ("Nombre del boton y lo que escribe al pulsarlo.", 20, 134, mainWidth - 40, 20, juce::Justification::centredLeft);
        if (presetChips.isEmpty()) g.drawText (tr8 ("Escribe un nombre arriba y pulsa \"Guardar este patr\xc3\xb3n\""), 20, 242, mainWidth - 40, 22, juce::Justification::centredLeft);
        if (historyChips.isEmpty()) g.drawText (tr8 ("Aqu\xc3\xad aparecer\xc3\xa1n los nombres que uses"), 20, 328, mainWidth - 40, 22, juce::Justification::centredLeft);
        g.setColour (line);
        g.fillRect (20, 396, mainWidth - 40, 1);
        g.setFont (font (13.0f));
        g.setColour (muted);
        const auto list = moves();
        juce::String preview;
        if (count == 0) preview = "Selecciona sonidos en la lista para renombrarlos.";
        else if (! list.empty())
        {
            preview = tr8 ("Quedar\xc3\xa1: ") + list.front().to.getFileName();
            if (list.size() > 1) preview << ",  " << list[1].to.getFileName() << tr8 ("\xe2\x80\xa6");
        }
        g.drawText (preview, 20, 404, mainWidth - 40, 20, juce::Justification::centredLeft);
        g.drawText ("Cambia los archivos originales. Ctrl+Z deshace, TAB pasa al siguiente.", 20, 424, mainWidth - 40, 20,
                    juce::Justification::centredLeft);
        juce::StringArray active;
        if (format.textCase > 0) active.add (NameFormat::caseName (format.textCase));
        if (format.separator > 0) active.add (NameFormat::sepName (format.separator));
        if (format.find.isNotEmpty()) active.add ("cambia \"" + format.find + "\"");
        if (! active.isEmpty())
            g.drawText ("Formato activo: " + active.joinIntoString (", "), 20, 446, mainWidth - 40, 20, juce::Justification::centredLeft);
        if (! advanced) return;
        g.setColour (line);
        g.fillRect (mainWidth, 16, 1, getHeight() - 32);
        g.setFont (font (13.0f, true));
        g.setColour (fg);
        g.drawText ("Personalizar opciones", mainWidth + 16, 16, 300, 24, juce::Justification::centredLeft);
        g.drawText ("Personalizar mis patrones", mainWidth + 16, 188, 300, 24, juce::Justification::centredLeft);
        g.drawText ("Formato del nombre", mainWidth + 16, 326, 300, 24, juce::Justification::centredLeft);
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
    PlayButton() : juce::Button ("Reproducir")
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setWantsKeyboardFocus (false);
        setMouseClickGrabsKeyboardFocus (false);
    }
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
    bool visible[numFields] = { true, true, true, true, true, true, true };
    std::function<void (juce::String, juce::String, juce::StringArray)> onEdit;
    std::function<juce::StringArray()> getTargets;
    juce::Image shown;
    std::unique_ptr<juce::FileChooser> chooser;
    EditCell cells[numFields];

    MetaPanel()
    {
        for (int i = 0; i < numFields; ++i)
        {
            cells[i].setFont (i == 0 ? font (15.0f, true) : font (13.0f));
            cells[i].chooses = i == typeField;
            cells[i].getTargets = [this] { return getTargets ? getTargets() : juce::StringArray(); };
            cells[i].onCommit = [this, i] (juce::String v) { if (has && onEdit) onEdit (fieldKeys[i], v, cells[i].targets); };
            addChildComponent (cells[i]);
        }
    }
    void set (const Sample* s)
    {
        const auto before = sample.file;
        has = s != nullptr;
        sample = has ? *s : Sample();
        shown = sample.image.isNotEmpty() ? juce::ImageFileFormat::loadFrom (juce::File (sample.image)) : sample.art;
        for (int i = 0; i < numFields; ++i)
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
        for (int i : { 1, 2, 3, 4, -2, 5, 6 })
            if (i < 0 || visible[i]) { fn (i, y); y += 26; }
        return y;
    }
    void resized() override
    {
        for (int i = 0; i < numFields; ++i) cells[i].setVisible (visible[i]);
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
            g.drawText (i == -2 ? "Formato" : fieldTitles[i], 16, y, 90, 22, juce::Justification::centredLeft);
            if (i >= 0 || ! has) return;
            g.setColour (fg);
            const juce::String value = sample.format + ", " + juce::String (sample.rate / 1000.0, 1) + " kHz";
            g.drawText (value, 114, y, getWidth() - 130, 22, juce::Justification::centredLeft);
        });
        g.setColour (muted);
        g.drawText ("Doble clic en un dato para editarlo", 16, end + 6, getWidth() - 32, 22, juce::Justification::centredLeft);
    }
    void setImage (const juce::File& f) { if (has && f.existsAsFile() && onEdit) onEdit ("image", f.getFullPathName(), getTargets ? getTargets() : juce::StringArray()); }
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
        info << s.type;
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
        info << reference.type;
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
        // Las columnas guardadas por la version anterior no tenian "Tipo"
        const int old = (int) proc.library.getSetting ("visible", 63);
        const int mask = (int) proc.library.getSetting ("columns", (old & 15) | 16 | ((old & 48) << 1));
        for (int i = 0; i < numFields; ++i) columnBar.visible[i] = meta.visible[i] = (mask & (1 << i)) != 0;

        addAndMakeVisible (title);
        title.onClick = [this] { if (title.rightClick) showSettings(); };
        loadShortcuts();

        search.setFont (font (13.3f));
        search.setJustification (juce::Justification::centredLeft);
        search.setIndents (14, 0);
        search.setTextToShowWhenEmpty ("Buscar por nombre, autor o etiqueta", juce::Colour (0xff767c8b));
        search.onTextChange = [this] { refresh(); };
        addAndMakeVisible (search);

        search.onReturnKey = [this] { rememberSearch (true); };
        search.onFocusLost = [this] { rememberSearch (false); };

        for (auto* b : { &bpmButton, &keyButton, &loopButton, &shotButton, &favButton, &addButton, &similarButton })
            addAndMakeVisible (b);
        bpmButton.onClick = [this] { showFilterMenu (false); };
        keyButton.onClick = [this] { showFilterMenu (true); };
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

        meta.getTargets = [this] { return targetsFor (selected); };
        for (int i = 0; i < numFields; ++i)
        {
            meta.cells[i].onTab = [this, i] (bool back)
            {
                const auto& from = meta.cells[i].targets;
                tabFrom (from.isEmpty() ? juce::StringArray (selected) : from, i, true, false, back);
            };
            meta.cells[i].onMenuShown = [this, i] { hookMenu (targetsFor (selected), i, true); };
        }
        meta.onEdit = [this] (juce::String field, juce::String value, juce::StringArray targets)
        {
            setFieldLater (targets.isEmpty() ? juce::StringArray (selected) : targets, field, value);
        };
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
        juce::PopupMenu::dismissAllActiveMenus();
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
        // Las ventanas donde se escribe no se cierran si la lista se actualiza
        if (renameCard == nullptr && shortcutCard == nullptr && promptCard == nullptr)
        {
            overlay.reset();
            settingsCard.reset();
            columnCard.reset();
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
        // "Similares" debajo de las casillas Carpetas y Metadatos, alineado con ellas
        similarButton.setBounds (foldersButton.getX(), 64, metaButton.getRight() - foldersButton.getX(), 30);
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
            if (overlay->card != nullptr && (renameCard != nullptr || shortcutCard != nullptr || promptCard != nullptr))
                overlay->card->setCentrePosition (getLocalBounds().getCentre());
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
        lastColoured.clear();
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
        if (auto* cell = dynamic_cast<EditCell*> (e.eventComponent))
            if (table.getNumSelectedRows() > 1 && ! e.mods.isPopupMenu() && ! e.mods.isCommandDown() && ! e.mods.isShiftDown())
            {
                if (! cell->chooses) cell->openEditor();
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
        proc.release();
        int failed = 0;
        const auto result = proc.library.moveFiles (moves, renaming, failed);
        marked = result;
        if (! result.isEmpty()) selected = result[0];
        reload();
        warn (failed);
    }

    void showFileMenu (const juce::File& file, bool fromList, juce::Rectangle<int> anchor = {})
    {
        if (! file.existsAsFile()) return;
        juce::PopupMenu m;
        m.setLookAndFeel (&theme);
        auto paths = fromList ? selectedPaths() : juce::StringArray();
        if (paths.isEmpty()) paths.add (file.getFullPathName());
        const juce::Component::SafePointer<Editor> safe (this);
        juce::PopupMenu::Item open (tr8 ("Abrir ubicaci\xc3\xb3n en Windows"));
        open.shortcutKeyDescription = shortcutText ("open");
        m.addItem (open.setAction ([safe, paths] { if (safe != nullptr) safe->reveal (paths); }));
        juce::PopupMenu::Item rename (paths.size() > 1 ? "Renombrar " + juce::String (paths.size()) + " sonidos..." : juce::String ("Renombrar..."));
        rename.shortcutKeyDescription = shortcutText ("rename");
        m.addItem (rename.setAction ([safe, paths] { if (safe != nullptr) safe->showRename (paths); }));
        m.addSeparator();
        auto colours = std::make_unique<ColourRow>();
        colours->onPick = [safe, paths] (juce::String value)
        {
            if (safe == nullptr) return;
            safe->lastColoured = paths;
            safe->setFieldLater (paths, "color", value);
        };
        m.addCustomItem (1000, std::move (colours));
        m.addSeparator();
        m.addItem (juce::PopupMenu::Item ("Deshacer    Ctrl+Z").setEnabled (proc.library.canUndo())
                       .setAction ([safe] { if (safe != nullptr) safe->stepHistory (false); }));
        auto options = juce::PopupMenu::Options().withStandardItemHeight (32);
        // Abierto con TAB: junto al sonido, no donde haya quedado el raton
        if (! anchor.isEmpty()) options = options.withTargetScreenArea (anchor);
        m.showMenuAsync (options);
        if (fromList) hookMenu (paths, colourEdit, false);
    }

    // ---------- TAB ----------
    static constexpr int colourEdit = -1, renameEdit = -2;

    // Todos los sonidos en el orden en que se ven, contando los que estan dentro de un pack cerrado
    juce::String neighbour (const juce::StringArray& from, bool back) const
    {
        juce::StringArray order;
        for (int i = 0; i < (int) rows.size(); ++i) order.addArray (rowPaths (i));
        int first = order.size(), last = -1;
        for (auto& p : from)
        {
            const int i = order.indexOf (p);
            if (i >= 0) { first = juce::jmin (first, i); last = juce::jmax (last, i); }
        }
        if (last < 0) return {};
        const int next = back ? first - 1 : last + 1;
        return next >= 0 && next < order.size() ? order[next] : juce::String();
    }

    int goTo (const juce::String& path)
    {
        auto find = [this, &path]
        {
            for (int i = 0; i < (int) rows.size(); ++i)
                if (rows[(size_t) i].s.file.getFullPathName() == path) return i;
            return -1;
        };
        int row = find();
        if (row < 0)
            for (auto& r : rows)
                if (r.pack && r.members.contains (path))
                {
                    openPacks.add (r.packKey);
                    refresh();
                    row = find();
                    break;
                }
        if (row < 0) return row;
        marked = juce::StringArray (path);
        table.selectRow (row);
        show (rows[(size_t) row].s);
        table.scrollToEnsureRowIsOnscreen (row);
        table.updateContent();
        return row;
    }

    void editLater (const juce::String& path, int what, bool inMeta, bool asMenu)
    {
        juce::Timer::callAfterDelay (150, [safe = juce::Component::SafePointer<Editor> (this), path, what, inMeta, asMenu]
        {
            if (safe == nullptr) return;
            safe->reload();
            const int row = safe->goTo (path);
            if (row < 0) return;
            if (what == colourEdit) { safe->lastColoured = juce::StringArray (path); safe->showFileMenu (juce::File (path), true,
                                     safe->table.localAreaToGlobal (safe->table.getRowPosition (row, true).withTrimmedLeft (70).withWidth (200)));
                return; }
            if (what == renameEdit) { safe->showRename (juce::StringArray (path)); return; }
            auto* view = dynamic_cast<RowView*> (safe->table.getComponentForRowNumber (row));
            if (! inMeta && view == nullptr) return;
            auto& cell = inMeta ? safe->meta.cells[what] : view->cells[what];
            if (asMenu) cell.showChoices(); else cell.openEditor();
        });
    }

    void tabFrom (const juce::StringArray& from, int what, bool inMeta, bool asMenu, bool back)
    {
        const auto next = neighbour (from, back);
        juce::PopupMenu::dismissAllActiveMenus();
        if (next.isNotEmpty()) editLater (next, what, inMeta, asMenu);
    }

    // Con un menu abierto (color o Tipo), TAB lo pasa al sonido siguiente
    void hookMenu (const juce::StringArray& from, int what, bool inMeta)
    {
        menuKeys.go = [safe = juce::Component::SafePointer<Editor> (this), from, what, inMeta] (bool back)
        {
            if (safe != nullptr) safe->tabFrom (from, what, inMeta, what == typeField, back);
        };
        if (auto* menu = juce::Component::getCurrentlyModalComponent()) menu->addKeyListener (&menuKeys);
    }

    void stepHistory (bool forward)
    {
        closeMenus();
        proc.stop();
        proc.release();
        int failed = 0;
        const bool done = forward ? proc.library.redo (failed) : proc.library.undo (failed);
        if (! done) return;
        reload();
        warn (failed);
    }

    void warn (int failed)
    {
        if (failed > 0)
            juce::NativeMessageBox::showAsync (juce::MessageBoxOptions()
                .withIconType (juce::MessageBoxIconType::WarningIcon)
                .withTitle ("Sample Manager")
                .withMessage ("No se pudieron cambiar " + juce::String (failed)
                              + tr8 (" archivos. Puede que est\xc3\xa9n abiertos en otro programa."))
                .withButton ("OK")
                .withAssociatedComponent (this), nullptr);
    }

    // Nombre propuesto: lo que tienen en comun los nombres originales
    static juce::String commonName (const juce::StringArray& paths)
    {
        const juce::File first (paths[0]);
        auto base = first.getFileNameWithoutExtension();
        if (paths.size() == 1) return base;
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

    juce::StringArray stored (const char* name) const
    {
        juce::StringArray result;
        if (auto* a = proc.library.getSetting (name, {}).getArray())
            for (auto& v : *a) result.add (v.toString());
        return result;
    }

    static juce::var toVar (const juce::StringArray& list)
    {
        juce::Array<juce::var> values;
        for (auto& v : list) values.add (v);
        return values;
    }

    std::vector<Option> storedOptions() const
    {
        if (proc.library.getSetting ("renameOptions", {}).getArray() == nullptr) return defaultOptions();
        std::vector<Option> result;
        for (auto& line : stored ("renameOptions"))
            result.push_back ({ line.upToFirstOccurrenceOf ("\t", false, false), line.fromFirstOccurrenceOf ("\t", false, false) });
        return result;
    }

    void dropCards()
    {
        overlay.reset();
        settingsCard.reset();
        columnCard.reset();
        renameCard.reset();
        shortcutCard.reset();
        promptCard.reset();
    }

    void showRename (const juce::StringArray& paths, bool advanced = false)
    {
        dropCards();
        renameCard = std::make_unique<RenameCard>();
        for (auto& s : all)
            if (paths.contains (s.file.getFullPathName())) renameCard->targets.push_back (s);
        std::stable_sort (renameCard->targets.begin(), renameCard->targets.end(), [] (const Sample& a, const Sample& b)
                          { return a.file.getFileName().compareNatural (b.file.getFileName()) < 0; });
        const bool several = paths.size() != 1;
        renameCard->advanced = advanced;
        renameCard->numbered = several && (bool) proc.library.getSetting ("renameNumber", true);
        renameCard->presets = stored ("renamePresets");
        renameCard->history = stored ("renameHistory");
        renameCard->options = storedOptions();
        renameCard->format.textCase = (int) proc.library.getSetting ("renameCase", 0);
        renameCard->format.separator = (int) proc.library.getSetting ("renameSeparator", 0);
        renameCard->format.digits = (int) proc.library.getSetting ("renameDigits", 0);
        renameCard->format.find = proc.library.getSetting ("renameFind", "").toString();
        renameCard->format.replace = proc.library.getSetting ("renameReplace", "").toString();
        renameCard->name.setText (paths.isEmpty() ? juce::String() : commonName (paths), false);
        renameCard->onStore = [this, several]
        {
            auto& card = *renameCard;
            juce::StringArray options;
            for (auto& o : card.options) options.add (o.name + "\t" + o.text);
            proc.library.setSetting ("renameOptions", toVar (options));
            proc.library.setSetting ("renamePresets", toVar (card.presets));
            proc.library.setSetting ("renameHistory", toVar (card.history));
            proc.library.setSetting ("renameCase", card.format.textCase);
            proc.library.setSetting ("renameSeparator", card.format.separator);
            proc.library.setSetting ("renameDigits", card.format.digits);
            proc.library.setSetting ("renameFind", card.format.find);
            proc.library.setSetting ("renameReplace", card.format.replace);
            if (several) proc.library.setSetting ("renameNumber", card.numbered);
        };
        renameCard->setSize (RenameCard::mainWidth + (advanced ? RenameCard::sideWidth_ : 0), RenameCard::cardHeight);
        renameCard->setCentrePosition (getLocalBounds().getCentre());
        const juce::Component::SafePointer<Editor> safe (this);
        const auto accept = [safe]
        {
            juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->renameAll(); });
        };
        renameCard->onTab = [safe] (bool back)
        {
            if (safe == nullptr || safe->renameCard == nullptr) return;
            juce::StringArray from;
            for (auto& s : safe->renameCard->targets) from.add (s.file.getFullPathName());
            const auto next = safe->neighbour (from, back);
            safe->renameAll();
            if (next.isNotEmpty() && safe->renameCard == nullptr)
                safe->editLater (next, renameEdit, false, false);
        };
        renameCard->accept.onClick = accept;
        renameCard->name.onReturnKey = accept;
        renameCard->onClose = [this] { closeMenus(); };
        renameCard->name.onEscapeKey = [this] { closeMenus(); };
        openOverlay (*renameCard);
        // El foco se pide cuando el menu ya se ha cerrado del todo
        for (int delay : { 120, 350, 700 })
            juce::Timer::callAfterDelay (delay, [safe]
            {
                if (safe == nullptr || safe->renameCard == nullptr || safe->renameCard->hasKeyboardFocus (true)) return;
                safe->renameCard->name.grabKeyboardFocus();
                safe->renameCard->name.selectAll();
            });
    }

    void renameAll()
    {
        if (renameCard == nullptr || renameCard->targets.empty()) return;
        const auto pattern = renameCard->name.getText().trim();
        const auto moves = renameCard->moves();
        if (pattern.isEmpty()) return;
        if (! moves.empty())
        {
            renameCard->history.removeString (pattern);
            renameCard->history.insert (0, pattern);
            renameCard->history.removeRange (12, renameCard->history.size());
            renameCard->onStore();
        }
        overlay.reset();
        renameCard.reset();
        if (! moves.empty()) applyMoves (moves, true);
        table.grabKeyboardFocus();
    }

    void audition (const juce::String& path)
    {
        playingPath = path;
        proc.play (juce::File (path));
    }

    void loadShortcuts()
    {
        const auto saved = proc.library.getSetting ("shortcuts", {});
        for (int i = 0; i < numActions; ++i)
        {
            shortcuts[i] = { actions[i].code, actions[i].mods };
            const juce::Identifier id (actions[i].id);
            if (saved.hasProperty (id))
            {
                const auto text = saved[id].toString();
                shortcuts[i] = { text.fromFirstOccurrenceOf (":", false, false).getIntValue(), text.getIntValue() };
            }
        }
    }

    juce::String shortcutText (const char* id) const
    {
        for (int i = 0; i < numActions; ++i)
            if (juce::String (actions[i].id) == id) return shortcuts[i].text();
        return {};
    }

    // A que sonidos afecta un atajo
    juce::StringArray current() const
    {
        if (similarTo.isNotEmpty())
        {
            if (similarIndex >= 0 && similarIndex < similarPage.cards.size())
                return juce::StringArray (similarPage.cards[similarIndex]->s.file.getFullPathName());
            return juce::StringArray (similarTo);
        }
        auto paths = selectedPaths();
        if (paths.isEmpty() && selected.isNotEmpty()) paths.add (selected);
        return paths;
    }

    // Abre la carpeta original de cada sonido (una ventana por carpeta)
    void reveal (const juce::StringArray& paths)
    {
        juce::StringArray opened;
        for (auto& p : paths)
        {
            const juce::File file (p);
            const auto folder = file.getParentDirectory().getFullPathName();
            if (opened.contains (folder) || opened.size() >= 5) continue;
            opened.add (folder);
            file.revealToUser();
        }
    }

    void run (const juce::String& id)
    {
        if (id == "open") reveal (current());
        else if (id == "rename") { const auto paths = current(); if (! paths.isEmpty()) showRename (paths); }
        else if (id == "meta") metaButton.setToggleState (! showMeta, juce::sendNotificationSync);
        else if (id == "folders") foldersButton.setToggleState (! showFolders, juce::sendNotificationSync);
        else if (id == "similar")
        {
            if (similarTo.isEmpty()) openSimilar();
            else { similarTo.clear(); refresh(); resized(); table.grabKeyboardFocus(); }
        }
        else if (id == "favourite")
        {
            const auto paths = current();
            bool every = true;
            for (auto& s : all)
                if (paths.contains (s.file.getFullPathName())) every = every && s.favorite;
            if (! paths.isEmpty()) setFieldLater (paths, "favorite", ! every);
        }
        else if (id == "onlyfav") favButton.triggerClick();
        else if (id == "loop") loopButton.triggerClick();
        else if (id == "shot") shotButton.triggerClick();
        else if (id == "play") { if (proc.transport.isPlaying()) proc.stop(); else if (selected.isNotEmpty()) audition (selected); }
        else if (id == "search") search.grabKeyboardFocus();
        else if (id == "clear")
        {
            search.setText ({}, false);
            chipFilter.clear(); keyFilter.clear(); bpmFilter.clear();
            onlyLoop = onlyShot = onlyFav = false;
            refresh();
            resized();
        }
        else if (id == "add") chooseFolder();
        else if (id == "write") confirmWrite();
        else if (id == "settings") showSettings();
        else if (id == "undo") stepHistory (false);
        else if (id == "redo") stepHistory (true);
    }

    bool keyPressed (const juce::KeyPress& key) override
    {
        const bool up = key == juce::KeyPress::upKey, down = key == juce::KeyPress::downKey;
        // Recien cambiado un color: TAB abre los colores del siguiente
        if (key.getKeyCode() == juce::KeyPress::tabKey && similarTo.isEmpty() && ! lastColoured.isEmpty())
        {
            tabFrom (lastColoured, colourEdit, false, false, key.getModifiers().isShiftDown());
            return true;
        }
        if (overlay != nullptr)
        {
            if (key != juce::KeyPress::escapeKey) return false;
            closeMenus();
            return true;
        }
        const auto pressed = Shortcut::of (key);
        for (int i = 0; i < numActions; ++i)
            if (shortcuts[i].code != 0 && shortcuts[i] == pressed) { run (actions[i].id); return true; }
        if (pressed == Shortcut { 'Z', juce::ModifierKeys::commandModifier | juce::ModifierKeys::shiftModifier })
        {
            stepHistory (true);
            return true;
        }
        if (similarTo.isNotEmpty())
        {
            int step = up ? -2 : down ? 2 : key == juce::KeyPress::leftKey ? -1 : key == juce::KeyPress::rightKey ? 1 : 0;
            auto& cards = similarPage.cards;
            if (step == 0 || cards.isEmpty()) return false;
            chooseSimilar (similarIndex < 0 ? 0 : juce::jlimit (0, cards.size() - 1, similarIndex + step));
            return true;
        }
        if ((! up && ! down) || rows.empty()) return false;
        const int row = table.getSelectedRow();
        table.selectRow (juce::jlimit (0, (int) rows.size() - 1, row < 0 ? 0 : row + (up ? -1 : 1)));
        table.grabKeyboardFocus();
        return true;
    }

    void showShortcuts()
    {
        dropCards();
        shortcutCard = std::make_unique<ShortcutCard>();
        for (int i = 0; i < numActions; ++i) shortcutCard->keys[i] = shortcuts[i];
        shortcutCard->onStore = [this]
        {
            auto* object = new juce::DynamicObject();
            for (int i = 0; i < numActions; ++i)
            {
                shortcuts[i] = shortcutCard->keys[i];
                object->setProperty (actions[i].id, juce::String (shortcuts[i].mods) + ":" + juce::String (shortcuts[i].code));
            }
            proc.library.setSetting ("shortcuts", juce::var (object));
        };
        shortcutCard->onClose = [this] { closeMenus(); };
        shortcutCard->setSize (440, 50 + numActions * 27 + 62);
        shortcutCard->setCentrePosition (getLocalBounds().getCentre());
        openOverlay (*shortcutCard);
        shortcutCard->grabKeyboardFocus();
    }

    // Escribe en los archivos todo lo que se ve (seleccionados, o todos)
    void confirmWrite()
    {
        closeMenus();
        juce::StringArray paths;
        if (table.getNumSelectedRows() > 1) paths = selectedPaths();
        else for (auto& s : all) paths.add (s.file.getFullPathName());
        if (paths.isEmpty()) return;
        juce::AlertWindow::showAsync (juce::MessageBoxOptions()
            .withIconType (juce::MessageBoxIconType::QuestionIcon)
            .withTitle ("Sample Manager")
            .withMessage (tr8 ("Se escribir\xc3\xa1n Nombre, Autor, BPM, Nota, Tipo, Comentario, Etiqueta y color en ")
                          + juce::String (paths.size()) + (paths.size() == 1 ? " archivo" : " archivos")
                          + tr8 (" (MP3, WAV y AIFF). Se puede deshacer con Ctrl+Z mientras no cierres el programa. \xc2\xbf""Continuar?"))
            .withButton ("Escribir")
            .withButton ("Cancelar")
            .withAssociatedComponent (this),
            [safe = juce::Component::SafePointer<Editor> (this), paths] (int result)
            {
                if (safe == nullptr || result != 1) return;
                safe->proc.release();
                safe->warnTags (safe->proc.library.writeAll (paths));
                safe->table.grabKeyboardFocus();
            });
    }

    void warnTags (int failed)
    {
        if (failed > 0)
            juce::NativeMessageBox::showAsync (juce::MessageBoxOptions()
                .withIconType (juce::MessageBoxIconType::WarningIcon)
                .withTitle ("Sample Manager")
                .withMessage ("No se pudieron escribir los metadatos en " + juce::String (failed)
                              + tr8 (" archivos (pueden estar abiertos en otro programa o ser de solo lectura). Los datos quedan guardados en Sample Manager."))
                .withButton ("OK")
                .withAssociatedComponent (this), nullptr);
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

        for (int i = 0; i < numFields; ++i)
        {
            auto& cell = view->cells[i];
            if (cell.file != item.s.file && cell.isBeingEdited()) cell.hideEditor (true);
            view->visible[i] = columnBar.visible[i];
            cell.file = item.s.file;
            cell.onTab = [safe, path, i, c = &cell] (bool back)
            {
                if (safe != nullptr) safe->tabFrom (c->targets.isEmpty() ? juce::StringArray (path) : c->targets, i, false, false, back);
            };
            cell.onMenuShown = [safe, path, i] { if (safe != nullptr) safe->hookMenu (safe->targetsFor (path), i, false); };
            cell.events = rowEvents (row);
            cell.getTargets = [safe, path] { return safe != nullptr ? safe->targetsFor (path) : juce::StringArray (path); };
            cell.onCommit = [safe, path, i, c = &cell] (juce::String v)
            {
                if (safe != nullptr) safe->setFieldLater (c->targets.isEmpty() ? juce::StringArray (path) : c->targets, fieldKeys[i], v);
            };
            cell.set (fieldOf (item.s, i));
        }
        view->selected = table.isRowSelected (row);
        view->events = rowEvents (row);
        view->star.events = view->events;

        view->star.on = item.s.favorite;
        view->star.onClick = [safe, path, on = item.s.favorite]
        {
            if (safe != nullptr) safe->setFieldLater (safe->targetsFor (path), "favorite", ! on);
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

    // Si el sonido pulsado forma parte de una seleccion multiple, el cambio va a todos
    juce::StringArray targetsFor (const juce::String& path) const
    {
        if (table.getNumSelectedRows() > 1)
        {
            auto paths = selectedPaths();
            if (paths.contains (path)) return paths;
        }
        return juce::StringArray (path);
    }

    void setFieldLater (const juce::StringArray& paths, const juce::String& field, const juce::var& value)
    {
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<Editor> (this), paths, field, value]
                                         { if (safe != nullptr) safe->setFields (paths, field, value); });
    }

    void setFields (juce::StringArray paths, const juce::String& field, juce::var value)
    {
        if (field == "type")
        {
            const auto plain = value.toString().removeCharacters (" -").toLowerCase();
            if (plain == "loop") value = "Loop";
            if (plain == "oneshot") value = "One Shot";
        }
        std::vector<Library::Change> changes;
        juce::NamedValueSet settings;
        if (field == "name" && paths.size() > 1 && value.toString().isNotEmpty())
        {
            // El mismo nombre para varios: se numeran en orden alfabetico
            std::vector<juce::String> ordered (paths.begin(), paths.end());
            std::stable_sort (ordered.begin(), ordered.end(), [] (const juce::String& a, const juce::String& b)
                              { return juce::File (a).getFileName().compareNatural (juce::File (b).getFileName()) < 0; });
            for (size_t i = 0; i < ordered.size(); ++i)
                changes.push_back ({ ordered[i], field, value.toString() + " " + juce::String ((int) i + 1).paddedLeft ('0', 2) });
        }
        else
            for (auto& p : paths) changes.push_back ({ p, field, value });

        // Si se vuelve a usar una etiqueta quitada, reaparece arriba
        if (field == "tag")
        {
            auto hidden = stored ("hiddenTags");
            if (hidden.contains (value.toString(), true))
            {
                hidden.removeString (value.toString(), true);
                settings.set ("hiddenTags", toVar (hidden));
            }
        }
        proc.release();
        warnTags (proc.library.edit (changes, settings));
        if (juce::Component::getCurrentlyFocusedComponent() == nullptr
            || dynamic_cast<juce::TextEditor*> (juce::Component::getCurrentlyFocusedComponent()) == nullptr)
            table.grabKeyboardFocus();
    }

    void reload()
    {
        all = proc.library.snapshot();
        searches = stored ("searches");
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
        for (auto& h : stored ("hiddenTags")) names.removeString (h, true);
        if (chipFilter.isNotEmpty() && ! names.contains (chipFilter)) chipFilter.clear();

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
                    const auto text = b->getButtonText();
                    if (b->rightClick)
                    {
                        // clic derecho: aparece (o se quita) la X
                        const bool show = ! b->closable;
                        for (auto* other : chips) other->closable = false;
                        b->closable = show;
                        resized();
                        return;
                    }
                    if (b->onClose()) { removeTag (text); return; }
                    for (auto* other : chips) other->closable = false;
                    chipFilter = chipFilter == text ? juce::String() : text;
                    refresh();
                    resized();
                };
                addAndMakeVisible (b);
            }
            next.add (b);
        }
        chips.swapWith (next);
    }

    // Quita la etiqueta de la barra; los datos de los sonidos no se tocan
    void removeTag (const juce::String& name)
    {
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<Editor> (this), name]
        {
            if (safe == nullptr) return;
            juce::NamedValueSet settings;
            if (safe->searches.contains (name, true))
            {
                auto list = safe->searches;
                list.removeString (name, true);
                settings.set ("searches", toVar (list));
            }
            bool alsoTag = ! safe->searches.contains (name, true);
            for (auto* n : chipNames) alsoTag = alsoTag || name.equalsIgnoreCase (tr8 (n));
            for (auto& s : safe->all) alsoTag = alsoTag || s.tag.equalsIgnoreCase (name);
            if (alsoTag)
            {
                auto hidden = safe->stored ("hiddenTags");
                hidden.addIfNotAlreadyThere (name, true);
                settings.set ("hiddenTags", toVar (hidden));
            }
            for (auto* b : safe->chips) b->closable = false;
            safe->proc.library.edit ({}, settings);
            safe->table.grabKeyboardFocus();
        });
    }

    void rememberSearch (bool select)
    {
        const auto q = search.getText().trim();
        if (q.length() < 2 || q.length() > 30 || (! select && rows.empty())) return;
        auto hidden = stored ("hiddenTags");
        if (hidden.contains (q, true))
        {
            hidden.removeString (q, true);
            proc.library.setSetting ("hiddenTags", toVar (hidden));
        }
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
        proc.library.setSetting ("searches", toVar (searches));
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
            if (x + w > (y == 66 ? similarButton.getX() - 12 : getWidth() - 16)) { x = 16; y += chipRowStep; }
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
        bpmButton.setButtonText (bpmFilter.isEmpty() ? juce::String ("BPM") : "BPM: " + bpmFilter);
        keyButton.setButtonText (keyFilter.isEmpty() ? juce::String ("Nota") : "Nota: " + keyFilter);
        title.repaint();
        metaButton.repaint();
    }

    static juce::StringArray bpmPresets() { return { "Menos de 70", "70 a 90", "90 a 110", "110 a 130", "130 a 150" }; }

    // "128" o "150 a 180": desde (incluido) y hasta (sin incluir)
    static std::pair<float, float> bpmLimits (const juce::String& filter)
    {
        if (filter == "Menos de 70") return { 0.0f, 70.0f };
        const auto from = filter.getFloatValue();
        if (! filter.contains (" a ")) return { from, from + 1.0f };
        const auto to = filter.fromFirstOccurrenceOf (" a ", false, false).getFloatValue();
        return { from, bpmPresets().contains (filter) && to < 150.0f ? to : to + 0.01f };
    }

    void showFilterMenu (bool notes)
    {
        const juce::String setting = notes ? "customKeys" : "customBpm";
        const auto fixed = notes ? juce::StringArray { "C", "D", "E", "F", "G", "A", "B" } : bpmPresets();
        const auto own = stored (setting.toRawUTF8());
        const auto chosen = notes ? keyFilter : bpmFilter;

        juce::PopupMenu m;
        m.addItem (1, "Sin filtro", true, chosen.isEmpty());
        for (int i = 0; i < fixed.size(); ++i) m.addItem (10 + i, fixed[i], true, chosen == fixed[i]);
        for (int i = 0; i < own.size(); ++i) m.addItem (100 + i, own[i], true, chosen == own[i]);
        m.addSeparator();
        m.addItem (2, tr8 ("Agregar\xe2\x80\xa6"));
        if (! own.isEmpty())
        {
            juce::PopupMenu remove;
            for (int i = 0; i < own.size(); ++i) remove.addItem (200 + i, own[i]);
            m.addSubMenu ("Quitar", remove);
        }
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (notes ? keyButton : bpmButton).withStandardItemHeight (32),
                         [safe = juce::Component::SafePointer<Editor> (this), notes, fixed, own, setting] (int result)
                         {
                             if (safe == nullptr || result < 1) return;
                             auto& filter = notes ? safe->keyFilter : safe->bpmFilter;
                             if (result == 2) { safe->askFilter (notes); return; }
                             if (result >= 200)
                             {
                                 auto list = own;
                                 if (filter == list[result - 200]) filter.clear();
                                 list.remove (result - 200);
                                 safe->proc.library.setSetting (setting, toVar (list));
                             }
                             else if (result >= 100) filter = own[result - 100];
                             else if (result >= 10) filter = fixed[result - 10];
                             else filter.clear();
                             safe->refresh();
                             safe->resized();
                         });
    }

    // Deja el texto escrito en su forma normal, o vacio si no se entiende
    static juce::String cleanFilter (bool notes, juce::String text)
    {
        text = text.trim();
        if (notes)
        {
            text = text.removeCharacters (" ");
            if (text.isEmpty() || ! juce::String ("ABCDEFG").containsChar (juce::CharacterFunctions::toUpperCase (text[0]))) return {};
            auto rest = text.substring (1);
            juce::String accidental;
            if (rest.startsWithChar ('#') || rest.startsWithChar ('b')) { accidental = rest.substring (0, 1); rest = rest.substring (1); }
            rest = rest.toLowerCase();
            if (rest != "" && rest != "m" && rest != "min" && rest != "maj") return {};
            return text.substring (0, 1).toUpperCase() + accidental + rest;
        }
        const auto numbers = juce::StringArray::fromTokens (text.toLowerCase().replace ("-", " ").replace (" a ", " "), " ", "");
        juce::Array<int> values;
        for (auto& n : numbers)
        {
            if (n.isEmpty()) continue;
            if (! n.containsOnly ("0123456789") || n.getIntValue() < 1 || n.getIntValue() > 999) return {};
            values.add (n.getIntValue());
        }
        if (values.size() == 1) return juce::String (values[0]);
        if (values.size() != 2 || values[0] >= values[1]) return {};
        return juce::String (values[0]) + " a " + juce::String (values[1]);
    }

    void askFilter (bool notes)
    {
        dropCards();
        promptCard = std::make_unique<PromptCard>();
        promptCard->title = notes ? "Agregar una nota" : "Agregar un BPM";
        promptCard->hint = notes ? "Ejemplos: F#m, Bb, C#" : tr8 ("Ejemplos: 128  \xc2\xb7  150-180");
        promptCard->setSize (340, 170);
        promptCard->setCentrePosition (getLocalBounds().getCentre());
        const auto accept = [this, notes]
        {
            const auto value = cleanFilter (notes, promptCard->input.getText());
            if (value.isEmpty()) { promptCard->error = "No lo entiendo, revisa el formato"; promptCard->repaint(); return; }
            const char* setting = notes ? "customKeys" : "customBpm";
            auto list = stored (setting);
            const auto fixed = notes ? juce::StringArray { "C", "D", "E", "F", "G", "A", "B" } : bpmPresets();
            if (! fixed.contains (value)) list.addIfNotAlreadyThere (value);
            proc.library.setSetting (setting, toVar (list));
            (notes ? keyFilter : bpmFilter) = value;
            closeMenus();
            refresh();
            resized();
        };
        promptCard->accept.onClick = accept;
        promptCard->input.onReturnKey = accept;
        promptCard->cancel.onClick = [this] { closeMenus(); };
        promptCard->input.onEscapeKey = [this] { closeMenus(); };
        openOverlay (*promptCard);
        for (int delay : { 120, 350, 700 })
            juce::Timer::callAfterDelay (delay, [safe = juce::Component::SafePointer<Editor> (this)]
            {
                if (safe != nullptr && safe->promptCard != nullptr && ! safe->promptCard->hasKeyboardFocus (true))
                    safe->promptCard->input.grabKeyboardFocus();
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
        if (onlyShot && ! s.type.equalsIgnoreCase ("One Shot")) return false;
        if (onlyFav && ! s.favorite) return false;
        const float bpm = s.bpm.getFloatValue();
        if (bpmFilter.isNotEmpty())
        {
            const auto limits = bpmLimits (bpmFilter);
            if (bpm <= 0 || bpm < limits.first || bpm >= limits.second) return false;
        }
        if (keyFilter.isEmpty()) return true;
        // Con "m" es esa nota menor exacta; sin ella, mayor o menor ("A" incluye Am, no A#)
        if (keyFilter.length() > 1 && ! keyFilter.endsWithChar ('#') && ! keyFilter.endsWithChar ('b'))
            return s.key.equalsIgnoreCase (keyFilter);
        const auto rest = s.key.substring (keyFilter.length());
        return s.key.substring (0, keyFilter.length()).equalsIgnoreCase (keyFilter) && ! rest.startsWithChar ('#') && ! rest.startsWithChar ('b');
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
        const int available = juce::jmax (0, tableArea.getHeight());
        table.setBounds (tableArea.withHeight (juce::jmin (wanted, available)));
        table.updateContent();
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
                if (safe != nullptr) safe->setFieldLater (juce::StringArray (path), "favorite", ! on);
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
            safe->shortcutCard.reset();
            safe->promptCard.reset();
            safe->repaint();
            // El teclado vuelve a la lista, para que Ctrl+Z y las flechas sigan funcionando
            if (safe->similarTo.isEmpty()) safe->table.grabKeyboardFocus();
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
        dropCards();
        settingsCard = std::make_unique<SettingsCard>();
        settingsCard->grouping = grouping;
        settingsCard->colour = colour;
        settingsCard->standalone = proc.wrapperType == juce::AudioProcessor::wrapperType_Standalone;
        settingsCard->canRestore = ! stored ("hiddenTags").isEmpty();
        settingsCard->setBounds (16, 56, 264, settingsCard->wantedHeight());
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
        settingsCard->onRename = [safe = juce::Component::SafePointer<Editor> (this)]
        {
            juce::MessageManager::callAsync ([safe]
            {
                if (safe != nullptr) safe->showRename (safe->table.getNumSelectedRows() > 0 ? safe->selectedPaths() : juce::StringArray(), true);
            });
        };
        settingsCard->onShortcuts = [safe = juce::Component::SafePointer<Editor> (this)]
        {
            juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->showShortcuts(); });
        };
        settingsCard->onWrite = [safe = juce::Component::SafePointer<Editor> (this)]
        {
            juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->confirmWrite(); });
        };
        settingsCard->onRestore = [safe = juce::Component::SafePointer<Editor> (this)]
        {
            juce::MessageManager::callAsync ([safe]
            {
                if (safe == nullptr) return;
                juce::NamedValueSet settings;
                settings.set ("hiddenTags", toVar ({}));
                safe->proc.library.edit ({}, settings);
            });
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
    }

    void showColumnMenu (int x)
    {
        dropCards();
        columnCard = std::make_unique<ColumnCard>();
        for (int i = 0; i < numFields; ++i) columnCard->visible[i] = columnBar.visible[i];
        columnCard->setBounds (juce::jlimit (0, getWidth() - 190, columnBar.getX() + x), columnBar.getY() + 34, 190, ColumnCard::closeAt + 50);
        columnCard->onClose = [this] { closeMenus(); };
        columnCard->onToggle = [this] (int i)
        {
            const bool now = ! columnBar.visible[i];
            columnBar.visible[i] = meta.visible[i] = columnCard->visible[i] = now;
            int mask = 0;
            for (int k = 0; k < numFields; ++k) if (columnBar.visible[k]) mask |= 1 << k;
            proc.library.setSetting ("columns", mask);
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
    Pill bpmButton { "BPM" }, keyButton { "Nota" }, loopButton { "Loop" }, shotButton { "One Shot" },
         favButton { "Favoritos (0)" }, addButton { "+ Agregar" }, similarButton { "Similares" };
    CheckLabel metaButton { "Metadatos" }, foldersButton { "Carpetas" };
    juce::Label dragHint;
    std::unique_ptr<RenameCard> renameCard;
    std::unique_ptr<ShortcutCard> shortcutCard;
    std::unique_ptr<PromptCard> promptCard;
    Shortcut shortcuts[numActions];
    juce::StringArray marked, lastColoured;
    TabListener menuKeys;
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
    juce::String bpmFilter;
    int colour = 0;
    bool grouping = true, showMeta = false, dropping = false, onlyLoop = false, onlyShot = false, onlyFav = false;
};
} // namespace

juce::AudioProcessorEditor* SampleManagerProcessor::createEditor() { return new Editor (*this); }
