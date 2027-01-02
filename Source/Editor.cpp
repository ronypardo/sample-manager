// Interfaz de Sample Manager. Las medidas y colores siguen el boceto aprobado (1280 px de ancho).
#include "Plugin.h"
#if JucePlugin_Build_Standalone
 #include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>
#endif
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

// Las palabras de busqueda fijas de la cabecera
const char* const chipNames[10] = { "Kick", "Snare", "Timbal", "Conga", "Bongo", "Bass", "Guitar", "Piano", "Synth", "Vocal" };
// Otras formas de escribir cada una
const char* const chipWords[10] = { "kick,bombo", "snare", "timbal", "conga", "bongo,bong\xc3\xb3", "bass,bajo,808", "guitar", "piano", "synth,sinte",
                                    "vocal,voz,vox,voces" };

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

// Numeros en superindice
const juce::juce_wchar superDigits[] = { 0x2070, 0xb9, 0xb2, 0xb3, 0x2074, 0x2075, 0x2076, 0x2077, 0x2078, 0x2079 };

juce::String superNumber (int n)
{
    juce::String out;
    for (auto c : juce::String (n)) out << juce::String::charToString (superDigits[c - '0']);
    return out;
}

juce::String trimBeforeNumber()
{
    juce::String chars ("0123456789 _-#()");
    for (auto c : superDigits) chars << juce::String::charToString (c);
    return chars;
}

int superValue (juce::juce_wchar c)
{
    for (int d = 0; d < 10; ++d)
        if (superDigits[d] == c) return d;
    return -1;
}

// Donde empieza el numero que ordena un pack: un ¹²³ en cualquier sitio, un numero al final, o "01" en medio
int packNumberAt (const juce::String& name)
{
    for (int i = 0; i < name.length(); ++i)
        if (superValue (name[i]) >= 0) return i;
    const auto trimmed = name.trimCharactersAtEnd (trimBeforeNumber());
    if (trimmed != name) return trimmed.length();
    for (int i = 2; i + 1 < name.length(); ++i)
        if (name[i] == '0' && juce::CharacterFunctions::isDigit (name[i + 1]) && juce::String (" _-").containsChar (name[i - 1])) return i;
    return name.length();
}

juce::String packBase (const juce::String& name)
{
    const int at = packNumberAt (name);
    return at >= name.length() ? name : name.substring (0, at).trimCharactersAtEnd (" _-#(");
}

int packNumber (const juce::String& name)
{
    const auto rest = sortName (name.substring (packNumberAt (name)));
    const auto digits = rest.substring (juce::jmax (0, rest.indexOfAnyOf ("0123456789")));
    return rest.containsAnyOf ("0123456789") ? digits.getIntValue() : 1000000;
}

// Quita el primer texto del nombre (el productor). El archivo no se toca.
juce::String withoutProducer (const juce::String& name)
{
    const auto text = name.trimStart();
    int cut = -1;
    if (text.startsWithChar ('[')) cut = text.indexOfChar (']') + 1;
    else if (text.startsWithChar ('(')) cut = text.indexOfChar (')') + 1;
    if (cut <= 0) cut = text.indexOfAnyOf (" _-", 1);
    if (cut <= 0) return name;
    const auto rest = text.substring (cut).trimCharactersAtStart (" _-.");
    return rest.isEmpty() ? name : rest;   // un nombre de una sola palabra se deja igual
}

int chipIndex (const juce::String& chip)
{
    for (int i = 0; i < 10; ++i)
        if (chip.equalsIgnoreCase (chipNames[i])) return i;
    return -1;
}

// Si la etiqueta ya es de un grupo, manda ella; si no, se busca en el nombre
bool matchesChip (const Sample& s, const juce::String& chip)
{
    const int wanted = chipIndex (chip);
    if (wanted < 0) return s.tag.equalsIgnoreCase (chip);
    for (int i = 0; i < 10; ++i)
        for (auto& w : juce::StringArray::fromTokens (tr8 (chipWords[i]), ",", ""))
            if (s.tag.equalsIgnoreCase (w) || s.tag.equalsIgnoreCase (w + "s") || s.tag.equalsIgnoreCase (w + "ra")) return i == wanted;
    for (auto& w : juce::StringArray::fromTokens (tr8 (chipWords[wanted]), ",", ""))
        if (s.name.containsIgnoreCase (w)) return true;
    return false;
}

const juce::uint32 palette[9] = { 0xff8e3f8a, 0xffb34a2c, 0xff3c7d1f, 0xff2f7a5c, 0xff3d5f9e, 0xff66449e, 0xff8a5a00, 0xff1f7478, 0xffa33b5c };

// ---------- los nueve colores, para ver solo los sonidos de uno ----------
struct ColourDots : juce::Component
{
    static constexpr int step = 29, wide = step * 9;
    int chosen = -1;
    std::function<void (int)> onPick;
    ColourDots() { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void paint (juce::Graphics& g) override
    {
        for (int i = 0; i < 9; ++i)
        {
            const juce::Rectangle<float> area ((float) (i * step) + 2.0f, ((float) getHeight() - 25.0f) * 0.5f, 25.0f, 25.0f);
            g.setColour (juce::Colour (palette[i]));
            g.fillEllipse (area.reduced (2.0f));
            g.setColour (juce::Colours::white.withAlpha (i == chosen ? 1.0f : 0.35f));
            g.drawEllipse (area.reduced (i == chosen ? 0.5f : 2.0f), i == chosen ? 2.5f : 1.0f);
        }
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (onPick && getLocalBounds().contains (e.getPosition())) onPick (juce::jlimit (0, 8, e.x / step));
    }
};

// "none" = sin color (gris neutro)
const juce::uint32 noColour = 0xff474c58;

juce::Colour colourFromText (const juce::String& text)
{
    return juce::Colour (text == "none" ? noColour : (juce::uint32) text.getHexValue64());
}

// 0-8 = paleta, 9 = sin color
juce::String colourText (int i)
{
    return i >= 0 && i < 9 ? juce::String::toHexString ((juce::int64) palette[i]) : juce::String ("none");
}

void drawNoColour (juce::Graphics& g, juce::Rectangle<float> area)
{
    g.setColour (juce::Colour (noColour));
    g.fillEllipse (area);
    g.setColour (juce::Colours::white.withAlpha (0.85f));
    const auto c = area.getCentre();
    const float d = area.getWidth() * 0.27f;
    g.drawLine (c.x - d, c.y + d, c.x + d, c.y - d, 1.8f);
}

juce::Colour colourFor (const Sample& s)
{
    if (s.color.isNotEmpty()) return colourFromText (s.color);
    static const std::pair<const char*, juce::uint32> known[] = {
        { "bajo", 0xff8e3f8a }, { "bass", 0xff8e3f8a }, { "kick", 0xffb34a2c }, { "drum", 0xff3c7d1f }, { "drums", 0xff3c7d1f },
        { "voz", 0xff2f7a5c }, { "synth", 0xff3d5f9e }, { "snare", 0xff66449e }, { "guitarra", 0xff8a5a00 },
        { "perc", 0xff1f7478 }, { "808", 0xffa33b5c }, { "conga", 0xff9a5b24 } };
    const auto key = s.tag.isNotEmpty() ? s.tag : s.group.isNotEmpty() ? s.group : s.file.getParentDirectory().getFileName();
    for (auto& k : known)
        if (key.equalsIgnoreCase (k.first)) return juce::Colour (k.second);
    return juce::Colour (palette[(juce::uint32) key.hashCode() % 9]);
}

// El color que mas se ve en una imagen, algo oscurecido para que se lea el texto blanco
juce::String dominantColour (const juce::Image& image)
{
    if (! image.isValid()) return {};
    const auto small = image.rescaled (32, 32);
    float weight[12] = {}, red[12] = {}, green[12] = {}, blue[12] = {}, plain[3] = {};
    int count = 0;
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x)
        {
            const auto c = small.getPixelAt (x, y);
            if (c.getAlpha() < 128) continue;
            ++count;
            plain[0] += c.getFloatRed(); plain[1] += c.getFloatGreen(); plain[2] += c.getFloatBlue();
            const float w = c.getSaturation() * c.getSaturation() * c.getBrightness();
            const int i = juce::jlimit (0, 11, (int) (c.getHue() * 12.0f));
            weight[i] += w;
            red[i] += w * c.getFloatRed(); green[i] += w * c.getFloatGreen(); blue[i] += w * c.getFloatBlue();
        }
    if (count == 0) return {};
    const int best = (int) (std::max_element (weight, weight + 12) - weight);
    auto colour = weight[best] > (float) count * 0.02f
                      ? juce::Colour::fromFloatRGBA (red[best] / weight[best], green[best] / weight[best], blue[best] / weight[best], 1.0f)
                      : juce::Colour::fromFloatRGBA (plain[0] / (float) count, plain[1] / (float) count, plain[2] / (float) count, 1.0f);
    if (colour.getPerceivedBrightness() > 0.55f) colour = colour.withMultipliedBrightness (0.55f / colour.getPerceivedBrightness());
    return colour.toDisplayString (true);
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

void drawCheckbox (juce::Graphics& g, juce::Rectangle<float> r, bool on, juce::Colour ink = juce::Colours::white)
{
    if (! on)
    {
        // apagada: cristal suave con borde fino, del mismo color que el texto
        g.setColour (ink.withAlpha (0.08f));
        g.fillRoundedRectangle (r, 6.0f);
        g.setColour (ink.withAlpha (0.55f));
        g.drawRoundedRectangle (r.reduced (0.75f), 5.5f, 1.5f);
        return;
    }
    g.setColour (accent);
    g.fillRoundedRectangle (r, 6.0f);
    juce::Path tick;
    tick.startNewSubPath (r.getX() + r.getWidth() * 0.22f, r.getCentreY());
    tick.lineTo (r.getX() + r.getWidth() * 0.42f, r.getBottom() - r.getHeight() * 0.28f);
    tick.lineTo (r.getRight() - r.getWidth() * 0.2f, r.getY() + r.getHeight() * 0.28f);
    g.setColour (bg);
    g.strokePath (tick, juce::PathStrokeType (2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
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
        if (withStar && getButtonText().isEmpty())
            drawStar (g, content.toFloat().withSizeKeepingCentre (22, 22), true, starColour);
        else if (withStar)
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
    bool rightClick = false, stacked = false;   // stacked = en dos lineas (Modo Daw)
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
        if (! stacked)
        {
            g.setFont (font (18.0f, true));
            g.drawText ("Sample Manager", getLocalBounds(), juce::Justification::centredLeft, false);
            return;
        }
        g.setFont (font (17.0f, true));
        auto r = getLocalBounds().withSizeKeepingCentre (getWidth(), 40);
        g.drawText ("Sample", r.removeFromTop (20), juce::Justification::centredLeft, false);
        g.drawText ("Manager", r, juce::Justification::centredLeft, false);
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
        drawCheckbox (g, { 0.0f, (float) getHeight() * 0.5f - 10.0f, 20.0f, 20.0f }, getToggleState(), ink);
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

// TAB (o Shift+TAB) pasa la misma edicion al sonido siguiente (o anterior), al soltarlo.
// Con TAB pulsado: izquierda y derecha pasan al otro dato; arriba y abajo, al otro sonido.
struct TabHold : juce::Timer
{
    bool pending = false, used = false;
    std::function<void()> action;
    void timerCallback() override
    {
        if (juce::KeyPress::isKeyCurrentlyDown (juce::KeyPress::tabKey)) return;
        stopTimer();
        pending = false;
        const auto run = action;
        action = nullptr;
        if (! used && run) run();
    }
};

struct TabListener : juce::KeyListener
{
    juce::SharedResourcePointer<TabHold> hold;
    std::function<void (bool)> go;
    std::function<void (int)> side;
    bool keyPressed (const juce::KeyPress& key, juce::Component*) override
    {
        const int code = key.getKeyCode();
        if (code == juce::KeyPress::tabKey)
        {
            if (! hold->pending)
            {
                hold->pending = true;
                hold->used = false;
                hold->action = [action = go, back = key.getModifiers().isShiftDown()] { if (action) action (back); };
                hold->startTimer (20);
            }
            return true;
        }
        // TAB + abajo / arriba: el mismo dato en el sonido siguiente / anterior
        const bool vertical = code == juce::KeyPress::upKey || code == juce::KeyPress::downKey;
        if (vertical && go && juce::KeyPress::isKeyCurrentlyDown (juce::KeyPress::tabKey))
        {
            hold->pending = hold->used = true;
            hold->startTimer (20);
            juce::MessageManager::callAsync ([action = go, back = code == juce::KeyPress::upKey] { action (back); });
            return true;
        }
        const bool arrow = code == juce::KeyPress::leftKey || code == juce::KeyPress::rightKey;
        if (! arrow || ! side || ! juce::KeyPress::isKeyCurrentlyDown (juce::KeyPress::tabKey)) return false;
        hold->pending = hold->used = true;
        hold->startTimer (20);
        juce::MessageManager::callAsync ([action = side, step = code == juce::KeyPress::leftKey ? -1 : 1] { action (step); });
        return true;
    }
};

struct EditCell : juce::Label
{
    TabListener tabKeys;
    std::function<void (bool)> onTab;
    std::function<void (int)> onSide;
    std::function<void()> onRightClick;
    RowEvents events;
    juce::String raw, full;   // full: el nombre completo, cuando en la lista se ve recortado
    bool showDash = true;
    juce::File file;
    std::function<void (juce::String)> onCommit;
    std::function<juce::StringArray()> getTargets;   // a que sonidos afecta lo que se escribe
    juce::StringArray targets;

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
        tabKeys.side = [safe = juce::Component::SafePointer<juce::Component> (this)] (int step)
        {
            auto* cell = dynamic_cast<EditCell*> (safe.getComponent());
            if (cell == nullptr || ! cell->isBeingEdited()) return;
            const auto next = cell->onSide;
            if (next) next (step);
        };
        onTextChange = [this]
        {
            auto v = getText().trim();
            if (v == dash()) v.clear();
            const auto before = full.isNotEmpty() ? full : raw;
            if (v != before && v != raw && onCommit) { raw = v; full.clear(); onCommit (v); }
            display();
        };
    }
    void set (const juce::String& value, const juce::String& whole = {})
    {
        if (isBeingEdited()) return;
        raw = value;
        full = whole == value ? juce::String() : whole;
        display();
    }
    void display() { setText (raw.isEmpty() && showDash ? dash() : raw, juce::dontSendNotification); }
    void editorShown (juce::TextEditor* e) override
    {
        targets = getTargets ? getTargets() : juce::StringArray();
        e->addKeyListener (&tabKeys);
        e->setIndents (4, 0);
        e->setJustification (juce::Justification::centredLeft);
        e->setText (full.isNotEmpty() ? full : raw, false);
        e->selectAll();
    }
    void editorAboutToBeHidden (juce::TextEditor*) override
    {
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<juce::Component> (this)]
        {
            if (auto* cell = dynamic_cast<EditCell*> (safe.getComponent())) if (! cell->isBeingEdited()) cell->display();
        });
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        // clic derecho en un dato: sus sugerencias (se copia la funcion: puede recolocar la fila)
        if (e.mods.isPopupMenu() && onRightClick) { const auto show = onRightClick; show(); return; }
        if (events.press) events.press (e);
        juce::Label::mouseDown (e);
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (isBeingEdited()) return;
        if (events.drag) events.drag (e);
        else if (e.getDistanceFromDragStart() > 6) dragOut (file, this);
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu() && onRightClick) return;
        const juce::Component::SafePointer<juce::Component> safe (this);
        if (events.release) events.release (e);
        if (safe != nullptr) juce::Label::mouseUp (e);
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

};

struct SoundCell : juce::Component
{
    Row row;
    RowEvents events;
    std::function<void()> onTogglePack, onColours;
    bool onCap = false;

    SoundCell() { setMouseCursor (juce::MouseCursor::DraggingHandCursor); }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        if (row.child) r.removeFromLeft (37.0f);   // igual que la onda de la cabeza del pack
        const auto colour = colourFor (row.s);
        const float h = r.getHeight();

        if (row.pack)
        {
            // dos muestras = dos capas; tres o mas = tres capas
            const int layers = juce::jmin (3, row.count);
            auto cap = r.removeFromLeft (36.0f);   // tres capas ocupan lo mismo que dos: las ondas ganan sitio
            for (int layer = layers - 1; layer >= 0; --layer)
            {
                const float x = 1.0f + (layers > 2 ? 4.5f : 6.5f) * (float) layer;
                juce::Rectangle<float> pill (cap.getX() + x, cap.getY() + 1, layers > 2 ? 26.0f : 28.0f, h - 2);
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
            r.removeFromLeft (1);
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
        onCap = row.pack && ! e.mods.isPopupMenu() && e.x < (row.child ? 12 : 0) + 37;
        if (! onCap && events.press) events.press (e);
    }
    void mouseDrag (const juce::MouseEvent& e) override { if (! onCap && events.drag) events.drag (e); }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (! onCap)
        {
            const bool twice = e.getNumberOfClicks() == 2 && ! e.mods.isPopupMenu() && e.getDistanceFromDragStart() <= 6;
            const juce::Component::SafePointer<juce::Component> safe (this);
            if (events.release) events.release (e);
            if (twice && safe != nullptr && onColours) onColours();
        }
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
constexpr int soundColumn = numFields, numColumns = numFields + 1;

// El orden y el ancho que haya elegido el usuario (ancho 0 = automatico)
struct ColumnLayout
{
    int order[numColumns] = { soundColumn, 0, 1, 2, 3, 4, 5, 6 };
    int width[numColumns] = {};
    bool split = false;   // Modo Daw: solo Sonido y Nombre, mitad y mitad
    bool splitName = true;
    int starWidth = 44, dawStar = 44, dawSound = 0;   // dawSound 0 = mitad y mitad
    int star() const { return split ? dawStar : starWidth; }
    static int least (int id) { return id == soundColumn ? 90 : id == 0 ? 60 : 34; }
    void reset()
    {
        // Doble clic vuelve a los anchos de siempre, sin salir del modo en que se esta
        const bool mode = split, name = splitName;
        const int otherStar = split ? starWidth : dawStar, sound = dawSound;
        int saved[numColumns], places[numColumns];
        for (int i = 0; i < numColumns; ++i) { saved[i] = width[i]; places[i] = order[i]; }
        *this = ColumnLayout();
        split = mode;
        splitName = name;
        if (! mode) { dawStar = otherStar; dawSound = sound; return; }
        starWidth = otherStar;
        for (int i = 0; i < numColumns; ++i) { width[i] = saved[i]; order[i] = places[i]; }
    }
};

struct Columns
{
    juce::Range<int> star, sound, field[numFields];
    int ids[numColumns] = {}, count = 0;   // las visibles, de izquierda a derecha

    juce::Range<int> at (int id) const { return id == soundColumn ? sound : field[id]; }

    Columns (int width, const bool* visible, const ColumnLayout& layout)
    {
        const int starEnd = 16 + layout.star(), first = starEnd + 10;
        if (layout.split)
        {
            star = { 16, starEnd };
            if (! layout.splitName)
            {
                sound = { first, width - 16 };
                ids[0] = soundColumn; count = 1;
                return;
            }
            const int space = width - first - 16 - 10;
            const int wide = layout.dawSound > 0 ? juce::jlimit (90, juce::jmax (90, space - 60), layout.dawSound) : space / 2;
            sound = { first, first + wide };
            field[0] = { first + wide + 10, width - 16 };
            ids[0] = soundColumn; ids[1] = 0; count = 2;
            return;
        }
        // Los anchos automaticos: como si estuvieran todas; el hueco de las ocultas se lo queda Nombre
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
        int w[numColumns] = {};
        w[soundColumn] = soundWidth;
        int others = soundWidth + 10;
        for (int i = 1; i < numFields; ++i)
        {
            w[i] = flex[i] > 0 ? juce::jmax (30, (int) (room * flex[i] / total)) : fixed[i];
            if (visible[i]) others += w[i] + 10;
        }
        w[0] = juce::jmax (30, width - 16 - first - others);

        bool custom = false;
        for (int id : layout.order)
            if (id == soundColumn || id == 0 || visible[id])
            {
                ids[count++] = id;
                if (layout.width[id] > 0) { w[id] = layout.width[id]; custom = true; }
            }
        star = { 16, starEnd };
        const int space = width - 16 - first - 10 * (count - 1);
        int sum = 0;
        for (int i = 0; i < count; ++i) sum += w[ids[i]];
        int x = first;
        for (int i = 0; i < count; ++i)
        {
            const int id = ids[i];
            int wide = w[id];
            if (custom)
            {
                wide = juce::jmax (ColumnLayout::least (id), (int) ((juce::int64) wide * space / juce::jmax (1, sum)));
                if (i == count - 1) wide = juce::jmax (ColumnLayout::least (id), width - 16 - x);
            }
            const juce::Range<int> range (x, x + wide);
            if (id == soundColumn) sound = range; else field[id] = range;
            x += wide + 10;
        }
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
    const ColumnLayout* layout = nullptr;

    RowView()
    {
        addAndMakeVisible (star);
        addAndMakeVisible (sound);
        for (int i = 0; i < numFields; ++i)
        {
            cells[i].setFont (font (i == 0 ? 15.0f : 13.0f));
            if (i == commentField) cells[i].setColour (juce::Label::textColourId, muted);
            addChildComponent (cells[i]);
        }
    }
    void resized() override
    {
        if (layout == nullptr) return;
        const Columns c (getWidth(), visible, *layout);
        star.setBounds (c.star.getStart(), 10, c.star.getLength(), 44);
        sound.setBounds (c.sound.getStart(), 6, c.sound.getLength(), 52);
        for (int i = 0; i < numFields; ++i)
        {
            const bool on = layout->split ? i == 0 && layout->splitName : visible[i];
            cells[i].setVisible (on);
            if (! on) continue;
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
        if (visible[tagField] && layout != nullptr && ! layout->split)
        {
            const Columns c (getWidth(), visible, *layout);
            g.setColour (colourFor (sound.row.s));
            g.drawRoundedRectangle ((float) c.field[tagField].getStart() + 0.5f, 19.5f, (float) c.field[tagField].getLength() - 1, 25.0f, 10.0f, 1.0f);
        }
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        // Clic derecho en cualquier parte del espacio de un dato: sus sugerencias
        if (e.mods.isPopupMenu() && layout != nullptr)
        {
            const Columns c (getWidth(), visible, *layout);
            for (int i = 0; i < numFields; ++i)
                if (cells[i].isVisible() && e.x >= c.field[i].getStart() - 5 && e.x < c.field[i].getEnd() + 5 && cells[i].onRightClick)
                {
                    const auto show = cells[i].onRightClick;
                    show();
                    return;
                }
        }
        if (events.press) events.press (e);
    }
    void mouseDrag (const juce::MouseEvent& e) override { if (events.drag) events.drag (e); }
    void mouseUp (const juce::MouseEvent& e) override { if (events.release) events.release (e); }
};

// Barra de columnas: clic derecho para mostrar u ocultar; arrastrar un titulo lo cambia de sitio,
// arrastrar el borde entre dos cambia el ancho, doble clic vuelve a lo de siempre
struct ColumnBar : juce::Component
{
    bool visible[numFields] = { true, true, true, true, true, true, true };
    int rowWidth = 0;   // ancho real de las filas, para que coincidan
    ColumnLayout layout;
    std::function<void (int)> onMenu;
    std::function<void (bool)> onChange;   // true = ya se puede guardar
    int resizeA = -1, resizeB = -1, startA = 0, startB = 0, moving = -1;
    bool changed = false, resizingStar = false;

    Columns columns() const { return Columns (rowWidth > 0 ? rowWidth : getWidth(), visible, layout); }

    int borderAt (int x) const
    {
        const auto c = columns();
        for (int i = 0; i + 1 < c.count; ++i)
            if (x >= c.at (c.ids[i]).getEnd() - 3 && x <= c.at (c.ids[i + 1]).getStart() + 2) return i;
        if (c.count > 0 && x >= c.star.getEnd() - 4 && x <= c.at (c.ids[0]).getStart() + 2) return starBorder;
        return -1;
    }
    static constexpr int starBorder = -2;

    void paint (juce::Graphics& g) override
    {
        g.fillAll (panel);
        g.setColour (line);
        g.fillRect (0, getHeight() - 1, getWidth(), 1);
        const auto c = columns();
        g.setColour (muted);
        g.setFont (font (13.0f));
        auto draw = [&] (const juce::String& t, juce::Range<int> r)
        {
            g.drawText (t, r.getStart(), 0, r.getLength() + 8, getHeight() - 1, juce::Justification::centredLeft, false);
        };
        // la estrella del titulo queda centrada sobre las de las filas
        g.drawText (tr8 ("\xe2\x98\x85"), c.star.getStart(), 0, c.star.getLength(), getHeight() - 1, juce::Justification::centred, false);
        g.setColour (line);
        g.fillRect (c.star.getEnd() + 3, 14, 1, getHeight() - 28);
        for (int i = 0; i < c.count; ++i)
        {
            const int id = c.ids[i];
            g.setColour (id == moving ? accent : muted);
            draw (id == soundColumn ? "Sonido" : fieldTitles[id], c.at (id));
            if (i + 1 < c.count)
            {
                g.setColour (line);
                g.fillRect (c.at (id).getEnd() + 3, 14, 1, getHeight() - 28);
            }
        }
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        setMouseCursor (borderAt (e.x) != -1 ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu()) { if (onMenu) onMenu (e.x); return; }
        resizeA = resizeB = moving = -1;
        changed = false;
        const auto c = columns();
        const int border = borderAt (e.x);
        resizingStar = border == starBorder;
        if (resizingStar) { startA = c.star.getLength(); return; }
        if (border >= 0)
        {
            resizeA = c.ids[border];
            resizeB = c.ids[border + 1];
            startA = c.at (resizeA).getLength();
            startB = c.at (resizeB).getLength();
            return;
        }
        if (layout.split) return;   // en Modo Daw las columnas no cambian de sitio
        for (int i = 0; i < c.count; ++i)
            if (c.at (c.ids[i]).contains (e.x)) moving = c.ids[i];
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu() || e.getDistanceFromDragStartX() == 0) return;
        const auto c = columns();
        if (resizingStar)
        {
            (layout.split ? layout.dawStar : layout.starWidth) = juce::jlimit (28, 110, startA + e.getDistanceFromDragStartX());
        }
        else if (resizeA >= 0 && layout.split)
        {
            layout.dawSound = juce::jlimit (90, juce::jmax (90, startA + startB - 60), startA + e.getDistanceFromDragStartX());
        }
        else if (resizeA >= 0)
        {
            const int step = juce::jlimit (juce::jmin (0, ColumnLayout::least (resizeA) - startA),
                                           juce::jmax (0, startB - ColumnLayout::least (resizeB)), e.getDistanceFromDragStartX());
            // Se fijan los anchos de todas: solo cambian las dos de al lado del borde
            for (int i = 0; i < c.count; ++i) layout.width[c.ids[i]] = c.at (c.ids[i]).getLength();
            layout.width[resizeA] = startA + step;
            layout.width[resizeB] = startB - step;
        }
        else if (moving >= 0 && std::abs (e.getDistanceFromDragStartX()) > 6)
        {
            int target = -1;
            for (int i = 0; i < c.count; ++i)
            {
                const int id = c.ids[i];
                const auto r = c.at (id);
                if (id == moving || ! r.contains (e.x)) continue;
                const bool rightwards = c.at (moving).getStart() < r.getStart();
                if (rightwards == (e.x > r.getStart() + r.getLength() / 2)) target = id;
            }
            if (target < 0) return;
            juce::Array<int> order (layout.order, numColumns);
            const int to = order.indexOf (target);
            order.move (order.indexOf (moving), to);
            for (int i = 0; i < numColumns; ++i) layout.order[i] = order[i];
        }
        else return;
        changed = true;
        if (onChange) onChange (false);
    }
    void mouseUp (const juce::MouseEvent&) override
    {
        moving = resizeA = -1;
        resizingStar = false;
        if (changed && onChange) onChange (true);
        changed = false;
        repaint();
    }
    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu()) return;
        layout.reset();
        if (onChange) onChange (true);
    }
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
    bool grouping = true, hideProducer = false, swapSimilar = false, standalone = false, canRestore = false;
    int colour = 0;
    std::function<void()> onGrouping, onProducer, onSwap, onColours, onRename, onShortcuts, onRestore, onAudio, onPreset, onData, onModes;
    std::function<void (int)> onColour;
    static constexpr int rowsY = 216, rowStep = 42;

    juce::StringArray entries() const
    {
        juce::StringArray rows { "Nombres", "Colores", "Atajos", "Modos", "Datos" };
        if (standalone) rows.add ("Audio");
        rows.add ("Programa");
        rows.add ("Restaurar");
        return rows;
    }
    int wantedHeight() const { return rowsY + entries().size() * rowStep + 8; }
    juce::Rectangle<int> swatch (int i) const { return { 16 + i * 47, 156, 44, 44 }; }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (panel);
        g.fillRoundedRectangle (r, 16.0f);
        g.setColour (edge);
        g.drawRoundedRectangle (r, 16.0f, 1.0f);
        g.setColour (fg);
        g.setFont (font (13.0f));
        g.drawText ("Agrupar packs", 16, 8, 180, 36, juce::Justification::centredLeft);
        drawCheckbox (g, { (float) getWidth() - 38.0f, 15.0f, 22.0f, 22.0f }, grouping);
        g.setColour (fg);
        g.drawText ("Ocultar productor", 16, 44, 180, 36, juce::Justification::centredLeft);
        drawCheckbox (g, { (float) getWidth() - 38.0f, 51.0f, 22.0f, 22.0f }, hideProducer);
        g.setColour (fg);
        g.drawText ("Intercambiar similares", 16, 80, 180, 36, juce::Justification::centredLeft);
        drawCheckbox (g, { (float) getWidth() - 38.0f, 87.0f, 22.0f, 22.0f }, swapSimilar);
        g.setColour (line);
        g.fillRect (16, 120, getWidth() - 32, 1);
        g.setColour (muted);
        g.drawText (tr8 ("Color de cabecera \xc2\xb7 ") + tr8 (headerColours[colour].name), 16, 128, getWidth() - 32, 20,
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
        g.fillRect (16, 212, getWidth() - 32, 1);
        g.setFont (font (13.0f));
        const auto rows = entries();
        for (int i = 0; i < rows.size(); ++i)
        {
            g.setColour (rows[i] == "Restaurar" ? juce::Colour (0xffff5f5f).withAlpha (canRestore ? 1.0f : 0.55f) : fg);
            g.drawText (rows[i], 16, rowsY + 2 + i * rowStep, getWidth() - 32, 40, juce::Justification::centredLeft);
        }
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (e.y >= 8 && e.y < 44) { if (onGrouping) onGrouping(); return; }
        if (e.y >= 44 && e.y < 80) { if (onProducer) onProducer(); return; }
        if (e.y >= 80 && e.y < 116) { if (onSwap) onSwap(); return; }
        for (int i = 0; i < 5; ++i)
            if (swatch (i).contains (e.getPosition())) { if (onColour) onColour (i); return; }
        if (e.y < rowsY) return;
        const auto row = entries()[(e.y - rowsY) / rowStep];
        if (row == "Colores" && onColours) onColours();
        else if (row == "Nombres" && onRename) onRename();
        else if (row == "Atajos" && onShortcuts) onShortcuts();
        else if (row == "Datos" && onData) onData();
        else if (row == "Modos" && onModes) onModes();
        else if (row == "Restaurar" && canRestore && onRestore) onRestore();
        else if (row == "Audio" && onAudio) onAudio();
        else if (row == "Programa" && onPreset) onPreset();
    }
};

// 0-9 desde la fila de arriba o desde el teclado numerico; -1 si es otra tecla
int digitOf (const juce::KeyPress& key)
{
    const int code = key.getKeyCode();
    if (code >= '0' && code <= '9') return code - '0';
    const int pad[] = { juce::KeyPress::numberPad0, juce::KeyPress::numberPad1, juce::KeyPress::numberPad2, juce::KeyPress::numberPad3,
                        juce::KeyPress::numberPad4, juce::KeyPress::numberPad5, juce::KeyPress::numberPad6, juce::KeyPress::numberPad7,
                        juce::KeyPress::numberPad8, juce::KeyPress::numberPad9 };
    for (int n = 0; n <= 9; ++n)
        if (code == pad[n]) return n;
    return -1;
}

// ---------- colores por etiqueta y por nombre ----------
struct ColourRule { juce::String text, colour; bool name = true, tag = true; };

// Una sugerencia del menu: clic la usa; clic derecho sobre ella muestra una X para quitarla
struct SuggestionItem : juce::PopupMenu::CustomComponent
{
    juce::String text;
    bool ticked = false, armed = false;
    std::function<void()> onPick, onRemove;
    SuggestionItem (juce::String t, bool tick) : juce::PopupMenu::CustomComponent (false), text (std::move (t)), ticked (tick)
    {
        setRepaintsOnMouseActivity (true);
    }
    void getIdealSize (int& width, int& height) override
    {
        width = juce::jmax (150, textWidth (font (15.0f), text) + 80);
        height = 26;
    }
    juce::Rectangle<int> cross() const { return { getWidth() - 30, (getHeight() - 22) / 2, 22, 22 }; }
    void paint (juce::Graphics& g) override
    {
        getLookAndFeel().drawPopupMenuItem (g, getLocalBounds(), false, true, isMouseOver (true), ticked, false, text, {}, nullptr, nullptr);
        if (! armed) return;
        g.setColour (panel);
        g.fillEllipse (cross().toFloat());
        g.setColour (edge);
        g.drawEllipse (cross().toFloat().reduced (0.5f), 1.0f);
        g.setColour (fg);
        g.setFont (font (13.0f));
        g.drawText (tr8 ("\xe2\x9c\x95"), cross(), juce::Justification::centred);
    }
    bool pressed = false;
    void mouseDown (const juce::MouseEvent&) override { pressed = true; }
    void mouseUp (const juce::MouseEvent& e) override
    {
        // el clic derecho que abrio el menu no cuenta: solo los que empiezan aqui
        if (! pressed) return;
        pressed = false;
        if (! getLocalBounds().contains (e.getPosition())) return;
        if (e.mods.isPopupMenu()) { armed = ! armed; repaint(); return; }
        const auto call = armed && cross().contains (e.getPosition()) ? onRemove : onPick;
        if (call) call();
        triggerMenuItem();
    }
};

struct ColourCard : juce::Component
{
    std::vector<ColourRule> rules;
    std::function<juce::StringArray()> getTags;   // las sugerencias de Etiqueta
    std::function<void (juce::StringArray)> setTags;
    bool adding = false;
    std::function<void()> onStore, onClose;
    std::function<void (ColourRule)> onRule;   // una regla recien puesta: cambia los que ya la tienen
    int keys[9] = {};          // que numero (1-9) pone cada color; 0 = ninguno
    int waiting = -1;
    juce::TextEditor input;
    Pill pick { tr8 ("Elegir\xe2\x80\xa6") }, accept { "Guardar" }, done { "Cerrar" };
    int chosen = 0, first = 0;
    static constexpr int listY = 240, rowHigh = 30, shown = 8;

    ColourCard()
    {
        setWantsKeyboardFocus (true);
        input.setFont (font (14.0f));
        input.setJustification (juce::Justification::centredLeft);
        input.setIndents (12, 0);
        addAndMakeVisible (input);
        for (auto* b : { &pick, &accept, &done }) addAndMakeVisible (b);
        for (auto* b : { &accept, &done }) { b->look (accent, juce::Colours::transparentBlack, juce::Colour (0xff0c1f1a)); b->bold = true; }
        done.onClick = [this] { if (onClose) onClose(); };
        accept.onClick = [this] { store(); };
        input.onReturnKey = [this] { store(); };
        input.onEscapeKey = [this] { if (onClose) onClose(); };
        pick.onClick = [this] { showTags(); };
    }
    void placeholder()
    {
        input.setTextToShowWhenEmpty (adding ? juce::String ("Escribe la etiqueta nueva y pulsa Enter") : juce::String ("Nombre o etiqueta, ej: Conga"), muted);
        input.repaint();
    }
    void showTags()
    {
        const auto tags = getTags ? getTags() : juce::StringArray();
        juce::PopupMenu m;
        m.setLookAndFeel (&getLookAndFeel());
        const juce::Component::SafePointer<juce::Component> safe (this);
        auto card = [safe] { return dynamic_cast<ColourCard*> (safe.getComponent()); };
        int id = 1;
        for (auto& t : tags)
        {
            auto item = std::make_unique<SuggestionItem> (t, false);
            item->setLookAndFeel (&getLookAndFeel());
            item->onPick = [card, t] { if (auto* c = card()) c->input.setText (t); };
            item->onRemove = [card, t]
            {
                auto* c = card();
                if (c == nullptr || ! c->getTags || ! c->setTags) return;
                auto list = c->getTags();
                list.removeString (t, true);
                c->setTags (list);
                juce::Timer::callAfterDelay (60, [card] { if (auto* again = card()) again->showTags(); });
            };
            m.addCustomItem (id++, std::move (item), nullptr, t);
        }
        m.addSeparator();
        m.addItem (tr8 ("Agregar\xe2\x80\xa6"), [card]
        {
            juce::Timer::callAfterDelay (150, [card]
            {
                auto* c = card();
                if (c == nullptr) return;
                c->adding = true;
                c->input.clear();
                c->placeholder();
                c->input.grabKeyboardFocus();
            });
        });
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (pick).withStandardItemHeight (24));
    }
    void store()
    {
        const auto text = input.getText().trim().removeCharacters ("\t");
        if (text.isEmpty()) return;
        if (adding)
        {
            // se agrega a la lista; queda escrita para darle color si se quiere
            auto list = getTags ? getTags() : juce::StringArray();
            list.addIfNotAlreadyThere (text, true);
            if (setTags) setTags (list);
            adding = false;
            placeholder();
            return;
        }
        // la misma palabra vale para el nombre y para la etiqueta
        rules.erase (std::remove_if (rules.begin(), rules.end(), [&text] (const ColourRule& r) { return r.text.equalsIgnoreCase (text); }), rules.end());
        rules.insert (rules.begin(), { text, colourText (chosen) });
        input.clear();
        first = 0;
        repaint();
        if (onStore) onStore();
        if (onRule && ! rules.empty()) onRule (rules.front());
    }
    juce::Rectangle<int> removeBox (int i) const { return { getWidth() - 40, listY + (i - first) * rowHigh + 3, 24, 24 }; }
    juce::Rectangle<int> nameChip (int i) const { return { getWidth() - 226, listY + (i - first) * rowHigh + 3, 86, 24 }; }
    juce::Rectangle<int> tagChip (int i) const { return { getWidth() - 134, listY + (i - first) * rowHigh + 3, 86, 24 }; }
    juce::Rectangle<int> swatch (int i) const { return { 16 + i * 38, 192, 30, 30 }; }
    juce::Rectangle<int> keyBox (int i) const { return { 16 + i * 38, 68, 30, 52 }; }
    void resized() override
    {
        input.setBounds (16, 144, getWidth() - 130, 34);
        placeholder();
        pick.setBounds (getWidth() - 16 - 90, 144, 90, 34);
        accept.setBounds (getWidth() - 16 - 62, 192, 62, 30);
        done.setBounds (getWidth() - 16 - 100, getHeight() - 48, 100, 34);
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
        g.drawText ("Colores", 16, 14, 200, 24, juce::Justification::centredLeft);
        g.setColour (muted);
        g.setFont (font (12.0f));
        g.drawText (waiting >= 0 ? tr8 ("Pulsa un n\xc3\xbamero del 1 al 9 (Supr lo quita)")
                                 : tr8 ("Teclas: clic en un color para darle un n\xc3\xbamero. 0 = Sin color."),
                    16, 44, getWidth() - 32, 20, juce::Justification::centredLeft);
        for (int i = 0; i < 9; ++i)
        {
            const auto area = keyBox (i);
            g.setColour (juce::Colour (palette[i]));
            g.fillEllipse (area.withHeight (30).toFloat().reduced (2.0f));
            const auto box = area.withTrimmedTop (32).toFloat();
            g.setColour (panel);
            g.fillRoundedRectangle (box, 5.0f);
            g.setColour (i == waiting ? accent : edge);
            g.drawRoundedRectangle (box, 5.0f, 1.0f);
            g.setColour (keys[i] > 0 ? fg : muted);
            g.drawText (i == waiting ? juce::String ("?") : keys[i] > 0 ? juce::String (keys[i]) : tr8 ("\xe2\x80\x93"),
                        box.toNearestInt(), juce::Justification::centred);
        }
        {
            const auto area = keyBox (9);
            drawNoColour (g, area.withHeight (30).toFloat().reduced (2.0f));
            const auto box = area.withTrimmedTop (32).toFloat();
            g.setColour (panel);
            g.fillRoundedRectangle (box, 5.0f);
            g.setColour (edge);
            g.drawRoundedRectangle (box, 5.0f, 1.0f);
            g.setColour (fg);
            g.drawText ("0", box.toNearestInt(), juce::Justification::centred);
            g.setColour (muted);
            g.drawText ("Sin color", area.getRight() + 8, area.getY(), 60, 30, juce::Justification::centredLeft);
        }
        g.setColour (line);
        g.fillRect (16, 128, getWidth() - 32, 1);
        for (int i = 0; i < 10; ++i)
        {
            if (i < 9)
            {
                g.setColour (juce::Colour (palette[i]));
                g.fillEllipse (swatch (i).toFloat().reduced (2.0f));
            }
            else drawNoColour (g, swatch (i).toFloat().reduced (2.0f));
            if (i == chosen)
            {
                g.setColour (juce::Colours::white);
                g.drawEllipse (swatch (i).toFloat().reduced (1.0f), 2.0f);
            }
        }
        g.setColour (line);
        g.fillRect (16, listY - 8, getWidth() - 32, 1);
        g.setFont (font (13.0f));
        if (rules.empty())
        {
            g.setColour (muted);
            g.drawText (tr8 ("Todav\xc3\xad""a no hay colores asignados"), 16, listY, getWidth() - 32, rowHigh, juce::Justification::centredLeft);
        }
        for (int i = first; i < juce::jmin ((int) rules.size(), first + shown); ++i)
        {
            const int y = listY + (i - first) * rowHigh;
            const auto& rule = rules[(size_t) i];
            if (rule.colour == "none") drawNoColour (g, { 18.0f, (float) y + 7.0f, 16.0f, 16.0f });
            else
            {
                g.setColour (colourFromText (rule.colour));
                g.fillEllipse (18.0f, (float) y + 7.0f, 16.0f, 16.0f);
            }
            g.setColour (fg);
            g.drawText (rule.text, 44, y, getWidth() - 278, rowHigh, juce::Justification::centredLeft);
            auto chip = [&g] (juce::Rectangle<int> area, const char* label, bool on)
            {
                if (on)
                {
                    g.setColour (panel);
                    g.fillRoundedRectangle (area.toFloat(), 8.0f);
                }
                g.setColour (on ? edge : edge.withAlpha (0.5f));
                g.drawRoundedRectangle (area.toFloat(), 8.0f, 1.0f);
                g.setColour (on ? fg : muted.withAlpha (0.45f));
                g.drawText (label, area.withTrimmedLeft (8), juce::Justification::centredLeft);
                g.setColour (on ? muted : accent);
                g.drawText (on ? tr8 ("\xe2\x9c\x95") : juce::String ("+"), area.removeFromRight (22), juce::Justification::centred);
            };
            chip (nameChip (i), "Nombre", rule.name);
            chip (tagChip (i), "Etiqueta", rule.tag);
            g.setColour (panel);
            g.fillEllipse (removeBox (i).toFloat());
            g.setColour (edge);
            g.drawEllipse (removeBox (i).toFloat().reduced (0.5f), 1.0f);
            g.setColour (fg);
            g.drawText (tr8 ("\xe2\x9c\x95"), removeBox (i), juce::Justification::centred);
        }
        if ((int) rules.size() > shown)
        {
            g.setColour (muted);
            g.drawText (tr8 ("Rueda del rat\xc3\xb3n para ver m\xc3\xa1s"), 16, getHeight() - 42, 220, 22, juce::Justification::centredLeft);
        }
    }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& wheel) override
    {
        first = juce::jlimit (0, juce::jmax (0, (int) rules.size() - shown), first + (wheel.deltaY < 0 ? 1 : -1));
        repaint();
    }
    bool keyPressed (const juce::KeyPress& key) override
    {
        if (waiting < 0)
        {
            if (key == juce::KeyPress::escapeKey && onClose) onClose();
            return true;
        }
        const int code = key.getKeyCode(), digit = digitOf (key);
        const int number = digit > 0 ? digit : 0;
        const bool remove = code == juce::KeyPress::deleteKey || code == juce::KeyPress::backspaceKey;
        if (number > 0 || remove)
        {
            if (number > 0)
                for (auto& k : keys)
                    if (k == number) k = 0;    // un numero, un color
            keys[waiting] = number;
            if (onStore) onStore();
        }
        if (number > 0 || remove || code == juce::KeyPress::escapeKey) waiting = -1;
        repaint();
        return true;
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        waiting = -1;
        for (int i = 0; i < 9; ++i)
            if (keyBox (i).contains (e.getPosition())) { waiting = i; grabKeyboardFocus(); repaint(); return; }
        repaint();
        for (int i = 0; i < 10; ++i)
            if (swatch (i).contains (e.getPosition())) { chosen = i; repaint(); return; }
        if (e.y < listY || e.y >= listY + shown * rowHigh) return;
        const int i = first + (e.y - listY) / rowHigh;
        if (i >= (int) rules.size()) return;
        if (removeBox (i).contains (e.getPosition()))
        {
            rules.erase (rules.begin() + i);
            first = juce::jlimit (0, juce::jmax (0, (int) rules.size() - shown), first);
            repaint();
            if (onStore) onStore();
            return;
        }
        auto& rule = rules[(size_t) i];
        // desactivado: cualquier clic lo vuelve a activar; activado: la X lo desactiva
        const bool onName = nameChip (i).contains (e.getPosition()), onTag = tagChip (i).contains (e.getPosition());
        const bool onCross = e.x >= (onName ? nameChip (i) : tagChip (i)).getRight() - 26;
        if ((onName && (! rule.name || onCross)) || (onTag && (! rule.tag || onCross)))
        {
            if (onName) rule.name = ! rule.name;
            if (onTag) rule.tag = ! rule.tag;
            if (! rule.name && ! rule.tag) rules.erase (rules.begin() + i);
            first = juce::jlimit (0, juce::jmax (0, (int) rules.size() - shown), first);
            const auto changed = i < (int) rules.size() ? rules[(size_t) i] : ColourRule();
            repaint();
            if (onStore) onStore();
            if (onRule && changed.text.isNotEmpty()) onRule (changed);
            return;
        }
        // clic en una regla: se carga arriba para cambiarla
        chosen = 9;
        for (int c = 0; c < 9; ++c)
            if (rule.colour == colourText (c)) chosen = c;
        input.setText (rule.text);
        repaint();
    }
};

// El numero de elegidos: un clic quita la seleccion
struct CountLabel : juce::Label
{
    std::function<void()> onClick;
    void mouseUp (const juce::MouseEvent&) override { if (onClick) onClick(); }
};

// ---------- atajos de teclado ----------
struct Action { const char* id; const char* title; int code; int mods; const char* area = nullptr; };   // area = titulo que empieza aqui
const Action actions[] = {
    { "meta", "Mostrar u ocultar Datos", 'M', 0, "Mostrar u ocultar" },
    { "folders", "Mostrar u ocultar Carpetas", 'C', 0 },
    { "player", "Mostrar u ocultar el reproductor", 'P', 0 },
    { "info", "Mostrar u ocultar informaci\xc3\xb3n", 'I', 0 },
    { "chips", "Mostrar u ocultar b\xc3\xbasquedas", 'B', 0 },
    { "similar", "Mostrar u ocultar Similares", 'S', 0 },
    { "count", "Mostrar u ocultar seleccionados", 0, 0 },
    { "play", "Reproducir o detener", ' ', 0, "Reproductor y pack" },
    { "pack", "Desplegar o cerrar el pack", 'D', 0 },
    { "search", "Buscar", 'F', juce::ModifierKeys::commandModifier, "B\xc3\xbasqueda y filtros" },
    { "onlyfav", "Ver solo favoritos", 0, 0 },
    { "loop", "Filtro Loop", 'L', 0 },
    { "shot", "Filtro One Shot", 'O', 0 },
    { "clear", "Quitar todos los filtros", 0, 0 },
    { "color1", "Ver solo el color 1", '1', juce::ModifierKeys::commandModifier, "Ver por color" },
    { "color2", "Ver solo el color 2", '2', juce::ModifierKeys::commandModifier },
    { "color3", "Ver solo el color 3", '3', juce::ModifierKeys::commandModifier },
    { "color4", "Ver solo el color 4", '4', juce::ModifierKeys::commandModifier },
    { "color5", "Ver solo el color 5", '5', juce::ModifierKeys::commandModifier },
    { "color6", "Ver solo el color 6", '6', juce::ModifierKeys::commandModifier },
    { "color7", "Ver solo el color 7", '7', juce::ModifierKeys::commandModifier },
    { "color8", "Ver solo el color 8", '8', juce::ModifierKeys::commandModifier },
    { "color9", "Ver solo el color 9", '9', juce::ModifierKeys::commandModifier },
    { "grouping", "Agrupar packs", 0, 0, "Ajustes" },
    { "producer", "Ocultar productor", 0, 0 },
    { "swap", "Intercambiar similares", 0, 0 },
    { "favourite", "Marcar o quitar favorito", 'F', 0, "Sonidos" },
    { "rename", "Renombrar sonidos", 'R', 0 },
    { "fastname", "Cambiar nombre r\xc3\xa1pido", 'N', 0 },
    { "preview", "Escuchar al renombrar", '|', 0 },
    { "open", "Abrir ubicaci\xc3\xb3n", 'A', 0 },
    { "delete", "Eliminar sample", juce::KeyPress::deleteKey, 0 },
    { "add", "Agregar carpeta", 0, 0 },
    { "newfolder", "Nueva carpeta", 'N', juce::ModifierKeys::commandModifier | juce::ModifierKeys::shiftModifier },
    { "refresh", "Actualizar", juce::KeyPress::F5Key, 0 },
    { "settings", "Abrir Ajustes", 0, 0, "Programa" },
    { "undo", "Deshacer", 'Z', juce::ModifierKeys::commandModifier },
    { "redo", "Rehacer", 'Y', juce::ModifierKeys::commandModifier } };
constexpr int numActions = (int) (sizeof (actions) / sizeof (actions[0]));

struct Shortcut
{
    int code = 0, mods = 0;
    static Shortcut of (const juce::KeyPress& key)
    {
        const int wanted = juce::ModifierKeys::commandModifier | juce::ModifierKeys::shiftModifier | juce::ModifierKeys::altModifier;
        // Solo se pasan a mayuscula las letras: en Windows, hacerlo con el teclado numerico o las F lo convertia en una letra
        int code = key.getKeyCode();
        const int digit = digitOf (key);
        if (digit >= 0) code = '0' + digit;
        else if (code < 256) code = (int) juce::CharacterFunctions::toUpperCase ((juce::juce_wchar) code);
        return { code, key.getModifiers().getRawFlags() & wanted };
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
        if (code == juce::KeyPress::deleteKey) return s + "Supr";
        if (code > 32 && code < 256) return s + juce::String::charToString ((juce::juce_wchar) code);
        return s + juce::KeyPress (code).getTextDescription().toUpperCase();
    }
};

struct ShortcutCard : juce::Component
{
    static constexpr int most = 3, chipsX = 224, chipStep = 92;
    std::vector<Shortcut> keys[numActions];
    int waiting = -1, slot = 0, scroll = 0;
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
            for (int i = 0; i < numActions; ++i)
            {
                keys[i].clear();
                if (actions[i].code != 0) keys[i].push_back ({ actions[i].code, actions[i].mods });
            }
            waiting = -1;
            if (onStore) onStore();
            repaint();
        };
    }
    juce::Rectangle<int> row (int i) const
    {
        int areas = 0;
        for (int k = 0; k <= i; ++k) if (actions[k].area != nullptr) ++areas;
        return { 16, 46 + i * 22 + areas * 22 - scroll, getWidth() - 32, 21 };
    }
    static int wantedHeight()
    {
        int areas = 0;
        for (auto& a : actions) if (a.area != nullptr) ++areas;
        return 46 + (numActions + areas) * 22 + 60;
    }
    juce::Rectangle<int> view() const { return { 0, 42, getWidth(), getHeight() - 42 - 56 }; }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& wheel) override
    {
        const int most_ = juce::jmax (0, wantedHeight() - getHeight());
        scroll = juce::jlimit (0, most_, scroll + (wheel.deltaY < 0 ? 66 : -66));
        repaint();
    }
    juce::Rectangle<int> chip (int i, int k) const { return { 16 + chipsX + k * chipStep, row (i).getY() + 1, 88, 19 }; }
    // el "+" para agregar otra tecla a la accion
    juce::Rectangle<int> plus (int i) const
    {
        const int n = (int) keys[i].size();
        return n == 0 ? chip (i, 0) : chip (i, n).withWidth (26);
    }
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
        g.drawText (tr8 ("+ agrega una tecla. \xe2\x9c\x95 la quita."), 100, 14, getWidth() - 116, 24, juce::Justification::centredRight);
        if (wantedHeight() > getHeight())
            g.drawText (tr8 ("Rueda del rat\xc3\xb3n para ver m\xc3\xa1s"), 16, getHeight() - 42, 220, 22, juce::Justification::centredLeft);
        g.reduceClipRegion (view());
        g.setFont (font (13.0f));
        auto box = [&g] (juce::Rectangle<int> area, bool active)
        {
            g.setColour (panel);
            g.fillRoundedRectangle (area.toFloat(), 6.0f);
            g.setColour (active ? accent : edge);
            g.drawRoundedRectangle (area.toFloat(), 6.0f, 1.0f);
        };
        for (int i = 0; i < numActions; ++i)
        {
            if (actions[i].area != nullptr)
            {
                const auto head = row (i).translated (0, -22);
                g.setColour (accent);
                g.setFont (font (12.0f, true));
                g.drawText (tr8 (actions[i].area), head, juce::Justification::centredLeft);
                g.setColour (line);
                g.fillRect (head.getX(), head.getBottom() - 1, head.getWidth(), 1);
                g.setFont (font (13.0f));
            }
            g.setColour (fg);
            g.drawText (tr8 (actions[i].title), row (i).withWidth (chipsX - 6), juce::Justification::centredLeft);
            const int n = (int) keys[i].size();
            for (int k = 0; k < n; ++k)
            {
                auto area = chip (i, k);
                const bool active = i == waiting && k == slot;
                box (area, active);
                g.setColour (muted);
                g.drawText (tr8 ("\xe2\x9c\x95"), area.removeFromRight (20), juce::Justification::centred);
                g.setColour (active ? accent : fg);
                g.drawFittedText (active ? tr8 ("Pulsa\xe2\x80\xa6") : keys[i][(size_t) k].text(), area.withTrimmedLeft (4),
                                  juce::Justification::centred, 1, 0.7f);
            }
            if (n >= most) continue;
            const bool active = i == waiting && slot == n;
            box (plus (i), active);
            g.setColour (active ? accent : muted);
            g.drawText (active ? tr8 (n == 0 ? "Pulsa una tecla\xe2\x80\xa6" : "\xe2\x80\xa6") : juce::String (n == 0 ? "Sin tecla  +" : "+"),
                        plus (i), juce::Justification::centred);
        }
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        waiting = -1;
        if (! view().contains (e.getPosition())) { repaint(); return; }
        for (int i = 0; i < numActions; ++i)
        {
            const int n = (int) keys[i].size();
            for (int k = 0; k < n; ++k)
            {
                if (! chip (i, k).contains (e.getPosition())) continue;
                if (e.x >= chip (i, k).getRight() - 20)
                {
                    keys[i].erase (keys[i].begin() + k);
                    if (onStore) onStore();
                }
                else { waiting = i; slot = k; }
                repaint();
                grabKeyboardFocus();
                return;
            }
            if (n < most && plus (i).contains (e.getPosition())) { waiting = i; slot = n; }
        }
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
            auto& mine = keys[waiting];
            // En las demas acciones Supr quita la tecla; en "Eliminar sample" es una tecla que se puede elegir
            const bool deleting = juce::String (actions[waiting].id) == "delete";
            if (! deleting && (code == juce::KeyPress::deleteKey || code == juce::KeyPress::backspaceKey))
            {
                if (slot < (int) mine.size()) mine.erase (mine.begin() + slot);
            }
            else
            {
                const auto wanted = Shortcut::of (key);
                if (std::find (mine.begin(), mine.end(), wanted) == mine.end())
                {
                    for (auto& list : keys)   // una tecla solo hace una cosa
                        list.erase (std::remove (list.begin(), list.end(), wanted), list.end());
                    if (slot < (int) mine.size()) mine[(size_t) slot] = wanted;
                    else mine.push_back (wanted);
                }
            }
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

// Las sugerencias de cada dato: agregar, cambiar, ordenar y quitar
struct DataCard : juce::Component
{
    std::function<juce::StringArray (int)> get;
    std::function<void (int, juce::StringArray)> put;
    std::function<void (bool)> onRecent;
    std::function<void()> onClose;
    bool recent = false;
    int field = 0, first = 0, editing = -1;
    static constexpr int listY = 134, rowHigh = 30, shown = 11;
    juce::TextEditor input;
    Pill accept { "Agregar" }, sortAll { "Ordenar A-Z" }, done { "Cerrar" };
    juce::OwnedArray<Pill> tabs;
    juce::StringArray moved;   // la lista mientras se arrastra una fila
    int held = -1;
    bool sliding = false;

    DataCard()
    {
        input.setFont (font (14.0f));
        input.setJustification (juce::Justification::centredLeft);
        input.setIndents (12, 0);
        addAndMakeVisible (input);
        for (auto* b : { &accept, &sortAll, &done }) addAndMakeVisible (b);
        for (auto* b : { &accept, &done }) { b->look (accent, juce::Colours::transparentBlack, juce::Colour (0xff0c1f1a)); b->bold = true; }
        for (int i = 0; i < numFields; ++i)
        {
            auto* tab = tabs.add (new Pill (fieldTitles[i]));
            tab->onClick = [this, i] { field = i; first = 0; stopEditing(); };
            addAndMakeVisible (tab);
        }
        accept.onClick = [this] { store(); };
        input.onReturnKey = [this] { store(); };
        input.onEscapeKey = [this] { if (editing >= 0) stopEditing(); else if (onClose) onClose(); };
        sortAll.onClick = [this]
        {
            auto list = items();
            list.sortNatural();
            put (field, list);
            stopEditing();
        };
        done.onClick = [this] { if (onClose) onClose(); };
    }
    juce::StringArray items() const { return get ? get (field) : juce::StringArray(); }
    void stopEditing()
    {
        editing = -1;
        input.clear();
        accept.setButtonText ("Agregar");
        input.setTextToShowWhenEmpty (juce::String ("Nueva sugerencia de ") + fieldTitles[field], muted);
        for (int i = 0; i < numFields; ++i)
            tabs[i]->look (i == field ? juce::Colour (0xff173a33) : panel, i == field ? accent : edge, fg);
        input.repaint();
        repaint();
    }
    void store()
    {
        const auto text = input.getText().trim().removeCharacters ("\t");
        if (text.isEmpty()) return;
        auto list = items();
        if (editing >= 0 && editing < list.size()) list.set (editing, text);
        else if (! list.contains (text, true))
        {
            list.add (text);
            first = juce::jmax (0, list.size() - shown);
        }
        put (field, list);
        stopEditing();
    }
    void resized() override
    {
        for (int i = 0; i < numFields; ++i) tabs[i]->setBounds (16 + i * 76, 46, 73, 28);
        input.setBounds (16, 86, getWidth() - 32 - 210, 34);
        accept.setBounds (input.getRight() + 8, 86, 90, 34);
        sortAll.setBounds (accept.getRight() + 8, 86, 104, 34);
        done.setBounds (getWidth() - 16 - 100, getHeight() - 46, 100, 34);
        stopEditing();
    }
    juce::Rectangle<int> row (int i) const { return { 16, listY + (i - first) * rowHigh, getWidth() - 32, rowHigh }; }
    juce::Rectangle<int> recentBox() const { return { 16, getHeight() - 46, 130, 34 }; }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (hover);
        g.fillRoundedRectangle (r, 16.0f);
        g.setColour (edge);
        g.drawRoundedRectangle (r, 16.0f, 1.0f);
        g.setColour (fg);
        g.setFont (font (15.0f, true));
        g.drawText ("Datos", 16, 14, 100, 24, juce::Justification::centredLeft);
        g.setColour (muted);
        g.setFont (font (12.0f));
        g.drawText (tr8 ("Salen con clic derecho sobre cada dato. Clic en una para cambiarla."), 80, 14, getWidth() - 96, 24,
                    juce::Justification::centredRight);
        g.setFont (font (13.0f));
        const auto list = sliding ? moved : items();
        if (list.isEmpty()) g.drawText (tr8 ("Todav\xc3\xad""a no hay sugerencias"), row (first), juce::Justification::centredLeft);
        for (int i = first; i < juce::jmin (list.size(), first + shown); ++i)
        {
            auto area = row (i);
            g.setColour (line);
            g.fillRect (area.getX(), area.getBottom() - 1, area.getWidth(), 1);
            const bool lifted = sliding && i == held;
            if (lifted)
            {
                g.setColour (selectedRow);
                g.fillRoundedRectangle (area.toFloat().reduced (0, 1.0f), 6.0f);
            }
            g.setColour (lifted ? accent : muted);
            g.drawText (tr8 ("\xe2\x9c\x95"), area.removeFromRight (30), juce::Justification::centred);
            auto grip = area.removeFromRight (30);
            for (int k = -1; k <= 1; ++k) g.fillRect (grip.getCentreX() - 6, grip.getCentreY() + k * 4 - 1, 12, 2);
            area.removeFromLeft (8);
            g.setColour (i == editing || lifted ? accent : fg);
            g.drawText (list[i], area, juce::Justification::centredLeft);
        }
        drawCheckbox (g, { 16.0f, (float) getHeight() - 40.0f, 22.0f, 22.0f }, recent);
        g.setColour (fg);
        g.drawText ("Recientes", 46, getHeight() - 46, 100, 34, juce::Justification::centredLeft);
        g.setColour (muted);
        g.setFont (font (12.0f));
        g.drawText ("Lo que uses sale primero", 140, getHeight() - 46, 220, 34, juce::Justification::centredLeft);
    }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& wheel) override
    {
        first = juce::jlimit (0, juce::jmax (0, items().size() - shown), first + (wheel.deltaY < 0 ? 1 : -1));
        repaint();
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        held = -1;
        sliding = false;
        if (e.y < listY || e.y >= listY + shown * rowHigh || e.x >= getWidth() - 46) return;
        const int i = first + (e.y - listY) / rowHigh;
        if (i < items().size()) held = i;
    }
    // Mantener pulsado y arrastrar hacia arriba o abajo cambia el orden
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (held < 0 || (! sliding && std::abs (e.getDistanceFromDragStartY()) < 6)) return;
        if (! sliding)
        {
            stopEditing();
            moved = items();
            sliding = true;
        }
        if (e.y < listY) first = juce::jmax (0, first - 1);
        if (e.y >= listY + shown * rowHigh) first = juce::jmin (juce::jmax (0, moved.size() - shown), first + 1);
        const int to = juce::jlimit (0, moved.size() - 1, first + juce::jlimit (0, shown - 1, (e.y - listY) / rowHigh));
        if (to != held)
        {
            moved.move (held, to);
            held = to;
        }
        repaint();
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (sliding)
        {
            sliding = false;
            held = -1;
            put (field, moved);
            stopEditing();
            return;
        }
        held = -1;
        if (recentBox().contains (e.getPosition()))
        {
            recent = ! recent;
            if (onRecent) onRecent (recent);
            repaint();
            return;
        }
        if (e.y < listY || e.y >= listY + shown * rowHigh) return;
        const int i = first + (e.y - listY) / rowHigh;
        auto list = items();
        if (i >= list.size()) return;
        const int fromRight = getWidth() - 16 - e.x;
        if (fromRight >= 30)
        {
            stopEditing();
            editing = i;
            input.setText (list[i], false);
            accept.setButtonText ("Guardar");
            input.grabKeyboardFocus();
            repaint();
            return;
        }
        list.remove (i);
        put (field, list);
        first = juce::jlimit (0, juce::jmax (0, list.size() - shown), first);
        stopEditing();
    }
};

struct ModesCard : juce::Component
{
    juce::String names[2];
    int mode = 0;
    std::function<void (int)> onPick, onRename;
    juce::Rectangle<int> row (int i) const { return { 16, 50 + i * 46, getWidth() - 32, 40 }; }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (hover);
        g.fillRoundedRectangle (r, 16.0f);
        g.setColour (edge);
        g.drawRoundedRectangle (r, 16.0f, 1.0f);
        g.setColour (fg);
        g.setFont (font (15.0f, true));
        g.drawText ("Modos", 16, 14, 100, 24, juce::Justification::centredLeft);
        g.setColour (muted);
        g.setFont (font (12.0f));
        g.drawText (tr8 ("\xe2\x9c\x8e cambia el nombre"), 100, 14, getWidth() - 116, 24, juce::Justification::centredRight);
        g.setFont (font (14.0f));
        for (int i = 0; i < 2; ++i)
        {
            auto area = row (i);
            g.setColour (panel);
            g.fillRoundedRectangle (area.toFloat(), 10.0f);
            g.setColour (i == mode ? accent : edge);
            g.drawRoundedRectangle (area.toFloat(), 10.0f, 1.0f);
            g.drawEllipse ((float) area.getX() + 12, (float) area.getY() + 12, 16.0f, 16.0f, 1.5f);
            if (i == mode) g.fillEllipse ((float) area.getX() + 16, (float) area.getY() + 16, 8.0f, 8.0f);
            g.setColour (muted);
            g.drawText (tr8 ("\xe2\x9c\x8e"), area.removeFromRight (40), juce::Justification::centred);
            g.setColour (fg);
            g.drawText (names[i], area.withTrimmedLeft (40), juce::Justification::centredLeft);
        }
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        for (int i = 0; i < 2; ++i)
            if (row (i).contains (e.getPosition()))
            {
                const auto call = e.x >= row (i).getRight() - 40 ? onRename : onPick;
                if (call) call (i);
                return;
            }
    }
};

struct ColumnCard : juce::Component
{
    bool visible[numFields] = {};
    std::function<void (int)> onToggle;
    std::function<void()> onClose;
    int count = numFields;   // en Modo Daw solo Nombre
    bool panels = false;     // en Modo Daw: abrir Carpetas y Datos
    std::function<void (int)> onPanel;
    int closeAt() const { return 6 + (count + (panels ? 2 : 0)) * 44; }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (hover);
        g.fillRoundedRectangle (r, 8.0f);
        g.setColour (juce::Colour (0xff4a5061));
        g.drawRoundedRectangle (r, 8.0f, 1.0f);
        g.setFont (font (13.0f));
        for (int i = 0; i < count; ++i)
        {
            if (visible[i]) { g.setColour (accent); g.drawText (tr8 ("\xe2\x9c\x93"), 16, 6 + i * 44, 16, 44, juce::Justification::centredLeft); }
            g.setColour (fg);
            g.drawText (fieldTitles[i], 40, 6 + i * 44, getWidth() - 50, 44, juce::Justification::centredLeft);
        }
        if (panels)
        {
            g.setColour (fg);
            g.drawText ("Carpetas", 40, 6 + count * 44, getWidth() - 50, 44, juce::Justification::centredLeft);
            g.drawText ("Datos", 40, 6 + (count + 1) * 44, getWidth() - 50, 44, juce::Justification::centredLeft);
        }
        g.setColour (juce::Colour (0xff4a5061));
        g.fillRect (6, closeAt(), getWidth() - 12, 1);
        g.setColour (muted);
        g.drawText ("Cerrar", 0, closeAt() + 1, getWidth(), 43, juce::Justification::centred);
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        const int i = (e.y - 6) / 44;
        if (e.y >= closeAt()) { if (onClose) onClose(); }
        else if (i >= 0 && i < count) { if (onToggle) onToggle (i); }
        else if (panels && onPanel && i >= count) onPanel (i - count + 1);
    }
};

// Fila de colores de la misma paleta, para el menu de clic derecho
struct ColourRow : juce::PopupMenu::CustomComponent
{
    std::function<void (juce::String)> onPick;
    ColourRow() : juce::PopupMenu::CustomComponent (false) {}
    void getIdealSize (int& width, int& height) override { width = 11 * 28 + 24; height = 58; }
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
        drawNoColour (g, swatch (9).toFloat().reduced (1.0f));
        const auto a = swatch (10).toFloat().reduced (2.0f);
        g.setColour (muted);
        g.drawEllipse (a, 1.5f);
        g.drawText ("A", swatch (10), juce::Justification::centred);
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        for (int i = 0; i < 11; ++i)
            if (swatch (i).contains (e.getPosition()))
            {
                if (onPick) onPick (i < 10 ? colourText (i) : juce::String());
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
    return { { "Carpeta", "{Carpeta}" }, { "Nombre", "{Nombre}" }, { "Autor", "{Autor}" }, { "BPM", "{BPM}" },
             { "Nota", "{Nota}" }, { "Tipo", "{Tipo}" }, { "Comentario", "{Comentario}" }, { "Etiqueta", "{Etiqueta}" },
             { "01,02,03", "{num}" }, { juce::String::fromUTF8 ("\xc2\xb9,\xc2\xb2,\xc2\xb3"), "{sup}" } };
}

juce::String capitalised (const juce::String& s) { return s.substring (0, 1).toUpperCase() + s.substring (1); }

struct RenameCard : juce::Component
{
    std::vector<Sample> targets;   // en orden alfabetico
    juce::StringArray presets, history;
    std::vector<Option> options;
    NameFormat format;
    bool numbered = true, raised = false, advanced = false, adding = false;   // raised: con superindice
    int editingOption = -1, editingPreset = -1;
    std::function<void()> onStore, onClose;
    std::function<void (bool)> onTab;
    TabListener tabKeys;
    // Escuchar los sonidos elegidos, uno tras otro, mientras se piensa el nombre
    struct PreviewKeys : juce::KeyListener
    {
        std::function<bool (const juce::KeyPress&)> handle;
        bool keyPressed (const juce::KeyPress& key, juce::Component*) override { return handle && handle (key); }
    } previewKeys;
    std::vector<Shortcut> previewShortcuts;
    std::function<void (juce::File)> onPreview;
    Pill preview { "Escuchar" };
    int previewAt = -1;
    void playNext()
    {
        if (targets.empty()) return;
        previewAt = (previewAt + 1) % (int) targets.size();
        if (onPreview) onPreview (targets[(size_t) previewAt].file);
        if (targets.size() > 1) preview.setButtonText ("Escuchar " + juce::String (previewAt + 1) + "/" + juce::String ((int) targets.size()));
        repaint();
    }
    bool isPreviewKey (const juce::KeyPress& key) const
    {
        for (auto& k : previewShortcuts)
            if (k == Shortcut::of (key) || (k.code == '|' && key.getTextCharacter() == '|')) return true;
        return false;
    }
    juce::TextEditor name, start, newName, newText, optionName, optionText, presetText, find, replace;
    Pill cancel { "Cancelar" }, accept { "Renombrar" }, save, plus { "+" }, addOption { "Agregar" }, stopAdding { "Cancelar" },
         optionPick, optionSave { "Guardar" }, optionRemove { "Quitar" },
         presetPick, presetSave { "Guardar" }, presetRemove { "Quitar" },
         casePick, sepPick, digitsPick;
    juce::OwnedArray<Pill> tokens, presetChips, historyChips;
    static constexpr int mainWidth = 520, sideWidth_ = 360, cardHeight = 564, numberY = 184, superY = 212, maxOptions = 20;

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
        addAndMakeVisible (preview);
        preview.onClick = [this] { playNext(); name.grabKeyboardFocus(); };
        previewKeys.handle = [this] (const juce::KeyPress& key) { if (! isPreviewKey (key)) return false; playNext(); return true; };
        for (auto* box : { &name, &start, &newName, &newText, &find, &replace, &optionName, &optionText, &presetText })
            box->addKeyListener (&previewKeys);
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
        // Va donde esta el cursor, y los espacios se ponen solos
        const auto marked = name.getHighlightedRegion();
        if (at >= 0)
        {
            auto rest = text.substring (0, at) + text.substring (at + value.length());
            while (rest.contains ("  ")) rest = rest.replace ("  ", " ");
            name.setText (rest.trim(), false);
            name.moveCaretToEnd();
        }
        else if (marked.getLength() == text.length())
        {
            name.setText (text.trim().isEmpty() ? value : text.trimEnd() + " " + value, false);
            name.moveCaretToEnd();
        }
        else
        {
            const int from = marked.isEmpty() ? name.getCaretPosition() : marked.getStart();
            const int to = marked.isEmpty() ? from : marked.getEnd();
            const auto before = text.substring (0, from), after = text.substring (to);
            juce::String piece = value;
            if (before.isNotEmpty() && ! before.endsWithChar (' ')) piece = " " + piece;
            if (after.isNotEmpty() && ! after.startsWithChar (' ')) piece += " ";
            name.insertTextAtCaret (piece);
        }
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
        fill (presetChips, presets, 274);
        fill (historyChips, history, 360);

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
            { "{etiqueta}", s.tag }, { "{bpm}", s.bpm }, { "{nota}", s.key }, { "{autor}", s.author }, { "{tipo}", s.type },
            { "{comentario}", s.comment } };
        for (auto& v : values)
        {
            // Si un sonido no tiene ese dato, no queda un espacio de mas
            if (v.second.isEmpty())
                out = out.replace (juce::String (" ") + v.first, {}, true).replace (juce::String (v.first) + " ", {}, true);
            out = out.replace (v.first, v.second, true);
        }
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
            auto base = expand (s);
            if (base.isEmpty()) continue;
            // {num} y {sup}: el numero va donde esta escrito; cada archivo lleva el suyo, sin tope
            const bool placed = base.containsIgnoreCase ("{num}") || base.containsIgnoreCase ("{sup}");
            const auto ext = s.file.getFileExtension();
            auto to = s.file.getSiblingFile (base + ext);
            // Lo que va delante del numero: si otro archivo ya usa ese numero, se pasa al siguiente
            const int cutNum = base.indexOfIgnoreCase ("{num}"), cutSup = base.indexOfIgnoreCase ("{sup}");
            const int cutAt = cutSup >= 0 && (cutNum < 0 || cutSup < cutNum) ? cutSup : cutNum;
            const auto prefix = placed ? base.substring (0, cutAt) : juce::String();
            const auto siblings = prefix.trim().isEmpty() ? juce::Array<juce::File>()
                                  : s.file.getParentDirectory().findChildFiles (juce::File::findFiles, false);
            auto used = [&] (int n)
            {
                const auto wanted = prefix + (cutAt == cutSup ? superNumber (n) : juce::String (n).paddedLeft ('0', digits));
                for (auto& f : siblings)
                {
                    const auto stem = f.getFileNameWithoutExtension();
                    if (own.contains (f.getFullPathName(), true) || ! stem.startsWithIgnoreCase (wanted)) continue;
                    const auto after = stem[wanted.length()];
                    if (! juce::CharacterFunctions::isDigit (after) && superValue (after) < 0) return true;
                }
                return false;
            };
            if (placed || numbered || raised)
            {
                do
                {
                    const int n = number++;
                    const auto plain = juce::String (n).paddedLeft ('0', digits);
                    const auto text = placed ? base.replace ("{num}", plain, true).replace ("{sup}", superNumber (n), true)
                                             : raised ? base + superNumber (n) : base + format.sep() + plain;
                    to = s.file.getSiblingFile (text + ext);
                }
                while (used (number - 1) || taken.contains (to.getFullPathName(), true) || (to.exists() && ! own.contains (to.getFullPathName(), true)));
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
        preview.setBounds (mainWidth - 20 - 100, 12, 100, 28);
        newName.setBounds (20, 100, 130, 28);
        newText.setBounds (158, 100, 190, 28);
        addOption.setBounds (356, 100, 78, 28);
        stopAdding.setBounds (440, 100, 60, 28);
        stopAdding.textSize = 11.0f;
        start.setBounds (mainWidth - 20 - 70, numberY - 4, 70, 30);
        save.setBounds (mainWidth - 20 - 150, 244, 150, 26);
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
            if (numbered) raised = false;
            if (onStore) onStore();
            repaint();
        }
        if (e.x >= 20 && e.x < 340 && e.y >= superY && e.y < superY + 22)
        {
            raised = ! raised;
            if (raised) numbered = false;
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
        g.drawText (count == 0 ? juce::String ("Nombres")
                               : "Renombrar " + juce::String (count) + (count == 1 ? " sonido" : " sonidos"),
                    20, 16, mainWidth - 40, 24, juce::Justification::centredLeft);
        drawCheckbox (g, { 20.0f, (float) numberY, 22.0f, 22.0f }, numbered);
        g.setFont (font (13.0f));
        g.setColour (fg);
        g.drawText ("Numerar 01, 02, 03...", 50, numberY, 260, 22, juce::Justification::centredLeft);
        drawCheckbox (g, { 20.0f, (float) superY, 22.0f, 22.0f }, raised);
        g.setColour (fg);
        g.drawText (tr8 ("Numerar \xc2\xb9, \xc2\xb2, \xc2\xb3..."), 50, superY, 260, 22, juce::Justification::centredLeft);
        g.drawText ("Desde", mainWidth - 160, numberY, 62, 22, juce::Justification::centredRight);
        g.setColour (muted);
        g.drawText ("Mis patrones", 20, 247, 200, 20, juce::Justification::centredLeft);
        g.drawText ("Usados antes", 20, 336, 200, 20, juce::Justification::centredLeft);
        g.setFont (font (12.0f));
        if (adding) g.drawText ("Nombre del boton y lo que escribe al pulsarlo.", 20, 134, mainWidth - 40, 20, juce::Justification::centredLeft);
        if (presetChips.isEmpty()) g.drawText (tr8 ("Escribe un nombre arriba y pulsa \"Guardar este patr\xc3\xb3n\""), 20, 276, mainWidth - 40, 22, juce::Justification::centredLeft);
        if (historyChips.isEmpty()) g.drawText (tr8 ("Aqu\xc3\xad aparecer\xc3\xa1n los nombres que uses"), 20, 362, mainWidth - 40, 22, juce::Justification::centredLeft);
        g.setColour (line);
        g.fillRect (20, 422, mainWidth - 40, 1);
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
        g.drawText (preview, 20, 430, mainWidth - 40, 20, juce::Justification::centredLeft);
        g.drawText ("Cambia los archivos originales. Ctrl+Z deshace, TAB pasa al siguiente.", 20, 450, mainWidth - 40, 20,
                    juce::Justification::centredLeft);
        juce::StringArray active;
        if (format.textCase > 0) active.add (NameFormat::caseName (format.textCase));
        if (format.separator > 0) active.add (NameFormat::sepName (format.separator));
        if (format.find.isNotEmpty()) active.add ("cambia \"" + format.find + "\"");
        if (! active.isEmpty())
            g.drawText ("Formato activo: " + active.joinIntoString (", "), 20, 472, mainWidth - 40, 20, juce::Justification::centredLeft);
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

// "44.1 kHz, 24 bit, Estereo": la informacion original del archivo
juce::String audioInfo (const Sample& s)
{
    if (s.rate <= 0) return {};
    juce::String khz (s.rate / 1000.0, 3);
    khz = khz.trimCharactersAtEnd ("0").trimCharactersAtEnd (".") + " kHz";
    // "Wav, 44.1 kHz, 24 bit, Estereo"
    juce::String out = s.format.substring (0, 1) + s.format.substring (1).toLowerCase() + ", " + khz;
    if (s.format == "MP3" || s.format == "OGG")
    {
        if (s.kbps > 0) out << ", " << s.kbps << " kbps";
    }
    else if (s.bits > 0) out << ", " << s.bits << (s.floating ? " bit float" : " bit");
    if (s.channels == 1) out << ", Mono";
    else if (s.channels == 2) out << tr8 (", Est\xc3\xa9reo");
    else if (s.channels > 2) out << ", " << s.channels << " canales";
    return out;
}

struct BigWave : juce::Component
{
    bool info = true;
    Sample sample;
    double progress = 0;
    std::function<void (juce::File)> onMenu;
    BigWave() { setMouseCursor (juce::MouseCursor::DraggingHandCursor); }
    void mouseDown (const juce::MouseEvent& e) override { if (e.mods.isPopupMenu() && onMenu) onMenu (sample.file); }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        if (info)
        {
            g.setColour (muted);
            g.setFont (font (11.5f));
            g.drawText (audioInfo (sample), r.removeFromBottom (16.0f).toNearestInt(), juce::Justification::centredLeft, true);
            r.removeFromBottom (2.0f);
        }
        // la onda toma el color del sonido
        g.setColour (colourFor (sample));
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
    juce::StringArray folders;                 // carpetas y subcarpetas a la vista
    std::vector<int> depth, subs, opened;      // nivel, tiene subcarpetas, abierta
    std::vector<int> counts;                   // [0] = todos
    int chosen = 0, dropRow = -1;
    std::function<void (int)> onPick, onMenu, onToggle, onRemove;
    int getNumRows() override { return folders.size() + 1; }
    bool anySubs() const { return std::find (subs.begin(), subs.end(), 1) != subs.end(); }
    int indent (int row) const { return 10 + depth[(size_t) row - 1] * 14; }
    bool onArrow (int row, int x) const { return row > 0 && subs[(size_t) row - 1] && x >= indent (row) - 8 && x < indent (row) + 14; }
    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool) override
    {
        if (row > folders.size()) return;
        if (row == chosen) { g.setColour (hover); g.fillRoundedRectangle (0, 0, (float) w, (float) h - 4, 6); }
        if (row == dropRow) { g.setColour (accent); g.drawRoundedRectangle (1.0f, 1.0f, (float) w - 2, (float) h - 6, 6.0f, 2.0f); }
        int x = 10;
        if (row > 0)
        {
            x = indent (row) + (anySubs() ? 14 : 0);
            if (subs[(size_t) row - 1])
            {
                const float ax = (float) indent (row), ay = (float) (h - 4) * 0.5f;
                juce::Path arrow;
                if (opened[(size_t) row - 1]) arrow.addTriangle (ax, ay - 3, ax + 9, ay - 3, ax + 4.5f, ay + 4);
                else arrow.addTriangle (ax + 1, ay - 4.5f, ax + 8, ay, ax + 1, ay + 4.5f);
                g.setColour (muted);
                g.fillPath (arrow);
            }
        }
        g.setFont (font (13.0f));
        g.setColour (fg);
        g.drawText (row == 0 ? juce::String ("Todos") : juce::File (folders[row - 1]).getFileName(), x, 0, w - x - 44, h - 4,
                    juce::Justification::centredLeft);
        g.setColour (muted);
        if (row < (int) counts.size())
            g.drawText (juce::String (counts[(size_t) row]), w - 60, 0, 50, h - 4, juce::Justification::centredRight);
    }
    void listBoxItemClicked (int row, const juce::MouseEvent& e) override
    {
        if (row > folders.size()) return;
        if (e.mods.isPopupMenu()) { if (row > 0 && onMenu) onMenu (row); }
        else if (onArrow (row, e.x)) { if (onToggle) onToggle (row); }
        else if (onPick) onPick (row);
    }
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent& e) override
    {
        if (row > 0 && row <= folders.size() && ! onArrow (row, e.x) && onToggle) onToggle (row);
    }
    // Supr sobre la carpeta elegida: se quita de la lista, sin borrar nada
    void deleteKeyPressed (int) override { if (chosen > 0 && chosen <= folders.size() && onRemove) onRemove (chosen); }
};

// Solo el icono: volver a leer las carpetas
struct RefreshIcon : juce::Button
{
    RefreshIcon() : juce::Button ("Actualizar")
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setTooltip ("Actualizar");
        setWantsKeyboardFocus (false);
        setMouseClickGrabsKeyboardFocus (false);
    }
    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        const auto c = getLocalBounds().toFloat().getCentre();
        if (over || down) { g.setColour (hover); g.fillRoundedRectangle (getLocalBounds().toFloat(), 6.0f); }
        g.setColour (down ? accent : over ? fg : muted);
        juce::Path p;
        p.addCentredArc (c.x, c.y, 6.5f, 6.5f, 0.0f, juce::MathConstants<float>::halfPi * 1.25f, juce::MathConstants<float>::pi * 2.2f, true);
        g.strokePath (p, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        juce::Path head;
        const auto tip = p.getCurrentPosition();
        head.addTriangle (tip.x - 4.2f, tip.y - 1.2f, tip.x + 2.6f, tip.y - 3.6f, tip.x + 1.2f, tip.y + 3.4f);
        g.fillPath (head);
    }
};

// Panel de metadatos: imagen (clic o arrastrar) y datos editables
struct MetaPanel : juce::Component, juce::FileDragAndDropTarget
{
    bool titled = true;   // en la ventana del Modo Daw el titulo ya esta arriba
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
            cells[i].set (i == 0 ? sample.shown : fieldOf (sample, i), i == 0 ? sample.name : juce::String());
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
        if (titled) g.drawText ("Datos", 16, 16, 200, 18, juce::Justification::centredLeft);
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
            // igual que debajo del reproductor, hasta los kHz
            const juce::String value = audioInfo (sample).upToFirstOccurrenceOf ("kHz", true, false);
            g.drawText (value, 114, y, getWidth() - 130, 22, juce::Justification::centredLeft);
        });
        g.setColour (muted);
        g.drawText ("Doble clic en un dato para editarlo", 16, end + 6, getWidth() - 32, 22, juce::Justification::centredLeft);
    }
    void setImage (const juce::File& f) { if (has && f.existsAsFile() && onEdit) onEdit ("image", f.getFullPathName(), getTargets ? getTargets() : juce::StringArray()); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (! has || ! e.mods.isPopupMenu()) return;
        int hit = -1;
        forEachLine ([&] (int i, int y) { if (i >= 0 && e.y >= y && e.y < y + (i == 0 ? 32 : 26)) hit = i; });
        if (hit >= 0 && cells[hit].onRightClick)
        {
            const auto show = cells[hit].onRightClick;
            show();
        }
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (! has || e.mods.isPopupMenu() || ! imageArea().contains (e.getPosition())) return;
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
    bool narrow() const { return getHeight() > 80; }   // angosta: la onda va debajo
    juce::Rectangle<int> waveArea() const
    {
        if (narrow()) return { 12, 58, getWidth() - 24, 36 };
        return { 296, 10, juce::jmax (0, getWidth() - 308), 44 };
    }
    void paint (juce::Graphics& g) override
    {
        g.setColour (selected ? selectedRow : panel);
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 10.0f);
        g.setColour (accent);
        g.setFont (font (14.0f, true));
        g.drawText (juce::String (match) + " %", 68, 0, 48, 64, juce::Justification::centredLeft);
        g.setColour (fg);
        g.setFont (font (14.0f));
        const int textW = narrow() ? getWidth() - 136 : 160;
        g.drawText (s.shown, 124, 14, textW, 20, juce::Justification::centredLeft);
        const auto dot = tr8 (" \xc2\xb7 ");
        juce::String info;
        if (s.bpm.isNotEmpty()) info << s.bpm << dot;
        if (s.key.isNotEmpty()) info << s.key << dot;
        info << s.type;
        g.setColour (muted);
        g.setFont (font (12.0f));
        g.drawText (info, 124, 34, textW, 17, juce::Justification::centredLeft);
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
    bool narrow() const { return getWidth() < 700; }
    void layout (int width, int minHeight)
    {
        const bool small = width < 700;
        const int margin = small ? 16 : 32, columns = width < 940 ? 1 : 2;
        const int cardWidth = (width - 2 * margin - 8 * (columns - 1)) / columns;
        const int cardHeight = cardWidth < 440 ? 104 : 64, top = small ? 136 : 158;
        for (int i = 0; i < cards.size(); ++i)
            cards[i]->setBounds (margin + (i % columns) * (cardWidth + 8), top + (i / columns) * (cardHeight + 8), cardWidth, cardHeight);
        const int w = back.idealWidth();
        back.setBounds (small ? margin : width - margin - w, small ? 12 : 32, w, 44);
        setSize (width, juce::jmax (minHeight, top + ((cards.size() + columns - 1) / columns) * (cardHeight + 8) + 32));
    }
    void paint (juce::Graphics& g) override
    {
        g.fillAll (bg);
        g.setColour (fg);
        g.setFont (font (22.0f, true));
        const bool small = narrow();
        const int margin = small ? 16 : 32;
        if (small) g.setFont (font (17.0f, true));
        g.drawText ("Sonidos similares a " + reference.shown, margin, small ? 62 : 32, getWidth() - (small ? 32 : 320), small ? 28 : 44,
                    juce::Justification::centredLeft);
        const auto dot = tr8 (" \xc2\xb7 ");
        juce::String info ("Original: ");
        if (reference.bpm.isNotEmpty()) info << reference.bpm << " BPM" << dot;
        if (reference.key.isNotEmpty()) info << reference.key << dot;
        info << reference.type;
        g.setColour (muted);
        g.setFont (font (14.0f));
        g.drawText (info, margin, small ? 90 : 92, getWidth() - 2 * margin, 20, juce::Justification::centredLeft);
        g.drawText (juce::String (cards.size()) + " resultados. Arrastra la onda directo al DAW", margin, small ? 110 : 124, getWidth() - 2 * margin, 20,
                    juce::Justification::centredLeft);
    }
};

// Modo Daw: Carpetas o Datos tapan toda la ventana, como Similares
struct DawSheet : juce::Component
{
    juce::String name;
    Pill back { "Volver" };
    RefreshIcon refresh;
    juce::Viewport view;
    DawSheet()
    {
        addAndMakeVisible (back);
        addChildComponent (refresh);
        view.setScrollBarsShown (true, false);
        view.setWantsKeyboardFocus (false);
        addChildComponent (view);
    }
    ~DawSheet() override { view.setViewedComponent (nullptr, false); }
    juce::Rectangle<int> content() const { return getLocalBounds().withTrimmedTop (68); }
    void resized() override
    {
        back.setBounds (getWidth() - 16 - back.idealWidth(), 12, back.idealWidth(), 44);
        view.setBounds (content());
        refresh.setBounds (back.getX() - 44, 17, 34, 34);
    }
    void paint (juce::Graphics& g) override
    {
        g.fillAll (bg);
        g.setColour (fg);
        g.setFont (font (18.0f, true));
        g.drawText (name, 16, 12, getWidth() - 140, 44, juce::Justification::centredLeft);
        g.setColour (line);
        g.fillRect (0, 67, getWidth(), 1);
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

        addAndMakeVisible (title);
        title.onClick = [this] { if (title.rightClick) showSettings(); };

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
        addChildComponent (colourDots);
        colourDots.onPick = [this] (int n) { filterColour (n); };

        playButton.onClick = [this]
        {
            if (proc.transport.isPlaying()) proc.stop();
            else if (selected.isNotEmpty()) audition (selected);
        };
        addAndMakeVisible (playButton);

        folderModel.onPick = [this, weak = juce::Component::SafePointer<Editor> (this)] (int row)
        {
            folderModel.chosen = row;
            folderFilter = row == 0 ? juce::String() : folderModel.folders[row - 1];
            // En Modo Daw la ventana se cierra sola, dejando tiempo para un doble clic o un arrastre
            const int serial = ++pickSerial;
            if (dawPanel == 1)
                juce::Timer::callAfterDelay (450, [safe = weak, serial]
                {
                    if (safe != nullptr && serial == safe->pickSerial && safe->dawPanel == 1) safe->toggleDawPanel (1);
                });
            folderBox.repaint();
            refresh();
            if (dawPanel == 0) folderBox.grabKeyboardFocus();
        };
        folderModel.onToggle = [this] (int row) { toggleFolder (folderModel.folders[row - 1]); };
        folderModel.onRemove = [this, weak = juce::Component::SafePointer<Editor> (this)] (int row)
        {
            juce::MessageManager::callAsync ([safe = weak, path = folderModel.folders[row - 1]]
                                             { if (safe != nullptr) safe->removeFolderRow (path); });
        };
        folderModel.onMenu = [this] (int row)
        {
            selectFolder (row);
            folderBox.grabKeyboardFocus();
            showFolderMenu (row);
        };
        folderBox.addMouseListener (&folderDrag, true);
        folderDrag.owner = this;
        refreshButton.onClick = [this] { run ("refresh"); };
        sheet.refresh.onClick = [this] { run ("refresh"); };
        addAndMakeVisible (refreshButton);
        countHint.setFont (font (14.0f, true));
        countHint.setJustificationType (juce::Justification::centredRight);
        countHint.setColour (juce::Label::textColourId, fg);
        countHint.setMouseCursor (juce::MouseCursor::PointingHandCursor);
        countHint.onClick = [this]
        {
            lastColoured.clear();
            marked.clear();
            table.deselectAllRows();
            updateCount();
        };
        addChildComponent (countHint);
        gapKeys.handle = [this] (const juce::KeyPress& key)
        {
            if (navKey (key) || rangeKey (key)) return true;
            if (key == juce::KeyPress (juce::KeyPress::leftKey) && overlay == nullptr && similarTo.isEmpty())
                return packArrow (-1) || backToFolders();
            return false;
        };
        folderKeys.handle = [this] (const juce::KeyPress& key) { return folderKey (key); };
        folderBox.addKeyListener (&folderKeys);
        table.addKeyListener (&gapKeys);
        folderBox.setModel (&folderModel);
        folderBox.setRowHeight (48);
        folderBox.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
        addAndMakeVisible (folderBox);

        addAndMakeVisible (columnBar);
        columnBar.onMenu = [this] (int x) { showColumnMenu (x); };
        columnBar.onChange = [this] (bool done)
        {
            columnBar.repaint();
            table.updateContent();
            layoutRows();
            if (! done) return;
            juce::StringArray order, widths;
            for (int i = 0; i < numColumns; ++i)
            {
                order.add (juce::String (columnBar.layout.order[i]));
                widths.add (juce::String (columnBar.layout.width[i]));
            }
            proc.library.setSetting ("columnOrder", toVar (order));
            proc.library.setSetting ("columnWidths", toVar (widths));
            proc.library.setSetting ("starWidth", columnBar.layout.starWidth);
            proc.library.setSetting ("dawStarWidth", columnBar.layout.dawStar);
            proc.library.setSetting ("dawSoundWidth", columnBar.layout.dawSound);
        };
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
            meta.cells[i].onSide = [this, i] (int step)
            {
                if (! meta.cells[i].targets.isEmpty()) sideStep (meta.cells[i], meta.cells[i].targets[0], i, true, step);
                else sideStep (meta.cells[i], selected, i, true, step);
            };
            meta.cells[i].onRightClick = [this, i] { if (meta.has) showSuggestions (targetsFor (selected), i, true); };
        }
        meta.onEdit = [this] (juce::String field, juce::String value, juce::StringArray targets)
        {
            setFieldLater (targets.isEmpty() ? juce::StringArray (selected) : targets, field, value);
        };
        addChildComponent (meta);
        addAndMakeVisible (bigWave);
        bigWave.onMenu = [this] (juce::File f) { showFileMenu (f, false); };

        table.setMultipleSelectionEnabled (true);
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
        addChildComponent (sheet);
        sheet.back.onClick = [this] { toggleDawPanel (dawPanel); };

        proc.library.addChangeListener (this);
        setResizable (true, true);
        loadSettings();
        applyMode();
        reload();
        startTimerHz (30);
    }

    ~Editor() override
    {
        saveWindowSize();
        table.removeKeyListener (&gapKeys);
        folderBox.removeKeyListener (&folderKeys);
        folderBox.removeMouseListener (&folderDrag);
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
                if (! window->isUsingNativeTitleBar())
                {
                    // Con boton de maximizar, para usarlo en toda la pantalla
                    window->setTitleBarButtonsRequired (juce::DocumentWindow::allButtons, false);
                    window->setResizable (true, false);
                    window->setUsingNativeTitleBar (true);
                    if (auto* editor = dynamic_cast<Editor*> (safe.getComponent())) editor->restoreMaximised();
                }
            if (auto* editor = dynamic_cast<Editor*> (safe.getComponent()))
                if (editor->isShowing()) editor->table.grabKeyboardFocus();
        });
    }

    // ---------- ventana maximizada (solo el programa, no dentro del DAW) ----------
    juce::ResizableWindow* ownWindow() const
    {
        if (proc.wrapperType != juce::AudioProcessor::wrapperType_Standalone) return nullptr;
        return findParentComponentOfClass<juce::ResizableWindow>();
    }
    bool isMaximised() const
    {
        auto* window = ownWindow();
        return window != nullptr && window->isOnDesktop() && window->isFullScreen();
    }
    // Si se cerro maximizada, vuelve a abrir asi
    void restoreMaximised()
    {
        if (! (bool) proc.library.getSetting ("maximised", false)) return;
        juce::Timer::callAfterDelay (450, [safe = juce::Component::SafePointer<Editor> (this)]
        {
            if (safe == nullptr) return;
            if (auto* window = safe->ownWindow()) window->setFullScreen (true);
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
    void fileDragMove (const juce::StringArray&, int x, int y) override
    {
        folderModel.dropRow = folderRowAt ({ x, y });
        folderBox.repaint();
    }
    void fileDragExit (const juce::StringArray&) override
    {
        dropping = false;
        folderModel.dropRow = -1;
        folderBox.repaint();
        repaint();
    }
    // Sobre una carpeta (o sobre la lista de la carpeta elegida): los audios quedan dentro de ella
    void filesDropped (const juce::StringArray& files, int x, int y) override
    {
        dropping = false;
        folderModel.dropRow = -1;
        folderBox.repaint();
        repaint();
        const int row = folderRowAt ({ x, y });
        juce::String target;
        if (row > 0) target = folderModel.folders[row - 1];
        else if (folderFilter.isNotEmpty() && tableArea.contains (x, y)) target = folderFilter;
        if (target.isEmpty()) { proc.library.addPaths (files); return; }

        juce::StringArray ours, outside, other;
        for (auto& p : files)
        {
            bool known = false;
            for (auto& s : all) known = known || s.file == juce::File (p);
            if (known) ours.add (p);
            else if (juce::File (p).existsAsFile()) outside.add (p);
            else other.add (p);
        }
        if (! ours.isEmpty()) moveTo (ours, juce::File (target));
        if (! outside.isEmpty())
        {
            int failed = 0;
            proc.stop();
            proc.release();
            proc.library.bringInto (outside, juce::File (target), failed);
            if (failed > 0) message (tr8 ("No se pudieron mover algunos audios. Puede que est\xc3\xa9n abiertos en otro programa."));
        }
        if (! other.isEmpty()) proc.library.addPaths (other);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (bg);
        g.setColour (juce::Colour (headerColours[colour].back));
        g.fillRect (0, 0, getWidth(), headerHeight);
        g.setColour (bottomBg);
        const int left = showFolders && ! daw ? sideWidth : 0;
        const int footer = showPlayer ? bottomHeight : 0;
        g.fillRect (left, getHeight() - footer, getWidth() - left, footer);
        g.setColour (line);
        g.fillRect (left, getHeight() - footer, getWidth() - left, 1);
        if (! showFolders || daw) return;
        g.fillRect (sideWidth - 1, headerHeight, 1, getHeight() - headerHeight);
        g.setColour (muted);
        g.setFont (font (13.0f, true));
        g.drawText ("Carpetas", 16, headerHeight + 16, 160, 18, juce::Justification::centredLeft);
    }

    void paintOverChildren (juce::Graphics& g) override
    {
        if (rows.empty() && similarTo.isEmpty() && overlay == nullptr && dawPanel == 0)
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
        const bool keep = renameCard != nullptr || shortcutCard != nullptr || promptCard != nullptr || colourCard != nullptr
                          || dataCard != nullptr || modesCard != nullptr;
        if (! keep && ! makingRoom)
        {
            overlay.reset();
            settingsCard.reset();
            columnCard.reset();
        }

        auto r = getLocalBounds();

        auto top = juce::Rectangle<int> (16, 12, getWidth() - 32, 44);
        // El nombre ocupa solo lo que mide: el buscador empieza con la misma separacion que hay entre botones
        title.stacked = daw;
        title.setBounds (top.removeFromLeft (daw ? textWidth (font (17.0f, true), "Manager") + 2
                                                 : textWidth (font (18.0f, true), "Sample Manager") + 1));
        top.removeFromLeft (12);
        for (juce::Component* c : std::initializer_list<juce::Component*> { &metaButton, &foldersButton, &shotButton, &loopButton, &keyButton, &bpmButton })
            c->setVisible (! daw);
        headerExtra = 0;
        if (daw)
        {
            favButton.setBounds (top.removeFromRight (44));
            top.removeFromRight (12);
        }
        else
        {
            const int metaW = 28 + textWidth (font (13.0f), "Datos") + 2, foldersW = 28 + textWidth (font (13.0f), "Carpetas") + 2;
            const int buttons = metaW + foldersW + favButton.idealWidth() + shotButton.idealWidth() + loopButton.idealWidth()
                              + keyButton.idealWidth() + bpmButton.idealWidth() + 7 * 12;
            // Ventana angosta: los filtros pasan a una segunda fila
            const bool twoRows = top.getWidth() - buttons < 190;
            auto second = juce::Rectangle<int> (16, 62, getWidth() - 32, 44);
            auto& row = twoRows ? second : top;
            if (twoRows) headerExtra = 46;
            auto fromRight = [&row] (juce::Component& c, int w) { c.setBounds (row.removeFromRight (w)); row.removeFromRight (12); };
            fromRight (metaButton, metaW);
            fromRight (foldersButton, foldersW);
            fromRight (favButton, favButton.idealWidth());
            fromRight (shotButton, shotButton.idealWidth());
            fromRight (loopButton, loopButton.idealWidth());
            fromRight (keyButton, keyButton.idealWidth());
            fromRight (bpmButton, bpmButton.idealWidth());
        }
        search.setBounds (top);
        // "Similares" debajo de las casillas Carpetas y Datos, alineado con ellas
        similarButton.setBounds (foldersButton.getX(), 64 + headerExtra, metaButton.getRight() - foldersButton.getX(), 30);
        colourDots.setBounds (similarButton.getRight() - ColourDots::wide, similarButton.getY(), ColourDots::wide, 30);
        headerHeight = layoutChips();
        if (! showChips)
        {
            headerHeight = 66 + headerExtra;
            for (auto* b : chips) b->setVisible (false);
        }
        similarButton.setVisible (! daw && showChips && ! swapSimilar && ! rows.empty());
        colourDots.setVisible (! daw && showChips && swapSimilar);
        colourDots.chosen = colourFilter;
        r.removeFromTop (headerHeight);

        auto side = r.removeFromLeft (showFolders && ! daw ? sideWidth : 0);
        auto bottom = r.removeFromBottom (showPlayer ? bottomHeight : 0);
        playButton.setVisible (showPlayer);
        bigWave.setVisible (showPlayer);
        playButton.setBounds (bottom.getX() + 16, bottom.getY() + 22, 48, 48);
        bigWave.info = showInfo;
        bigWave.setBounds (bottom.getX() + 80, bottom.getY() + (showInfo ? 10 : 18), bottom.getWidth() - 96, showInfo ? 74 : 56);
        bigWave.repaint();
        side.removeFromTop (45);
        side = side.withTrimmedLeft (16).withTrimmedRight (17).withTrimmedBottom (12);
        const int foldersHeight = juce::jmin (folderModel.getNumRows() * 48, juce::jmax (48, side.getHeight() - 52));
        folderBox.setBounds (side.removeFromTop (foldersHeight));
        side.removeFromTop (4);
        addButton.setBounds (side.removeFromTop (44));
        folderBox.setVisible (showFolders && ! daw);
        addButton.setVisible (showFolders && ! daw);
        refreshButton.setBounds (sideWidth - 16 - 30, headerHeight + 10, 30, 30);
        refreshButton.setVisible (showFolders && ! daw);

        meta.setVisible (showMeta && ! daw && similarTo.isEmpty());
        if (showMeta && ! daw) meta.setBounds (r.removeFromRight (metaWidth));
        columnBar.setBounds (r.removeFromTop (columnsHeight));
        tableArea = r;
        layoutTable();
        updateLimits();

        layoutSheet();

        similarView.setBounds (getLocalBounds());
        similarView.setVisible (similarTo.isNotEmpty());
        if (similarTo.isNotEmpty()) {
            similarView.toFront (false);
            layoutSimilar();
        }
        if (overlay != nullptr)
        {
            overlay->setBounds (getLocalBounds());
            if (overlay->card != nullptr && keep)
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
        ++nav.serial;
        nav.pending = false;
        rangeSet.clear();
        pressedRow = row;
        pressedWasSelected = table.isRowSelected (row);
        dragging = externalDrag = false;
        const auto item = rows[(size_t) row];
        byMouse = true;
        if (! pressedWasSelected) table.selectRowsBasedOnModifierKeys (row, e.mods, false);
        byMouse = false;
        table.grabKeyboardFocus();
        if (e.mods.isPopupMenu())
        {
            // el menu de colores y renombrar es solo de la onda y del pack
            if (dynamic_cast<SoundCell*> (e.eventComponent) != nullptr) showFileMenu (item.s.file, true);
            return;
        }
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
                cell->openEditor();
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
        if (! folderBox.isShowing() || similarTo.isNotEmpty()) return -1;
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

    void applyMoves (const std::vector<Library::FileMove>& moves, bool renaming, const juce::NamedValueSet& extra = {})
    {
        proc.stop();
        proc.release();
        int failed = 0;
        const auto result = proc.library.moveFiles (moves, renaming, failed, extra);
        for (auto& m : moves)
            if (result.contains (m.to.getFullPathName())) followed[m.from.getFullPathName()] = m.to.getFullPathName();
        marked = result;
        if (! result.isEmpty()) selected = result[0];
        reload();
        warn (failed);
    }

    // ---------- colores por etiqueta y nombre ----------
    void loadRules()
    {
        rules.clear();
        for (auto& line : stored ("colorRules"))
        {
            const auto parts = juce::StringArray::fromTokens (line, "\t", "");
            if (parts.size() != 3) continue;
            const bool byName = parts[0] == "name";
            ColourRule* same = nullptr;
            for (auto& r : rules)
                if (r.text.equalsIgnoreCase (parts[1]) && r.colour == parts[2]) same = &r;
            if (same == nullptr) rules.push_back ({ parts[1], parts[2], byName, ! byName });
            else (byName ? same->name : same->tag) = true;
        }
    }

    // La etiqueta manda; si no, el texto mas largo que aparezca en el nombre
    juce::String ruleFor (const juce::String& tag, const juce::String& name) const
    {
        for (auto& r : rules)
            if (r.tag && tag.equalsIgnoreCase (r.text)) return r.colour;
        juce::String result;
        int best = 0;
        for (auto& r : rules)
            if (r.name && r.text.length() > best && name.containsIgnoreCase (r.text)) { result = r.colour; best = r.text.length(); }
        return result;
    }

    void showColours()
    {
        dropCards();
        colourCard = std::make_unique<ColourCard>();
        colourCard->rules = rules;
        for (int i = 0; i < 9; ++i) colourCard->keys[i] = colourKey (i);
        colourCard->getTags = [this] { return suggestions (tagField); };
        colourCard->setTags = [this] (juce::StringArray list) { storeSuggestions (tagField, list); };
        colourCard->onStore = [this]
        {
            juce::StringArray lines;
            for (auto& r : colourCard->rules)
            {
                if (r.name) lines.add ("name\t" + r.text + "\t" + r.colour);
                if (r.tag) lines.add ("tag\t" + r.text + "\t" + r.colour);
            }
            proc.library.setSetting ("colorRules", toVar (lines));
            juce::StringArray numbers;
            for (int k : colourCard->keys) numbers.add (juce::String (k));
            proc.library.setSetting ("colorKeys", toVar (numbers));
            loadRules();
            reload();
        };
        colourCard->onRule = [this] (ColourRule rule) { recolour (rule); };
        colourCard->onClose = [this] { closeMenus(); };
        colourCard->setSize (470, listYBottom());
        colourCard->setCentrePosition (getLocalBounds().getCentre());
        openOverlay (*colourCard);
    }
    // Quita el color puesto a mano a los sonidos que ya tienen esa etiqueta o nombre, para que mande la regla
    void recolour (const ColourRule& rule)
    {
        std::vector<Library::Change> changes;
        for (auto& sample : proc.library.snapshot())
        {
            if (sample.color.isEmpty() || sample.color == rule.colour) continue;
            const bool hit = (rule.tag && sample.tag.equalsIgnoreCase (rule.text))
                             || (rule.name && sample.name.containsIgnoreCase (rule.text));
            if (hit && ruleFor (sample.tag, sample.name) == rule.colour)
                changes.push_back ({ sample.file.getFullPathName(), "color", juce::String() });
        }
        if (changes.empty()) return;
        proc.stop();
        proc.release();
        warnTags (proc.library.edit (changes));
        reload();
    }
    static int listYBottom() { return ColourCard::listY + ColourCard::shown * ColourCard::rowHigh + 58; }

    // ---------- numeros que ponen color ----------
    int colourKey (int swatch) const
    {
        const auto saved = stored ("colorKeys");
        return saved.size() == 9 ? saved[swatch].getIntValue() : swatch + 1;
    }

    // El numero pone su color en los seleccionados (o lo deshace si ya lo tienen todos); el 0 es "sin color"
    bool colourByNumber (const juce::KeyPress& key)
    {
        if (key.getModifiers().isAnyModifierKeyDown()) return false;
        const int number = digitOf (key);
        if (number < 0) return false;

        juce::String colourName = number == 0 ? "none" : "";
        for (int i = 0; i < 9 && number > 0; ++i)
            if (colourKey (i) == number) colourName = colourText (i);
        if (colourName.isEmpty()) return false;

        const auto paths = current();
        if (paths.isEmpty()) return true;
        bool every = true;
        for (auto& s : all)
            if (paths.contains (s.file.getFullPathName())) every = every && s.color.equalsIgnoreCase (colourName);
        lastColoured.clear();
        setFieldLater (paths, "color", every ? juce::String() : colourName);
        return true;
    }

    // ---------- ajustes guardados ----------
    void loadSettings()
    {
        auto& library = proc.library;
        grouping = (bool) library.getSetting ("grouping", true);
        hideProducer = (bool) library.getSetting ("hideProducer", false);
        swapSimilar = (bool) library.getSetting ("swapSimilar", false);
        showCount = (bool) library.getSetting ("count", true);
        flatFolders = stored ("flatFolders");
        showMeta = (bool) library.getSetting ("meta", false);
        showFolders = (bool) library.getSetting ("folders", true);
        showChips = (bool) library.getSetting ("chips", true);
        showPlayer = (bool) library.getSetting ("player", true);
        showInfo = (bool) library.getSetting ("info", true);
        colour = juce::jlimit (0, 4, (int) library.getSetting ("colour", 0));
        metaButton.setToggleState (showMeta, juce::dontSendNotification);
        foldersButton.setToggleState (showFolders, juce::dontSendNotification);
        // Las columnas guardadas por la version anterior no tenian "Tipo"
        const int old = (int) library.getSetting ("visible", 63);
        const int mask = (int) library.getSetting ("columns", (old & 15) | 16 | ((old & 48) << 1));
        for (int i = 0; i < numFields; ++i) columnBar.visible[i] = meta.visible[i] = (mask & (1 << i)) != 0;
        columnBar.layout.reset();
        const auto order = stored ("columnOrder"), widths = stored ("columnWidths");
        juce::Array<int> ids;
        for (auto& id : order)
            if (id.getIntValue() >= 0 && id.getIntValue() < numColumns) ids.addIfNotAlreadyThere (id.getIntValue());
        for (int i = 0; i < numColumns; ++i)
        {
            if (ids.size() == numColumns) columnBar.layout.order[i] = ids[i];
            columnBar.layout.width[i] = juce::jlimit (0, 2000, widths[i].getIntValue());
        }
        columnBar.layout.starWidth = juce::jlimit (28, 110, (int) library.getSetting ("starWidth", 44));
        columnBar.layout.dawStar = juce::jlimit (28, 110, (int) library.getSetting ("dawStarWidth", 44));
        columnBar.layout.dawSound = juce::jlimit (0, 2000, (int) library.getSetting ("dawSoundWidth", 0));
        loadShortcuts();
        loadRules();
    }

    void showPresetMenu()
    {
        juce::PopupMenu m;
        m.setLookAndFeel (&theme);
        const juce::Component::SafePointer<Editor> safe (this);
        m.addItem ("Guardar Preset", [safe] { if (safe != nullptr) safe->savePreset(); });
        m.addItem ("Cargar Preset", [safe] { if (safe != nullptr) safe->loadPreset(); });
        m.addItem ("Guardar Default", [safe] { if (safe != nullptr) safe->saveDefault(); });
        m.addItem ("Cargar Default", [safe] { if (safe != nullptr) safe->defaultPreset(); });
        const auto row = settingsCard != nullptr ? settingsCard->getScreenBounds().removeFromBottom (92).removeFromTop (44) : getScreenBounds();
        m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (row).withStandardItemHeight (30));
    }

    void savePreset()
    {
        closeMenus();
        chooser = std::make_unique<juce::FileChooser> ("Guardar Preset",
                      juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Mi preset.smpreset"), "*.smpreset");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                  | juce::FileBrowserComponent::warnAboutOverwriting,
                              [this] (const juce::FileChooser& c)
                              {
                                  if (c.getResult() == juce::File()) return;
                                  saveWindowSize();
                                  auto* root = new juce::DynamicObject();
                                  const juce::var preset (root);
                                  root->setProperty ("sampleManagerPreset", 1);
                                  root->setProperty ("settings", proc.library.exportSettings());
                                  root->setProperty ("library", proc.library.exportData());
                                  if (! c.getResult().withFileExtension ("smpreset").replaceWithText (juce::JSON::toString (preset)))
                                      message ("No se pudo guardar el preset.");
                              });
    }

    void loadPreset()
    {
        closeMenus();
        chooser = std::make_unique<juce::FileChooser> ("Cargar Preset",
                      juce::File::getSpecialLocation (juce::File::userDocumentsDirectory), "*.smpreset");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& c)
                              {
                                  if (! c.getResult().existsAsFile()) return;
                                  const auto preset = juce::JSON::parse (c.getResult());
                                  if (! preset.hasProperty ("sampleManagerPreset") || ! preset["settings"].isObject())
                                  {
                                      message ("Ese archivo no es un preset de Sample Manager.");
                                      return;
                                  }
                                  proc.library.importData (preset["library"]);
                                  applySettings (preset["settings"]);
                              });
    }

    void saveDefault()
    {
        closeMenus();
        saveWindowSize();
        if (! proc.library.saveDefault()) { message ("No se pudo guardar el Default."); return; }
        message (tr8 ("Default guardado. Con \"Cargar Default\" vuelves a esta configuraci\xc3\xb3n cuando quieras. Lo que cambies despu\xc3\xa9s tambi\xc3\xa9n se conserva al cerrar."),
                 juce::MessageBoxIconType::InfoIcon);
    }

    void defaultPreset()
    {
        closeMenus();
        const bool own = proc.library.defaultSettings().isObject();
        auto options = juce::MessageBoxOptions()
            .withIconType (juce::MessageBoxIconType::NoIcon)
            .withTitle ("Sample Manager")
            .withMessage (own ? tr8 ("\xc2\xbf""Cargar tu Default guardado, o los ajustes de f\xc3\xa1""brica? Tus carpetas y audios no se tocan.")
                              : tr8 ("A\xc3\xban no has guardado un Default: se cargan los ajustes de f\xc3\xa1""brica. Tus carpetas y audios no se tocan. \xc2\xbf""Continuar?"))
            .withButton ("Cargar Default");
        if (own) options = options.withButton (tr8 ("De f\xc3\xa1""brica"));
        juce::AlertWindow::showAsync (options.withButton ("Cancelar").withAssociatedComponent (this),
            [safe = juce::Component::SafePointer<Editor> (this), own] (int result)
            {
                if (safe == nullptr || result < 1) return;
                safe->applySettings (own && result == 1 ? safe->proc.library.defaultSettings() : juce::var());
            });
    }

    void applySettings (const juce::var& values)
    {
        proc.library.importSettings (values);
        chipFilter.clear();
        loadSettings();
        applyMode();
        reload();
        table.grabKeyboardFocus();
    }

    void message (const juce::String& text, juce::MessageBoxIconType icon = juce::MessageBoxIconType::NoIcon)
    {
        juce::NativeMessageBox::showAsync (juce::MessageBoxOptions()
            .withIconType (icon)
            .withTitle ("Sample Manager")
            .withMessage (text)
            .withButton ("OK")
            .withAssociatedComponent (this), nullptr);
    }

    // Solo la salida de audio
    void showAudio()
    {
       #if JucePlugin_Build_Standalone
        if (auto* holder = juce::StandalonePluginHolder::getInstance())
        {
            auto selector = std::make_unique<juce::AudioDeviceSelectorComponent> (holder->deviceManager, 0, 0, 2, 2, false, false, true, false);
            selector->setSize (480, 320);
            juce::DialogWindow::LaunchOptions options;
            options.content.setOwned (selector.release());
            options.dialogTitle = "Audio";
            options.componentToCentreAround = this;
            options.dialogBackgroundColour = panel;
            options.useNativeTitleBar = true;
            options.resizable = false;
            options.launchAsync();
        }
       #endif
    }

    void showFileMenu (const juce::File& file, bool fromList, juce::Rectangle<int> anchor = {})
    {
        if (! file.existsAsFile()) return;
        juce::PopupMenu m;
        m.setLookAndFeel (&theme);
        auto paths = fromList ? selectedPaths() : juce::StringArray();
        if (paths.isEmpty()) paths.add (file.getFullPathName());
        const juce::Component::SafePointer<Editor> safe (this);
        auto colours = std::make_unique<ColourRow>();
        colours->onPick = [safe, paths] (juce::String value)
        {
            if (safe == nullptr) return;
            safe->lastColoured = paths;
            safe->setFieldLater (paths, "color", value);
        };
        m.addCustomItem (1000, std::move (colours));
        m.addSeparator();
        juce::PopupMenu::Item rename ("Renombrar sonidos");
        rename.shortcutKeyDescription = shortcutText ("rename");
        m.addItem (rename.setAction ([safe, paths] { if (safe != nullptr) safe->showRename (paths); }));
        juce::PopupMenu::Item open (tr8 ("Abrir ubicaci\xc3\xb3n"));
        open.shortcutKeyDescription = shortcutText ("open");
        m.addItem (open.setAction ([safe, paths] { if (safe != nullptr) safe->reveal (paths); }));
        auto options = juce::PopupMenu::Options().withStandardItemHeight (32);
        // Abierto con TAB: junto al sonido, no donde haya quedado el raton
        if (! anchor.isEmpty()) options = options.withTargetScreenArea (anchor);
        m.showMenuAsync (options);
        if (fromList) { coloursOnly = false; hookMenu (paths, colourEdit, false); }
    }

    // ---------- sugerencias de cada dato ----------
    juce::StringArray suggestions (int field) const
    {
        const auto name = juce::String ("sug_") + fieldKeys[field];
        if (proc.library.getSetting (name, {}).isArray()) return stored (name.toRawUTF8());
        juce::StringArray list;
        if (field == 0 || field == tagField) for (auto* n : chipNames) list.add (tr8 (n));
        if (field == 2) list = { "70", "80", "90", "100", "110", "120", "128", "140", "150" };
        if (field == 3)
        {
            const char* notes[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
            for (auto* n : notes) list.add (n);
            for (auto* n : notes) list.add (juce::String (n) + "m");
        }
        if (field == typeField) list = { "One Shot", "Loop" };
        if (field == commentField) list = { "Limpio", "Seco" };
        // mas lo que ya tienen tus sonidos (menos nombres, BPM y notas)
        if (field == 1 || field == typeField || field == commentField || field == tagField)
            for (auto& s : all)
                if (fieldOf (s, field).isNotEmpty()) list.addIfNotAlreadyThere (fieldOf (s, field), true);
        return list;
    }

    void storeSuggestions (int field, const juce::StringArray& list)
    {
        proc.library.setSetting (juce::String ("sug_") + fieldKeys[field], toVar (list));
    }

    void rememberRecent (const juce::String& field, const juce::String& value)
    {
        if (value.isEmpty() || ! (bool) proc.library.getSetting ("recentOn", false)) return;
        bool known = false;
        for (auto* key : fieldKeys) known = known || field == key;
        if (! known) return;
        const auto name = "recent_" + field;
        auto list = stored (name.toRawUTF8());
        list.removeString (value, true);
        list.insert (0, value);
        list.removeRange (8, list.size());
        proc.library.setSetting (name, toVar (list));
    }

    void showSuggestions (const juce::StringArray& paths, int field, bool inMeta)
    {
        if (paths.isEmpty()) return;
        juce::String now;
        for (auto& s : all)
            if (s.file.getFullPathName() == paths[0]) now = fieldOf (s, field);
        const auto list = suggestions (field);
        const bool useRecent = (bool) proc.library.getSetting ("recentOn", false);
        const auto recents = useRecent ? stored ((juce::String ("recent_") + fieldKeys[field]).toRawUTF8()) : juce::StringArray();

        juce::PopupMenu m;
        m.setLookAndFeel (&theme);
        const juce::Component::SafePointer<Editor> safe (this);
        int id = 1;
        auto add = [this, &m, &id, safe, paths, field, now, inMeta] (const juce::String& v)
        {
            auto item = std::make_unique<SuggestionItem> (v, v == now);
            item->setLookAndFeel (&theme);
            item->onPick = [safe, paths, field, v] { if (safe != nullptr) safe->setFieldLater (paths, fieldKeys[field], v); };
            item->onRemove = [safe, paths, field, v, inMeta]
            {
                if (safe == nullptr) return;
                auto kept = safe->suggestions (field);
                kept.removeString (v, true);
                safe->storeSuggestions (field, kept);
                const auto name = juce::String ("recent_") + fieldKeys[field];
                auto recent = safe->stored (name.toRawUTF8());
                recent.removeString (v, true);
                safe->proc.library.setSetting (name, toVar (recent));
                // el menu vuelve a salir, ya sin ella
                juce::Timer::callAfterDelay (60, [safe, paths, field, inMeta] { if (safe != nullptr) safe->showSuggestions (paths, field, inMeta); });
            };
            m.addCustomItem (id++, std::move (item), nullptr, v);
        };
        m.addSectionHeader (fieldTitles[field]);
        if (! recents.isEmpty())
        {
            for (auto& v : recents) add (v);
            m.addSeparator();
        }
        for (auto& v : list)
            if (! recents.contains (v, true)) add (v);
        m.addSeparator();
        m.addItem ("Agregar", [safe, paths, field]
        {
            juce::Timer::callAfterDelay (120, [safe, paths, field] { if (safe != nullptr) safe->askSuggestion (paths, field); });
        });
        m.showMenuAsync (juce::PopupMenu::Options().withStandardItemHeight (26));
        hookMenu (paths, field, inMeta);
    }

    // "Agregar": se guarda en la lista y se pone en los sonidos
    void askSuggestion (const juce::StringArray& paths, int field)
    {
        dropCards();
        promptCard = std::make_unique<PromptCard>();
        promptCard->title = juce::String ("Agregar ") + fieldTitles[field];
        promptCard->hint = tr8 ("Queda en las sugerencias y se pone en la selecci\xc3\xb3n");
        promptCard->setSize (360, 170);
        promptCard->setCentrePosition (getLocalBounds().getCentre());
        const auto accept = [this, paths, field, self = juce::Component::SafePointer<Editor> (this)]
        {
            const auto value = promptCard->input.getText().trim().removeCharacters ("\t");
            if (value.isEmpty()) return;
            auto list = suggestions (field);
            list.addIfNotAlreadyThere (value, true);
            storeSuggestions (field, list);
            setFieldLater (paths, fieldKeys[field], value);
            juce::MessageManager::callAsync ([self] { if (self != nullptr) self->closeMenus(); });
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

    const char* modeKey() const
    {
        // El programa y el VST3 recuerdan cada uno su modo
        return proc.wrapperType == juce::AudioProcessor::wrapperType_Standalone ? "mode" : "modePlugin";
    }

    juce::String modeName (int i) const
    {
        const auto name = proc.library.getSetting ("modeName" + juce::String (i), {}).toString();
        return name.isNotEmpty() ? name : juce::String (i == 0 ? "Modo Completo" : "Modo Daw");
    }

    void saveWindowSize()
    {
        const int w = roomW > 0 ? roomW : getWidth(), h = roomW > 0 ? roomH : getHeight();
        const bool big = isMaximised();
        if (ownWindow() != nullptr) proc.library.setSetting ("maximised", big);
        // Maximizada no cambia el tamano al que vuelve al restaurar
        if (w > 0 && ! big) proc.library.setSetting (daw ? "sizeDaw" : "sizeFull", juce::String (w) + "," + juce::String (h));
    }

    void applyMode()
    {
        daw = (int) proc.library.getSetting (modeKey(), 0) == 1;
        columnBar.layout.split = daw;
        columnBar.layout.splitName = (bool) proc.library.getSetting ("dawName", true);
        dawPanel = 0;
        chipFilter.clear();
        roomW = 0;
        if (daw)
        {
            // En esta vista no se ven esos filtros: no deben quedar activos a escondidas
            keyFilter.clear(); bpmFilter.clear(); folderFilter.clear();
            colourFilter = -1;
            folderModel.chosen = 0;
            onlyLoop = onlyShot = false;
        }
        int height = 900;
        if (auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
            height = juce::jlimit (600, 900, display->userArea.getHeight() - 60);
        const auto saved = juce::StringArray::fromTokens (proc.library.getSetting (daw ? "sizeDaw" : "sizeFull", {}).toString(), ",", "");
        const int w = saved.size() == 2 ? saved[0].getIntValue() : (daw ? 440 : 1280);
        const int h = saved.size() == 2 ? saved[1].getIntValue() : height;
        applyLimits();
        const juce::Point<int> wanted (juce::jlimit (limits.x, 10000, w), juce::jlimit (limits.y, 10000, h));
        setSize (wanted.x, wanted.y);
        // La ventana del .exe agranda un poco al editor al crearse: se vuelve a poner el tamano pedido
        juce::Timer::callAfterDelay (200, [safe = juce::Component::SafePointer<Editor> (this), wanted]
        {
            if (safe != nullptr && safe->roomW == 0 && ! safe->isMaximised()) safe->setSize (wanted.x, wanted.y);
        });
        resized();
    }

    void setMode (int mode)
    {
        saveWindowSize();
        if (isMaximised()) ownWindow()->setFullScreen (false);
        proc.library.setSetting (modeKey(), mode);
        applyMode();
        reload();
    }

    void showModes()
    {
        dropCards();
        modesCard = std::make_unique<ModesCard>();
        for (int i = 0; i < 2; ++i) modesCard->names[i] = modeName (i);
        modesCard->mode = daw ? 1 : 0;
        modesCard->onPick = [safe = juce::Component::SafePointer<Editor> (this)] (int i)
        {
            juce::MessageManager::callAsync ([safe, i]
            {
                if (safe == nullptr) return;
                safe->overlay.reset();
                safe->modesCard.reset();
                safe->setMode (i);
                safe->table.grabKeyboardFocus();
            });
        };
        modesCard->onRename = [safe = juce::Component::SafePointer<Editor> (this)] (int i)
        {
            juce::MessageManager::callAsync ([safe, i] { if (safe != nullptr) safe->askModeName (i); });
        };
        modesCard->setSize (300, 152);
        modesCard->setCentrePosition (getLocalBounds().getCentre());
        openOverlay (*modesCard);
    }

    void askModeName (int mode)
    {
        dropCards();
        promptCard = std::make_unique<PromptCard>();
        promptCard->title = "Nombre del modo";
        promptCard->hint = tr8 ("D\xc3\xa9jalo vac\xc3\xado para volver al original");
        promptCard->input.setText (modeName (mode), false);
        promptCard->setSize (340, 170);
        promptCard->setCentrePosition (getLocalBounds().getCentre());
        const auto accept = [this, mode]
        {
            proc.library.setSetting ("modeName" + juce::String (mode), promptCard->input.getText().trim());
            closeMenus();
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

    void showData()
    {
        dropCards();
        dataCard = std::make_unique<DataCard>();
        dataCard->recent = (bool) proc.library.getSetting ("recentOn", false);
        dataCard->get = [this] (int field) { return suggestions (field); };
        dataCard->put = [this] (int field, juce::StringArray list) { storeSuggestions (field, list); };
        dataCard->onRecent = [this] (bool on) { proc.library.setSetting ("recentOn", on); };
        dataCard->onClose = [this] { closeMenus(); };
        dataCard->setSize (560, 530);
        dataCard->setCentrePosition (getLocalBounds().getCentre());
        openOverlay (*dataCard);
    }

    // Clic derecho sobre un dato: se selecciona su fila sin reproducir ni abrir el menu del archivo
    void selectForMenu (int row)
    {
        if (row < 0 || row >= (int) rows.size()) return;
        const auto item = rows[(size_t) row];
        lastColoured.clear();
        if (! table.isRowSelected (row)) table.selectRow (row);
        table.grabKeyboardFocus();
        show (item.s);
    }

    // Doble clic en Sonido: solo los colores
    void showColourMenu (const juce::StringArray& paths, juce::Rectangle<int> anchor = {})
    {
        if (paths.isEmpty()) return;
        coloursOnly = true;
        juce::PopupMenu m;
        m.setLookAndFeel (&theme);
        auto colours = std::make_unique<ColourRow>();
        colours->onPick = [safe = juce::Component::SafePointer<Editor> (this), paths] (juce::String value)
        {
            if (safe == nullptr) return;
            safe->lastColoured = paths;
            safe->setFieldLater (paths, "color", value);
        };
        m.addCustomItem (1000, std::move (colours));
        juce::PopupMenu::Options options;
        if (! anchor.isEmpty()) options = options.withTargetScreenArea (anchor);
        m.showMenuAsync (options);
        hookMenu (paths, colourEdit, false);
    }

    // Atajo: abre o cierra el pack del sonido seleccionado
    void togglePack()
    {
        const int row = table.getSelectedRow();
        if (row < 0 || row >= (int) rows.size() || rows[(size_t) row].packKey.isEmpty()) return;
        const auto key = rows[(size_t) row].packKey;
        if (! openPacks.contains (key))
        {
            if (! rows[(size_t) row].pack) return;
            openPacks.add (key);
        }
        else
        {
            openPacks.removeString (key);
            // si estaba en un sonido de dentro, la seleccion pasa al pack
            for (auto& r : rows)
                if (r.pack && r.packKey == key) { selected = r.s.file.getFullPathName(); marked = juce::StringArray (selected); }
        }
        refresh();
        table.grabKeyboardFocus();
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

    // Si el sonido se acaba de renombrar, su ruta nueva
    juce::String latest (juce::String path) const
    {
        for (int i = 0; i < 4 && ! juce::File (path).existsAsFile(); ++i)
        {
            const auto found = followed.find (path);
            if (found == followed.end()) break;
            path = found->second;
        }
        return path;
    }

    int rowOf (const juce::String& path) const
    {
        for (int i = 0; i < (int) rows.size(); ++i)
            if (rows[(size_t) i].s.file.getFullPathName() == path || rows[(size_t) i].members.contains (path)) return i;
        return -1;
    }

    // TAB + flechas: el dato de al lado del mismo sonido
    void sideStep (EditCell& cell, const juce::String& path, int field, bool inMeta, int step)
    {
        juce::Array<int> order;
        if (inMeta) { for (int i = 0; i < numFields; ++i) if (meta.visible[i]) order.add (i); }
        else
            for (int id : columnBar.layout.order)
                if (id != soundColumn && (id == 0 || (columnBar.visible[id] && ! daw))) order.add (id);
        const int at = order.indexOf (field) + step;
        if (order.indexOf (field) < 0 || at < 0 || at >= order.size()) return;
        const int next = order[at];
        followed.erase (path);
        cell.hideEditor (false);
        navTo (path, next, inMeta);
    }

    // El dato que se va a abrir. Las teclas pulsadas mientras tanto cambian este destino, no la seleccion.
    void navTo (const juce::String& path, int field, bool inMeta)
    {
        nav = { path, field, inMeta, true, nav.serial + 1 };
        juce::Timer::callAfterDelay (120, [safe = juce::Component::SafePointer<Editor> (this), serial = nav.serial]
        {
            if (safe == nullptr || serial != safe->nav.serial) return;
            safe->nav.pending = false;
            safe->reload();
            safe->openCell (safe->latest (safe->nav.path), safe->nav.field, safe->nav.inMeta);
        });
    }

    void openCell (const juce::String& path, int field, bool inMeta)
    {
        const int row = rowOf (path) >= 0 && selectedPaths().size() > 1 && selectedPaths().contains (path) ? rowOf (path) : goTo (path);
        if (row < 0) return;
        table.scrollToEnsureRowIsOnscreen (row);
        auto* view = dynamic_cast<RowView*> (table.getComponentForRowNumber (row));
        if (! inMeta && view == nullptr) return;
        (inMeta ? meta.cells[field] : view->cells[field]).openEditor();
    }

    bool navKey (const juce::KeyPress& key)
    {
        if (! nav.pending) return false;
        const int code = key.getKeyCode();
        const bool vertical = code == juce::KeyPress::upKey || code == juce::KeyPress::downKey;
        const bool side = code == juce::KeyPress::leftKey || code == juce::KeyPress::rightKey;
        if (vertical || code == juce::KeyPress::tabKey)
        {
            const bool back = code == juce::KeyPress::upKey || (code == juce::KeyPress::tabKey && key.getModifiers().isShiftDown());
            const auto next = neighbour (juce::StringArray (latest (nav.path)), back);
            navTo (next.isNotEmpty() ? next : nav.path, nav.field, nav.inMeta);
            return true;
        }
        if (! side) return false;
        juce::Array<int> order;
        if (nav.inMeta) { for (int i = 0; i < numFields; ++i) if (meta.visible[i]) order.add (i); }
        else
            for (int id : columnBar.layout.order)
                if (id != soundColumn && (id == 0 || (columnBar.visible[id] && ! daw))) order.add (id);
        const int at = order.indexOf (nav.field) + (code == juce::KeyPress::leftKey ? -1 : 1);
        navTo (nav.path, at >= 0 && at < order.size() ? order[at] : nav.field, nav.inMeta);
        return true;
    }

    // Shift + arriba / abajo: la seleccion crece o se encoge desde donde empezo
    bool rangeKey (const juce::KeyPress& key)
    {
        const bool up = key.getKeyCode() == juce::KeyPress::upKey, down = key.getKeyCode() == juce::KeyPress::downKey;
        if ((! up && ! down) || rows.empty() || overlay != nullptr || similarTo.isNotEmpty()) return false;
        const auto set = table.getSelectedRows();
        const bool ours = set == rangeSet && set.size() > 0;
        if (! key.getModifiers().isShiftDown())
        {
            if (! ours || set.size() < 2) return false;
            table.selectRow (juce::jlimit (0, (int) rows.size() - 1, rangeCursor + (up ? -1 : 1)));
            return true;
        }
        if (! ours)
        {
            const int last = table.getLastRowSelected();
            const int first = set.size() > 0 ? set[0] : 0, end = set.size() > 0 ? set[set.size() - 1] : 0;
            rangeCursor = set.contains (last) ? last : first;
            rangeAnchor = rangeCursor == first ? end : first;
        }
        rangeCursor = juce::jlimit (0, (int) rows.size() - 1, rangeCursor + (up ? -1 : 1));
        juce::SparseSet<int> wanted;
        wanted.addRange ({ juce::jmin (rangeAnchor, rangeCursor), juce::jmax (rangeAnchor, rangeCursor) + 1 });
        table.setSelectedRows (wanted, juce::dontSendNotification);
        rangeSet = table.getSelectedRows();
        marked = selectedPaths();
        show (rows[(size_t) rangeCursor].s);
        audition (selected);
        table.scrollToEnsureRowIsOnscreen (rangeCursor);
        table.updateContent();
        table.repaint();
        return true;
    }

    // Derecha / izquierda sobre un pack: recorre y reproduce sus sonidos
    bool packArrow (int step)
    {
        const int row = table.getSelectedRow();
        if (row < 0 || row >= (int) rows.size()) return false;
        const auto item = rows[(size_t) row];
        if (! item.pack && ! item.child) return false;
        juce::StringArray members;
        for (auto& r : rows)
            if (r.pack && r.packKey == item.packKey) members = r.members;
        if (members.isEmpty()) return false;
        const int at = juce::jmax (0, members.indexOf (selected));
        if (step < 0 && at == 0) return false;
        const int next = juce::jlimit (0, members.size() - 1, at + step);
        byMouse = true;
        goTo (members[next]);
        byMouse = false;
        audition (members[next]);
        return true;
    }

    // ---------- carpetas ----------
    // Hay una carpeta "con el teclado": arriba/abajo cambian de carpeta
    bool onFolders() const { return folderBox.isShowing() && folderBox.hasKeyboardFocus (true); }

    void selectFolder (int row)
    {
        ++pickSerial;
        folderModel.chosen = row;
        folderFilter = row == 0 ? juce::String() : folderModel.folders[row - 1];
        folderBox.scrollToEnsureRowIsOnscreen (row);
        folderBox.repaint();
        table.deselectAllRows();
        marked.clear();
        lastColoured.clear();
        refresh();
        if (! rows.empty()) table.scrollToEnsureRowIsOnscreen (0);
    }

    bool folderKey (const juce::KeyPress& key)
    {
        if (overlay != nullptr || similarTo.isNotEmpty()) return false;
        const int row = folderModel.chosen;
        const auto plain = [&key] (int code) { return key == juce::KeyPress (code); };
        if (plain (juce::KeyPress::upKey) || plain (juce::KeyPress::downKey))
        {
            const int next = juce::jlimit (0, folderModel.folders.size(), row + (plain (juce::KeyPress::upKey) ? -1 : 1));
            if (next != row) selectFolder (next);
            return true;
        }
        if (plain (juce::KeyPress::rightKey))
        {
            if (rows.empty()) return true;
            table.grabKeyboardFocus();
            if (table.getNumSelectedRows() == 0) table.selectRow (0);
            return true;
        }
        if (plain (juce::KeyPress::leftKey)) return true;
        // Enter abre o cierra las carpetas de dentro
        if (plain (juce::KeyPress::returnKey))
        {
            if (row > 0 && row <= folderModel.folders.size() && folderModel.subs[(size_t) row - 1])
            {
                toggleFolder (folderModel.folders[row - 1]);
                folderBox.grabKeyboardFocus();
            }
            return true;
        }
        return false;
    }

    // De los sonidos se vuelve a la carpeta elegida
    bool backToFolders()
    {
        if (overlay != nullptr || similarTo.isNotEmpty() || ! folderBox.isShowing()) return false;
        folderBox.grabKeyboardFocus();
        folderBox.scrollToEnsureRowIsOnscreen (folderModel.chosen);
        return true;
    }

    // Tecla N: cambiar el nombre de la carpeta o del sonido donde estas
    void quickName()
    {
        if (onFolders())
        {
            if (folderModel.chosen > 0 && folderModel.chosen <= folderModel.folders.size())
                askFolderName (folderModel.folders[folderModel.chosen - 1], false);
            return;
        }
        const int row = table.getSelectedRow();
        if (row < 0 || row >= (int) rows.size()) return;
        if (! columnBar.visible[0]) { run ("rename"); return; }
        const auto path = selected.isNotEmpty() ? selected : rows[(size_t) row].s.file.getFullPathName();
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<Editor> (this), path]
        {
            if (safe != nullptr) safe->openCell (path, 0, false);
        });
    }

    void buildFolders()
    {
        auto& f = folderModel;
        f.folders.clear(); f.depth.clear(); f.subs.clear(); f.opened.clear();
        const auto roots = proc.library.getFolders();
        const auto hidden = proc.library.getExcluded();
        const auto open = stored ("openFolders");
        std::function<void (const juce::File&, int)> add = [&] (const juce::File& dir, int depth)
        {
            juce::StringArray inside;
            for (auto& sub : dir.findChildFiles (juce::File::findDirectories, false))
                if (! hidden.contains (sub.getFullPathName()) && ! roots.contains (sub.getFullPathName()) && ! sub.isHidden())
                    inside.add (sub.getFullPathName());
            inside.sortNatural();
            const bool isOpen = open.contains (dir.getFullPathName());
            f.folders.add (dir.getFullPathName());
            f.depth.push_back (depth);
            f.subs.push_back (inside.isEmpty() ? 0 : 1);
            f.opened.push_back (isOpen ? 1 : 0);
            if (isOpen && depth < 8)
                for (auto& sub : inside) add (juce::File (sub), depth + 1);
        };
        for (auto& r : roots) add (juce::File (r), 0);
    }

    // Con "Ver solo esta carpeta" no cuentan los audios de las subcarpetas
    bool inFolder (const juce::File& file, const juce::String& folder) const
    {
        const juce::File dir (folder);
        return flatFolders.contains (folder) ? file.getParentDirectory() == dir : file.isAChildOf (dir);
    }
    void toggleFlat (const juce::String& path)
    {
        ++pickSerial;
        if (flatFolders.contains (path)) flatFolders.removeString (path);
        else { flatFolders.add (path); folderFilter = path; }
        proc.library.setSetting ("flatFolders", toVar (flatFolders));
        reload();
    }

    // Doble clic (o clic en la flecha): muestra u oculta las carpetas de dentro
    void toggleFolder (const juce::String& path)
    {
        ++pickSerial;
        auto open = stored ("openFolders");
        if (open.contains (path))
        {
            open.removeString (path);
            if (juce::File (folderFilter).isAChildOf (juce::File (path))) folderFilter = path;
        }
        else open.add (path);
        proc.library.setSetting ("openFolders", toVar (open));
        reload();
    }

    void removeFolderRow (const juce::String& path)
    {
        ++pickSerial;
        folderFilter.clear();
        folderModel.chosen = 0;
        proc.library.removeFolder (path);
        reload();
    }

    void showFolderMenu (int row)
    {
        ++pickSerial;
        const auto path = folderModel.folders[row - 1];
        const juce::Component::SafePointer<Editor> safe (this);
        juce::PopupMenu m;
        m.setLookAndFeel (&theme);
        m.addItem ("Nueva carpeta", [safe, path] { if (safe != nullptr) safe->askFolderName (path, true); });
        m.addItem ("Cambiar nombre", [safe, path] { if (safe != nullptr) safe->askFolderName (path, false); });
        m.addItem (tr8 ("Abrir ubicaci\xc3\xb3n"), [path] { juce::File (path).revealToUser(); });
        m.addItem ("Ver solo esta carpeta", true, flatFolders.contains (path), [safe, path] { if (safe != nullptr) safe->toggleFlat (path); });
        m.addSeparator();
        m.addItem ("Quitar carpeta", [safe, path] { if (safe != nullptr) safe->removeFolderRow (path); });
        const auto mouse = juce::Desktop::getInstance().getMainMouseSource().getScreenPosition().roundToInt();
        m.showMenuAsync (juce::PopupMenu::Options().withStandardItemHeight (32).withTargetScreenArea ({ mouse.x, mouse.y, 1, 1 }),
                         [safe, row] (int chosenItem)
        {
            if (safe == nullptr || chosenItem != 0) return;
            // Se cerro con clic derecho sobre otra carpeta: el menu pasa a esa
            auto source = juce::Desktop::getInstance().getMainMouseSource();
            const auto at = safe->getLocalPoint (nullptr, source.getScreenPosition()).roundToInt();
            const int other = safe->folderRowAt (at);
            if (other > 0 && other != row && (juce::ModifierKeys::currentModifiers.isPopupMenu()
                                              || juce::ModifierKeys::getCurrentModifiersRealtime().isPopupMenu()))
                if (safe->folderModel.onMenu) safe->folderModel.onMenu (other);
        });
    }

    void askFolderName (const juce::String& path, bool create)
    {
        dropCards();
        promptCard = std::make_unique<PromptCard>();
        promptCard->title = create ? "Nueva carpeta" : "Cambiar nombre";
        promptCard->hint = create ? "Dentro de " + juce::File (path).getFileName() : tr8 ("Cambia la carpeta original");
        promptCard->accept.setButtonText (create ? "Crear" : "Cambiar");
        promptCard->input.setText (create ? juce::String() : juce::File (path).getFileName(), false);
        promptCard->setSize (360, 170);
        promptCard->setCentrePosition (getLocalBounds().getCentre());
        const juce::Component::SafePointer<Editor> safe (this);
        const auto accept = [safe, path, create]
        {
            if (safe == nullptr || safe->promptCard == nullptr) return;
            const auto name = safe->promptCard->input.getText().removeCharacters ("<>:\"/\\|?*\t").trim().trimCharactersAtEnd (" .");
            if (name.isEmpty()) return;
            juce::MessageManager::callAsync ([safe, path, create, name]
            {
                if (safe == nullptr) return;
                safe->closeMenus();
                if (create) safe->createFolder (juce::File (path), name);
                else safe->moveFolderTo (juce::File (path), juce::File (path).getSiblingFile (name));
            });
        };
        promptCard->accept.onClick = accept;
        promptCard->input.onReturnKey = accept;
        promptCard->cancel.onClick = [this] { closeMenus(); };
        promptCard->input.onEscapeKey = [this] { closeMenus(); };
        openOverlay (*promptCard);
        for (int delay : { 120, 350, 700 })
            juce::Timer::callAfterDelay (delay, [safe]
            {
                if (safe == nullptr || safe->promptCard == nullptr || safe->promptCard->hasKeyboardFocus (true)) return;
                safe->promptCard->input.grabKeyboardFocus();
                safe->promptCard->input.selectAll();
            });
    }

    void createFolder (const juce::File& parent, const juce::String& name)
    {
        if (! proc.library.createFolder (parent.getChildFile (name))) { message ("No se pudo crear la carpeta: revisa que no exista ya una con ese nombre."); return; }
        auto open = stored ("openFolders");
        open.addIfNotAlreadyThere (parent.getFullPathName());
        proc.library.setSetting ("openFolders", toVar (open));
        reload();
    }

    // Renombra o cambia de sitio la carpeta original
    void moveFolderTo (const juce::File& from, const juce::File& to)
    {
        if (from.getFullPathName() == to.getFullPathName()) return;
        proc.stop();
        proc.release();
        if (! proc.library.moveFolder (from, to))
        {
            message ("No se pudo cambiar la carpeta. Puede que ya exista una con ese nombre o que haya un archivo abierto en otro programa.");
            return;
        }
        auto moved = [&from, &to] (const juce::String& p)
        {
            const juce::File file (p);
            if (file == from) return to.getFullPathName();
            return file.isAChildOf (from) ? to.getFullPathName() + p.substring (from.getFullPathName().length()) : p;
        };
        auto open = stored ("openFolders");
        for (int i = 0; i < open.size(); ++i) open.set (i, moved (open[i]));
        // La carpeta de destino se abre, para que se vea donde quedo
        if (to.getParentDirectory() != from.getParentDirectory()) open.addIfNotAlreadyThere (to.getParentDirectory().getFullPathName());
        proc.library.setSetting ("openFolders", toVar (open));
        // la anterior se recuerda tambien, por si se deshace el cambio
        for (int i = flatFolders.size(); --i >= 0;) flatFolders.addIfNotAlreadyThere (moved (flatFolders[i]));
        proc.library.setSetting ("flatFolders", toVar (flatFolders));
        if (folderFilter.isNotEmpty()) folderFilter = moved (folderFilter);
        if (selected.isNotEmpty()) selected = moved (selected);
        marked.clear();
        reload();
    }

    // Arrastrar una carpeta sobre otra la mueve dentro
    void folderDragged (const juce::MouseEvent& e, bool released)
    {
        const auto at = e.getEventRelativeTo (&folderBox);
        const auto down = at.getMouseDownPosition();
        const int from = folderBox.getRowContainingPosition (down.x, down.y);
        if (from <= 0 || from > folderModel.folders.size() || e.mods.isPopupMenu() || e.getDistanceFromDragStart() < 8)
        {
            if (released) endDragHint();
            return;
        }
        ++pickSerial;
        const juce::File source (folderModel.folders[from - 1]);
        int to = folderBox.getLocalBounds().contains (at.getPosition()) ? folderBox.getRowContainingPosition (at.x, at.y) : -1;
        if (to > folderModel.folders.size() || to <= 0) to = -1;
        if (to > 0)
        {
            const juce::File target (folderModel.folders[to - 1]);
            if (target == source || target.isAChildOf (source) || target == source.getParentDirectory()) to = -1;
        }
        if (! released)
        {
            const auto pos = e.getEventRelativeTo (this).getPosition();
            folderModel.dropRow = to;
            folderBox.repaint();
            dragHint.setText ("Mover carpeta", juce::dontSendNotification);
            dragHint.setBounds (pos.x + 14, pos.y + 10, 150, 28);
            dragHint.setVisible (true);
            dragHint.toFront (false);
            return;
        }
        endDragHint();
        if (to > 0)
            juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<Editor> (this), source,
                                              target = juce::File (folderModel.folders[to - 1])]
                                             { if (safe != nullptr) safe->moveFolderTo (source, target.getChildFile (source.getFileName())); });
    }

    void editLater (const juce::String& from, int what, bool inMeta, bool asMenu, bool keep = false)
    {
        juce::Timer::callAfterDelay (150, [safe = juce::Component::SafePointer<Editor> (this), from, what, inMeta, asMenu, keep]
        {
            if (safe == nullptr) return;
            safe->reload();
            const auto path = safe->latest (from);
            // Entre datos del mismo sonido se conserva la seleccion
            const int row = keep && safe->rowOf (path) >= 0 ? safe->rowOf (path) : safe->goTo (path);
            if (row < 0) return;
            if (what == colourEdit)
            {
                const auto area = safe->table.localAreaToGlobal (safe->table.getRowPosition (row, true).withTrimmedLeft (70).withWidth (200));
                safe->lastColoured = juce::StringArray (path);
                if (safe->coloursOnly) safe->showColourMenu (juce::StringArray (path), area);
                else safe->showFileMenu (juce::File (path), true, area);
                return;
            }
            if (what == renameEdit) { safe->showRename (juce::StringArray (path)); return; }
            auto* view = dynamic_cast<RowView*> (safe->table.getComponentForRowNumber (row));
            if (! inMeta && view == nullptr) return;
            auto& cell = inMeta ? safe->meta.cells[what] : view->cells[what];
            if (asMenu) safe->showSuggestions (juce::StringArray (path), what, inMeta); else cell.openEditor();
        });
    }

    void tabFrom (const juce::StringArray& from, int what, bool inMeta, bool asMenu, bool back)
    {
        const auto next = neighbour (from, back);
        juce::PopupMenu::dismissAllActiveMenus();
        if (next.isEmpty()) return;
        if (what >= 0 && ! asMenu) navTo (next, what, inMeta);
        else editLater (next, what, inMeta, asMenu);
    }

    // Con un menu abierto (color o Tipo), TAB lo pasa al sonido siguiente
    void hookMenu (const juce::StringArray& from, int what, bool inMeta)
    {
        menuKeys.go = [safe = juce::Component::SafePointer<Editor> (this), from, what, inMeta] (bool back)
        {
            if (safe != nullptr) safe->tabFrom (from, what, inMeta, what >= 0, back);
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
                .withIconType (juce::MessageBoxIconType::NoIcon)
                .withTitle ("Sample Manager")
                .withMessage (failed == 1 ? tr8 ("No se pudo cambiar 1 archivo. Puede que est\xc3\xa9 abierto en otro programa.")
                                          : "No se pudieron cambiar " + juce::String (failed) + tr8 (" archivos. Puede que est\xc3\xa9n abiertos en otro programa."))
                .withButton ("OK")
                .withAssociatedComponent (this), nullptr);
    }

    // Nombre propuesto: lo que tienen en comun los nombres originales
    static juce::String commonName (const juce::StringArray& paths)
    {
        const juce::File first (paths[0]);
        auto base = first.getFileNameWithoutExtension();
        if (paths.size() == 1) return base;
        const auto shared = packBase (base);
        bool same = shared != base && shared.length() >= 2;
        for (auto& p : paths) same = same && packBase (juce::File (p).getFileNameWithoutExtension()).equalsIgnoreCase (shared);
        if (same) return shared;
        for (auto& p : paths)
        {
            const auto other = juce::File (p).getFileNameWithoutExtension();
            int i = 0;
            while (i < base.length() && i < other.length()
                   && juce::CharacterFunctions::toLowerCase (base[i]) == juce::CharacterFunctions::toLowerCase (other[i])) ++i;
            base = base.substring (0, i);
        }
        base = base.trimCharactersAtEnd (trimBeforeNumber() + ".");
        if (base.length() < 2) base = first.getFileNameWithoutExtension().trimCharactersAtEnd (trimBeforeNumber() + ".");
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
        const auto defaults = defaultOptions();
        if (proc.library.getSetting ("renameOptions", {}).getArray() == nullptr) return defaults;
        std::vector<Option> result;
        for (auto& line : stored ("renameOptions"))
            result.push_back ({ line.upToFirstOccurrenceOf ("\t", false, false), line.fromFirstOccurrenceOf ("\t", false, false) });
        auto has = [&result] (const juce::String& text)
        {
            for (auto& o : result) if (o.text.equalsIgnoreCase (text)) return true;
            return false;
        };
        // Opciones guardadas antes de que existieran estos botones: se suman una vez
        for (auto& d : defaults)
        {
            const bool numbers = d.text == "{num}" || d.text == "{sup}";
            if (has (d.text)) continue;
            if ((numbers && ! (bool) proc.library.getSetting ("renameNumberButtons", false))
                || (d.text == "{Comentario}" && ! (bool) proc.library.getSetting ("renameCommentButton", false)))
                result.push_back (d);
        }
        // Siempre en el mismo orden; las personalizadas van al final
        auto place = [&defaults] (const Option& o)
        {
            for (size_t i = 0; i < defaults.size(); ++i)
                if (defaults[i].text.equalsIgnoreCase (o.text)) return (int) i;
            return (int) defaults.size();
        };
        std::stable_sort (result.begin(), result.end(), [&place] (const Option& a, const Option& b) { return place (a) < place (b); });
        return result;
    }

    void dropCards()
    {
        overlay.reset();
        settingsCard.reset();
        columnCard.reset();
        dataCard.reset();
        modesCard.reset();
        renameCard.reset();
        shortcutCard.reset();
        promptCard.reset();
        colourCard.reset();
    }

    void showRename (const juce::StringArray& paths, bool advanced = false)
    {
        dropCards();
        renameCard = std::make_unique<RenameCard>();
        for (auto& s : all)
            if (paths.contains (s.file.getFullPathName())) renameCard->targets.push_back (s);
        std::stable_sort (renameCard->targets.begin(), renameCard->targets.end(), [] (const Sample& a, const Sample& b)
                          { return sortName (a.file.getFileName()).compareNatural (sortName (b.file.getFileName())) < 0; });
        const bool several = paths.size() != 1;
        renameCard->advanced = advanced;
        renameCard->raised = several && (bool) proc.library.getSetting ("renameSuper", false);
        renameCard->numbered = several && ! renameCard->raised && (bool) proc.library.getSetting ("renameNumber", true);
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
            if (several)
            {
                proc.library.setSetting ("renameNumber", card.numbered);
                proc.library.setSetting ("renameSuper", card.raised);
            }
            proc.library.setSetting ("renameNumberButtons", true);
            proc.library.setSetting ("renameCommentButton", true);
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
        for (int i = 0; i < numActions; ++i)
            if (juce::String (actions[i].id) == "preview") renameCard->previewShortcuts = shortcuts[i];
        renameCard->onPreview = [safe] (juce::File file) { if (safe != nullptr) safe->audition (file.getFullPathName()); };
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
            shortcuts[i].clear();
            if (actions[i].code != 0) shortcuts[i].push_back ({ actions[i].code, actions[i].mods });
            const juce::Identifier id (actions[i].id);
            if (saved.hasProperty (id))
            {
                // "modificadores:tecla,modificadores:tecla"
                shortcuts[i].clear();
                for (auto& text : juce::StringArray::fromTokens (saved[id].toString(), ",", ""))
                {
                    const Shortcut one { text.fromFirstOccurrenceOf (":", false, false).getIntValue(), text.getIntValue() };
                    if (one.code != 0) shortcuts[i].push_back (one);
                }
            }
        }
    }

    juce::String shortcutText (const char* id) const
    {
        for (int i = 0; i < numActions; ++i)
            if (juce::String (actions[i].id) == id) return shortcuts[i].empty() ? juce::String() : shortcuts[i].front().text();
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

    // La lista se queda con Supr y Retroceso: se pasan a los atajos como cualquier otra tecla
    void deleteKeyPressed (int) override
    {
        keyPressed (juce::KeyPress (juce::KeyPress::isKeyCurrentlyDown (juce::KeyPress::backspaceKey) ? juce::KeyPress::backspaceKey
                                                                                                    : juce::KeyPress::deleteKey));
    }

    // Borra el archivo original, preguntando antes. Va a la Papelera.
    void askDelete (const juce::StringArray& paths)
    {
        if (paths.isEmpty() || deleteAsked) return;
        deleteAsked = true;
        const bool many = paths.size() > 1;
        const auto question = many ? tr8 ("\xc2\xbf""Est\xc3\xa1s seguro de borrar los ") + juce::String (paths.size()) + " archivos originales?"
                                   : tr8 ("\xc2\xbf""Est\xc3\xa1s seguro de borrar el archivo original?");
        juce::StringArray names;
        for (int i = 0; i < juce::jmin (6, paths.size()); ++i) names.add (juce::File (paths[i]).getFileName());
        if (paths.size() > 6) names.add (tr8 ("\xe2\x80\xa6 y ") + juce::String (paths.size() - 6) + tr8 (" m\xc3\xa1s"));
        juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                          .withIconType (juce::MessageBoxIconType::NoIcon)
                                          .withTitle ("Eliminar sample")
                                          .withMessage (question + "\n\n" + names.joinIntoString ("\n") + tr8 ("\n\nSe env\xc3\xad""a a la Papelera."))
                                          .withButton ("Borrar")
                                          .withButton ("Cancelar")
                                          .withAssociatedComponent (this),
            [safe = juce::Component::SafePointer<Editor> (this), paths] (int result)
            {
                if (safe == nullptr) return;
                safe->deleteAsked = false;
                if (result == 1) safe->deleteFiles (paths);
                safe->focusList();
            });
    }

    // La lista recupera el teclado cuando el aviso termina de cerrarse (para que Ctrl+Z funcione enseguida)
    void focusList()
    {
        table.grabKeyboardFocus();
        for (int delay : { 80, 300, 700 })
            juce::Timer::callAfterDelay (delay, [safe = juce::Component::SafePointer<Editor> (this)]
            {
                if (safe == nullptr || safe->overlay != nullptr || safe->hasKeyboardFocus (true)) return;
                if (auto* window = safe->getTopLevelComponent()) window->toFront (true);
                safe->table.grabKeyboardFocus();
            });
    }

    void deleteFiles (const juce::StringArray& paths)
    {
        const int row = table.getSelectedRow();
        proc.stop();
        proc.release();
        int failed = 0;
        proc.library.trashFiles (paths, failed);
        if (paths.contains (selected)) selected.clear();
        if (paths.contains (similarTo)) similarTo.clear();
        lastColoured.clear();
        table.deselectAllRows();
        reload();
        // queda elegido el que ocupa su lugar
        if (row >= 0 && ! rows.empty()) table.selectRow (juce::jmin (row, (int) rows.size() - 1));
        if (selected.isEmpty()) meta.set (nullptr);
        if (failed > 0) message (failed == 1 ? tr8 ("No se pudo borrar el archivo. Puede que est\xc3\xa9 abierto en otro programa o sea de solo lectura.")
                                             : "No se pudieron borrar " + juce::String (failed) + tr8 (" archivos. Puede que est\xc3\xa9n abiertos en otro programa o sean de solo lectura."));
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
        else if (daw && (id == "meta" || id == "folders")) toggleDawPanel (id == "folders" ? 1 : 2);
        else if (id == "meta") metaButton.setToggleState (! showMeta, juce::sendNotificationSync);
        else if (id == "folders") foldersButton.setToggleState (! showFolders, juce::sendNotificationSync);
        else if (id.startsWith ("color"))
        {
            const int number = id.getTrailingIntValue();
            int swatch = number - 1;
            for (int i = 0; i < 9; ++i) if (colourKey (i) == number) swatch = i;
            filterColour (swatch);
        }
        else if (id == "fastname") quickName();
        else if (id == "newfolder")
        {
            if (folderModel.chosen > 0 && folderModel.chosen <= folderModel.folders.size())
                askFolderName (folderModel.folders[folderModel.chosen - 1], true);
            else message ("Primero elige la carpeta donde quieres crear la nueva.");
        }
        else if (id == "count")
        {
            showCount = ! showCount;
            proc.library.setSetting ("count", showCount);
            updateCount();
        }
        else if (id == "grouping") toggleGrouping();
        else if (id == "producer") toggleProducer();
        else if (id == "swap") toggleSwap();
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
        else if (id == "pack") togglePack();
        else if (id == "clear")
        {
            search.setText ({}, false);
            chipFilter.clear(); keyFilter.clear(); bpmFilter.clear();
            colourFilter = -1;
            colourDots.chosen = -1;
            colourDots.repaint();
            onlyLoop = onlyShot = onlyFav = false;
            refresh();
            resized();
        }
        else if (id == "delete") askDelete (current());
        else if (id == "add") chooseFolder();
        else if (id == "refresh") { proc.library.refreshFolders(); reload(); }
        else if (id == "preview") { if (selected.isNotEmpty()) audition (selected); }
        else if (id == "chips")
        {
            showChips = ! showChips;
            if (! showChips) chipFilter.clear();
            proc.library.setSetting ("chips", showChips);
            refresh();
            resized();
        }
        else if (id == "player")
        {
            showPlayer = ! showPlayer;
            proc.library.setSetting ("player", showPlayer);
            resized();
        }
        else if (id == "info")
        {
            showInfo = ! showInfo;
            proc.library.setSetting ("info", showInfo);
            resized();
        }
        else if (id == "settings") showSettings();
        else if (id == "undo") stepHistory (false);
        else if (id == "redo") stepHistory (true);
    }

    void toggleDawPanel (int which)
    {
        dawPanel = dawPanel == which ? 0 : which;
        similarTo.clear();
        resized();
        table.grabKeyboardFocus();
    }

    // Coloca (o quita) Carpetas y Datos en Modo Daw
    void layoutSheet()
    {
        if (! daw) dawPanel = 0;
        sheet.setVisible (dawPanel != 0);
        if (dawPanel != 2) meta.titled = true;
        if (dawPanel != 2 && sheet.view.getViewedComponent() != nullptr)
        {
            sheet.view.setViewedComponent (nullptr, false);
            addChildComponent (meta);
        }
        sheet.view.setVisible (dawPanel == 2);
        if (dawPanel == 0) return;
        sheet.name = dawPanel == 1 ? "Carpetas" : "Datos";
        sheet.refresh.setVisible (dawPanel == 1);
        meta.titled = dawPanel != 2;
        sheet.setBounds (getLocalBounds());
        sheet.toFront (false);
        sheet.repaint();
        if (dawPanel == 2)
        {
            meta.setBounds (0, 0, sheet.content().getWidth(), juce::jmax (540, sheet.content().getHeight()));
            sheet.view.setViewedComponent (&meta, false);
            meta.setVisible (true);
            return;
        }
        auto side = sheet.content().reduced (16, 12);
        const int foldersHeight = juce::jmin (folderModel.getNumRows() * 48, juce::jmax (48, side.getHeight() - 52));
        folderBox.setBounds (side.removeFromTop (foldersHeight));
        side.removeFromTop (4);
        addButton.setBounds (side.removeFromTop (44));
        for (juce::Component* c : { (juce::Component*) &folderBox, (juce::Component*) &addButton })
        {
            c->setVisible (true);
            c->toFront (false);
        }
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
        if (navKey (key) || rangeKey (key)) return true;
        // Recien renombrado con Enter: TAB va al que seguia, no a donde se movio el renombrado
        if (key.getKeyCode() == juce::KeyPress::tabKey && similarTo.isEmpty() && overlay == nullptr
            && selected == afterRename.first && juce::File (afterRename.second).existsAsFile())
        {
            const auto next = afterRename.second;
            afterRename = {};
            navTo (next, 0, false);
            return true;
        }
        if (overlay != nullptr)
        {
            if (key != juce::KeyPress::escapeKey) return false;
            closeMenus();
            return true;
        }
        if (dawPanel != 0 && key == juce::KeyPress::escapeKey) { toggleDawPanel (dawPanel); return true; }
        const auto pressed = Shortcut::of (key);
        for (int i = 0; i < numActions; ++i)
            if (std::find (shortcuts[i].begin(), shortcuts[i].end(), pressed) != shortcuts[i].end()) { run (actions[i].id); return true; }
        if (key.getTextCharacter() == '|' && shortcutText ("preview") == "|") { run ("preview"); return true; }
        if (colourByNumber (key)) return true;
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
        if (key == juce::KeyPress::rightKey) return packArrow (1);
        if (key == juce::KeyPress::leftKey) return packArrow (-1) || backToFolders();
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
                juce::StringArray list;
                for (auto& one : shortcuts[i]) list.add (juce::String (one.mods) + ":" + juce::String (one.code));
                object->setProperty (actions[i].id, list.joinIntoString (","));
            }
            proc.library.setSetting ("shortcuts", juce::var (object));
        };
        shortcutCard->onClose = [this] { closeMenus(); };
        shortcutCard->setSize (540, juce::jmin (ShortcutCard::wantedHeight(), getHeight() - 24));
        shortcutCard->setCentrePosition (getLocalBounds().getCentre());
        openOverlay (*shortcutCard);
        shortcutCard->grabKeyboardFocus();
    }

    void warnTags (int failed)
    {
        if (failed > 0)
            juce::NativeMessageBox::showAsync (juce::MessageBoxOptions()
                .withIconType (juce::MessageBoxIconType::NoIcon)
                .withTitle ("Sample Manager")
                .withMessage ("No se pudieron escribir los datos en " + juce::String (failed) + (failed == 1 ? " archivo" : " archivos")
                              + tr8 (" (abierto en otro programa o de solo lectura). Los datos quedan guardados en Sample Manager."))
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
        view->layout = &columnBar.layout;

        const auto item = rows[(size_t) row];
        const auto path = item.s.file.getFullPathName();
        const juce::Component::SafePointer<Editor> safe (this);

        for (int i = 0; i < numFields; ++i)
        {
            auto& cell = view->cells[i];
            if (cell.file != item.s.file && cell.isBeingEdited()) cell.hideEditor (true);
            view->visible[i] = columnBar.layout.split ? i == 0 : columnBar.visible[i];
            cell.file = item.s.file;
            cell.onTab = [safe, path, i, c = &cell] (bool back)
            {
                if (safe != nullptr) safe->tabFrom (c->targets.isEmpty() ? juce::StringArray (path) : c->targets, i, false, false, back);
            };
            cell.onSide = [safe, path, i, c = &cell] (int step) { if (safe != nullptr) safe->sideStep (*c, path, i, false, step); };
            cell.onRightClick = [safe, row, path, i]
            {
                if (safe == nullptr) return;
                safe->selectForMenu (row);
                safe->showSuggestions (safe->targetsFor (path), i, false);
            };
            cell.events = rowEvents (row);
            cell.getTargets = [safe, path] { return safe != nullptr ? safe->targetsFor (path) : juce::StringArray (path); };
            cell.onCommit = [safe, path, i, c = &cell] (juce::String v)
            {
                if (safe != nullptr) safe->setFieldLater (c->targets.isEmpty() ? juce::StringArray (path) : c->targets, fieldKeys[i], v);
            };
            cell.set (i == 0 ? item.s.shown : fieldOf (item.s, i), i == 0 ? item.s.name : juce::String());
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
        view->sound.onColours = [safe, path]
        {
            juce::MessageManager::callAsync ([safe, path] { if (safe != nullptr) safe->showColourMenu (safe->targetsFor (path)); });
        };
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
        updateCount();
        // Cada dos segundos: si una carpeta se borro por fuera, sus sonidos salen de la lista
        if (++ticks < 60) return;
        ticks = 0;
        if (proc.library.isScanning()) return;
        if (proc.library.changedOnDisk()) { proc.library.refreshFolders(); return; }
        for (auto& folder : watched)
            if (! juce::File (folder).isDirectory())
            {
                watched.clear();
                proc.library.refreshFolders();
                return;
            }
    }

    // Cuantos hay elegidos, desde dos
    void updateCount()
    {
        const int count = table.getNumSelectedRows() > 0 ? selectedPaths().size() : 0;
        const bool show = showCount && count >= 2 && similarTo.isEmpty() && overlay == nullptr && dawPanel == 0;
        if (show)
        {
            const auto column = columnBar.columns().at (soundColumn);
            const juce::String text (count);
            if (countHint.getText() != text) countHint.setText (text, juce::dontSendNotification);
            countHint.setBounds (columnBar.getX() + column.getEnd() - 58, columnBar.getY(), 60, columnBar.getHeight() - 1);
            if (! countHint.isVisible()) { countHint.setVisible (true); countHint.toFront (false); }
        }
        else countHint.setVisible (false);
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
        rememberRecent (field, value.toString().trim());
        if (field == "name") { renameTo (paths, value.toString()); return; }
        for (auto& p : paths) changes.push_back ({ p, field, value });
        // Una etiqueta con color propio manda sobre el color puesto a mano
        if (field == "tag" && ! ruleFor (value.toString(), {}).isEmpty())
            for (auto& p : paths) changes.push_back ({ p, "color", juce::String() });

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

    // El nombre escrito pasa a ser el del archivo original (y va a sus metadatos). Ctrl+Z vuelve atras.
    void renameTo (juce::StringArray paths, const juce::String& typed)
    {
        const auto base = typed.removeCharacters ("<>:\"/\\|?*").trim().trimCharactersAtEnd (" .");
        if (base.isEmpty()) { reload(); return; }
        std::vector<juce::String> ordered (paths.begin(), paths.end());
        std::stable_sort (ordered.begin(), ordered.end(), [] (const juce::String& a, const juce::String& b)
                          { return sortName (juce::File (a).getFileName()).compareNatural (sortName (juce::File (b).getFileName())) < 0; });
        juce::NamedValueSet extra;
        // El color de la palabra recien escrita gana aunque la etiqueta tenga otro
        const auto named = ruleFor ({}, base);
        if (named.isNotEmpty())
        {
            bool tagged = false;
            for (auto& s : all)
                if (paths.contains (s.file.getFullPathName()) && ruleFor (s.tag, {}).isNotEmpty()) tagged = true;
            extra.set ("color", tagged ? named : juce::String());
        }

        std::vector<Library::FileMove> moves;
        std::vector<Library::Change> same;
        juce::StringArray taken;
        for (size_t i = 0; i < ordered.size(); ++i)
        {
            const juce::File from (ordered[i]);
            const auto wanted = ordered.size() > 1 ? base + " " + juce::String ((int) i + 1).paddedLeft ('0', 2) : base;
            const auto ext = from.getFileExtension();
            auto to = from.getSiblingFile (wanted + ext);
            for (int n = 2; taken.contains (to.getFullPathName(), true) || (to.exists() && ! paths.contains (to.getFullPathName(), true)); ++n)
                to = from.getSiblingFile (wanted + " (" + juce::String (n) + ")" + ext);
            taken.add (to.getFullPathName());
            if (to.getFullPathName() != from.getFullPathName()) moves.push_back ({ from, to });
            else same.push_back ({ ordered[i], "name", wanted });
        }
        const auto following = neighbour (paths, false);
        if (! moves.empty())
        {
            applyMoves (moves, true, extra);
            afterRename = { selected, following };
        }
        else
        {
            proc.release();
            warnTags (proc.library.edit (same));
        }
        if (dynamic_cast<juce::TextEditor*> (juce::Component::getCurrentlyFocusedComponent()) == nullptr)
            table.grabKeyboardFocus();
    }

    void reload()
    {
        // Si se esta escribiendo en un dato y la lista cambia de orden, se vuelve a abrir en el mismo sonido
        juce::String typing, typed;
        int typingField = -1;
        bool typingMeta = false;
        if (auto* box = dynamic_cast<juce::TextEditor*> (juce::Component::getCurrentlyFocusedComponent()))
            if (auto* cell = dynamic_cast<EditCell*> (box->getParentComponent()))
                if (isParentOf (cell))
                {
                    for (int i = 0; i < numFields; ++i)
                        if (cell == &meta.cells[i]) { typingField = i; typingMeta = true; typing = meta.sample.file.getFullPathName(); }
                    if (auto* view = dynamic_cast<RowView*> (cell->getParentComponent()))
                        for (int i = 0; i < numFields; ++i)
                            if (cell == &view->cells[i]) { typingField = i; typing = cell->file.getFullPathName(); }
                    typed = box->getText();
                }
        reloadRows();
        if (typingField < 0 || ! juce::File (typing).existsAsFile()) return;
        const int row = rowOf (typing);
        if (row < 0) return;
        auto* view = dynamic_cast<RowView*> (table.getComponentForRowNumber (row));
        if (! typingMeta && view == nullptr) return;
        auto& cell = typingMeta ? meta.cells[typingField] : view->cells[typingField];
        const bool same = typingMeta ? meta.sample.file.getFullPathName() == typing : cell.file.getFullPathName() == typing;
        if (cell.isBeingEdited() && same) return;
        openCell (typing, typingField, typingMeta);
        if (auto* box = dynamic_cast<juce::TextEditor*> (juce::Component::getCurrentlyFocusedComponent())) box->setText (typed, false);
    }

    void reloadRows()
    {
        all = proc.library.snapshot();
        for (auto& s : all)
        {
            if (s.color.isEmpty()) s.color = ruleFor (s.tag, s.name);
            s.shown = hideProducer ? withoutProducer (s.name) : s.name;
        }
        // La lista va en orden alfabetico por lo que se ve
        std::stable_sort (all.begin(), all.end(), [] (const Sample& a, const Sample& b)
                              { return sortName (a.shown).compareNatural (sortName (b.shown)) < 0; });
        searches = stored (searchesKey());
        std::map<juce::String, int> perDir;
        for (auto& s : all) ++perDir[s.file.getParentDirectory().getFullPathName()];
        watched.clear();
        for (auto& d : perDir) watched.add (d.first);
        buildFolders();
        for (auto& f : folderModel.folders) watched.addIfNotAlreadyThere (f);
        folderModel.counts.assign ((size_t) folderModel.folders.size() + 1, 0);
        folderModel.counts[0] = (int) all.size();
        for (int i = 0; i < folderModel.folders.size(); ++i)
        {
            const juce::File dir (folderModel.folders[i]);
            const bool flat = flatFolders.contains (folderModel.folders[i]);
            for (auto& d : perDir)
                if (juce::File (d.first) == dir || (! flat && juce::File (d.first).isAChildOf (dir)))
                    folderModel.counts[(size_t) i + 1] += d.second;
        }
        if (folderFilter.isNotEmpty() && ! juce::File (folderFilter).isDirectory()) folderFilter.clear();
        folderModel.chosen = juce::jmax (0, folderModel.folders.indexOf (folderFilter) + 1);
        folderBox.updateContent();
        folderBox.repaint();

        rebuildChips();
        refresh();
        resized();
    }

    // El Modo Daw guarda sus busquedas aparte
    const char* searchesKey() const { return daw ? "searchesDaw" : "searches"; }
    const char* hiddenKey() const { return daw ? "hiddenTagsDaw" : "hiddenTags"; }

    // Las diez fijas y despues tus busquedas guardadas
    void rebuildChips()
    {
        juce::StringArray names;
        for (auto* n : chipNames) names.add (tr8 (n));
        const auto hiddenTags = stored (hiddenKey());
        if (daw)
        {
            for (auto& h : hiddenTags) names.removeString (h, true);
            // La mas nueva ocupa el sexto lugar; las cinco primeras no se mueven
            for (int k = searches.size(); --k >= 0;)
            {
                const auto q = searches[k];
                const int at = names.indexOf (q, true);
                if ((at >= 0 && at < 5) || hiddenTags.contains (q, true)) continue;
                if (at >= 0) names.remove (at);
                names.insert (juce::jmin (5, names.size()), q);
                break;
            }
            names.removeRange (6, names.size());
        }
        else
        {
            for (auto& q : searches) names.addIfNotAlreadyThere (q, true);
            for (auto& h : hiddenTags) names.removeString (h, true);
        }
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
                settings.set (safe->searchesKey(), toVar (list));
            }
            if (chipIndex (name) >= 0)
            {
                auto hidden = safe->stored (safe->hiddenKey());
                hidden.addIfNotAlreadyThere (name, true);
                settings.set (safe->hiddenKey(), toVar (hidden));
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
        auto hidden = stored (hiddenKey());
        if (hidden.contains (q, true))
        {
            hidden.removeString (q, true);
            proc.library.setSetting (hiddenKey(), toVar (hidden));
        }
        if (daw) { searches.removeString (q, true); searches.add (q); }
        else if (! searches.contains (q, true) && chipIndex (q) < 0) searches.add (q);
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
        proc.library.setSetting (searchesKey(), toVar (searches));
        rebuildChips();
        refresh();
        resized();
    }

    // Coloca las etiquetas en filas y devuelve el alto de la cabecera
    int layoutChips()
    {
        const int top = 66 + headerExtra;
        if (daw)
        {
            // Seis busquedas; la sexta (la nueva) se ensancha segun lo que se escribio
            const int count = juce::jmin (6, chips.size());
            const int perRow = getWidth() < 390 ? 3 : 6, gap = 6, space = getWidth() - 32 - (perRow - 1) * gap;
            int w = juce::jmin (chipWidth, space / perRow);
            const int wide = count == 6 ? juce::jlimit (w, juce::jmax (w, space - (perRow - 1) * 48), chips[5]->idealWidth (8)) : w;
            const int others = juce::jmin (chipWidth, (space - wide) / juce::jmax (1, perRow - 1));
            int x = 16, y = top;
            for (int i = 0; i < chips.size(); ++i)
            {
                chips[i]->setVisible (i < count);
                if (i >= count) continue;
                if (i == perRow) { x = 16; y += chipRowStep; }
                const int mine = i == 5 ? wide : others;
                chips[i]->setBounds (x, y, mine, chipHeight);
                x += mine + gap;
            }
            return headerBase + headerExtra + (count > perRow ? chipRowStep : 0);
        }
        int x = 16, y = top;
        for (auto* b : chips)
        {
            const int w = juce::jmax (chipWidth, b->idealWidth (8));
            if (x + w > (y == top ? (swapSimilar ? colourDots.getX() : similarButton.getX()) - 12 : getWidth() - 16)) { x = 16; y += chipRowStep; }
            const bool fits = y < top + 3 * chipRowStep;
            b->setVisible (fits);
            b->setBounds (x, y, w, chipHeight);
            x += w + 8;
        }
        return headerBase + headerExtra + juce::jmin (2, (y - top) / chipRowStep) * chipRowStep;
    }

    // Cuanto se puede achicar la ventana: mas cuantas menos cosas se vean
    juce::Point<int> minimumSize() const
    {
        const int less = (showPlayer ? 0 : bottomHeight) + (showChips ? 0 : 40);
        if (daw) return { columnBar.layout.splitName ? 390 : 300, juce::jmax (260, 420 - less) };
        const int saves[numFields] = { 0, 90, 54, 50, 80, 130, 78 };
        int hidden = 0;
        for (int i = 1; i < numFields; ++i) if (! columnBar.visible[i]) hidden += saves[i];
        if (! columnBar.visible[0]) hidden += 80;
        const int panels = (showFolders ? sideWidth : 0) + (showMeta ? metaWidth : 0);
        return { juce::jmax (680, panels + juce::jmax (330, 672 - hidden)), juce::jmax (showMeta ? 600 : 420, 600 - less) };
    }

    void applyLimits()
    {
        limits = minimumSize();
        setResizeLimits (limits.x, limits.y, 10000, 10000);
    }

    void updateLimits()
    {
        if (roomW > 0 || makingRoom || minimumSize() == limits) return;
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<Editor> (this)]
        {
            if (safe != nullptr && safe->roomW == 0 && safe->minimumSize() != safe->limits) safe->applyLimits();
        });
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
        favButton.setButtonText (daw ? juce::String() : "Favoritos (" + juce::String (favourites) + ")");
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
        if (folderFilter.isNotEmpty() && ! inFolder (s.file, folderFilter)) return false;
        const auto q = search.getText().trim();
        if (q.isNotEmpty() && ! (s.name + " " + s.author + " " + s.tag + " " + s.comment).containsIgnoreCase (q)) return false;
        if (chipFilter.isNotEmpty())
        {
            const bool saved = searches.contains (chipFilter, true) && chipIndex (chipFilter) < 0;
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

    // El color programado del sonido principal; si no tiene, el de la imagen del pack; si no, el suyo automatico
    juce::String packColour (const std::vector<const Sample*>& items)
    {
        const auto& main = *items.front();
        if (main.color.isNotEmpty()) return main.color;
        for (auto* s : items)
        {
            if (s->image.isEmpty() && ! s->art.isValid()) continue;
            const auto key = s->image.isNotEmpty() ? s->image : s->file.getFullPathName();
            auto found = imageColours.find (key);
            if (found == imageColours.end())
                found = imageColours.emplace (key, dominantColour (s->image.isNotEmpty() ? juce::ImageFileFormat::loadFrom (juce::File (s->image))
                                                                                         : s->art)).first;
            if (found->second.isNotEmpty()) return found->second;
        }
        return colourFor (main).toDisplayString (true);
    }

    void refresh()
    {
        rows.clear();
        // Packs: mismo nombre sin el numero final, en la misma carpeta. Van en su sitio alfabetico.
        std::map<juce::String, std::vector<const Sample*>> groups;
        std::vector<juce::String> order;
        for (auto& s : all)
        {
            if (! passes (s)) continue;
            const auto base = packBase (s.name);
            const auto key = grouping && base.isNotEmpty() && base != s.name
                                 ? s.file.getParentDirectory().getFullPathName() + "|" + base : s.file.getFullPathName();
            if (groups[key].empty()) order.push_back (key);
            groups[key].push_back (&s);
        }
        for (auto& group : groups)
            if (group.second.size() > 1)
                std::stable_sort (group.second.begin(), group.second.end(), [] (const Sample* a, const Sample* b)
                {
                    const int x = packNumber (a->name), y = packNumber (b->name);
                    return x != y ? x < y : sortName (a->name).compareNatural (sortName (b->name)) < 0;
                });
        // Filtro de color: por el color que se ve en la lista (el del pack si no tiene propio)
        if (colourFilter >= 0)
        {
            const juce::Colour wanted (palette[colourFilter]);
            for (auto& group : groups)
            {
                auto& items = group.second;
                const auto pack = items.size() > 1 ? packColour (items) : juce::String();
                const auto* head = items.front();
                items.erase (std::remove_if (items.begin(), items.end(), [&] (const Sample* one)
                {
                    const auto shown = pack.isNotEmpty() && (one == head || one->color.isEmpty()) ? colourFromText (pack)
                                                                                                  : colourFor (*one);
                    return shown != wanted;
                }), items.end());
            }
            order.erase (std::remove_if (order.begin(), order.end(), [&groups] (const juce::String& k) { return groups[k].empty(); }), order.end());
        }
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
            if (first.pack) first.s.color = packColour (items);
            rows.push_back (first);
            if (first.open)
                for (size_t i = 1; i < items.size(); ++i)
                {
                    Row child;
                    child.s = *items[i];
                    child.child = true;
                    child.packKey = key;
                    if (child.s.color.isEmpty()) child.s.color = first.s.color;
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

    // Las filas no cambian de tamano al mover una columna: hay que recolocarlas
    void layoutRows()
    {
        for (int k = 0; k < (int) rows.size(); ++k)
            if (auto* view = table.getComponentForRowNumber (k)) { view->resized(); view->repaint(); }
    }

    void layoutTable()
    {
        const int wanted = (int) rows.size() * rowHeight;
        const int available = juce::jmax (0, tableArea.getHeight());
        table.setBounds (tableArea.withHeight (juce::jmin (wanted, available)));
        table.updateContent();
        columnBar.rowWidth = table.getVisibleContentWidth();
        similarButton.setVisible (! daw && showChips && ! swapSimilar && ! rows.empty());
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

    // La pagina ocupa todo el ancho; solo deja sitio a la barra cuando hace falta desplazarse
    void layoutSimilar()
    {
        similarPage.layout (getWidth(), getHeight());
        if (similarPage.getHeight() > getHeight())
            similarPage.layout (getWidth() - similarView.getScrollBarThickness(), getHeight());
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
        layoutSimilar();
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
            safe->colourCard.reset();
            safe->dataCard.reset();
            safe->modesCard.reset();
            if (safe->roomW > 0)
            {
                const int w = safe->roomW, h = safe->roomH;
                safe->roomW = 0;
                safe->setSize (w, h);
            }
            safe->repaint();
            // El teclado vuelve a la lista, para que Ctrl+Z y las flechas sigan funcionando
            if (safe->similarTo.isEmpty()) safe->table.grabKeyboardFocus();
        });
    }

    void openOverlay (juce::Component& card)
    {
        // En una ventana angosta (Modo Daw) se agranda mientras la tarjeta esta abierta
        const bool anchored = settingsCard.get() == &card || columnCard.get() == &card;
        const int needW = card.getWidth() + 16, needH = card.getBottom() > 0 && anchored ? card.getBottom() + 8 : card.getHeight() + 16;
        if (getWidth() < needW || getHeight() < needH)
        {
            if (roomW == 0) { roomW = getWidth(); roomH = getHeight(); }
            makingRoom = true;
            setSize (juce::jmax (getWidth(), needW), juce::jmax (getHeight(), needH));
            makingRoom = false;
        }
        if (! anchored) card.setCentrePosition (getLocalBounds().getCentre());
        overlay = std::make_unique<Overlay>();
        overlay->card = &card;
        overlay->onDismiss = [this] { closeMenus(); };
        overlay->setBounds (getLocalBounds());
        overlay->addAndMakeVisible (card);
        addAndMakeVisible (*overlay);
        repaint();
    }

    void toggleGrouping()
    {
        grouping = ! grouping;
        if (settingsCard != nullptr) { settingsCard->grouping = grouping; settingsCard->repaint(); }
        proc.library.setSetting ("grouping", grouping);
        refresh();
    }
    void toggleProducer()
    {
        hideProducer = ! hideProducer;
        if (settingsCard != nullptr) { settingsCard->hideProducer = hideProducer; settingsCard->repaint(); }
        proc.library.setSetting ("hideProducer", hideProducer);
        reload();
    }
    // Cambia el boton "Similares" por los colores, y al reves
    void toggleSwap()
    {
        swapSimilar = ! swapSimilar;
        if (settingsCard != nullptr) { settingsCard->swapSimilar = swapSimilar; settingsCard->repaint(); }
        proc.library.setSetting ("swapSimilar", swapSimilar);
        if (! swapSimilar) colourFilter = -1;
        refresh();
        resized();
    }
    void filterColour (int swatch)
    {
        colourFilter = colourFilter == swatch ? -1 : swatch;
        colourDots.chosen = colourFilter;
        colourDots.repaint();
        similarTo.clear();
        refresh();
        resized();
    }

    void showSettings()
    {
        dropCards();
        settingsCard = std::make_unique<SettingsCard>();
        settingsCard->grouping = grouping;
        settingsCard->hideProducer = hideProducer;
        settingsCard->swapSimilar = swapSimilar;
        settingsCard->colour = colour;
        settingsCard->standalone = proc.wrapperType == juce::AudioProcessor::wrapperType_Standalone;
        settingsCard->canRestore = proc.library.canRestore (current());
        settingsCard->setBounds (16, 56, 264, settingsCard->wantedHeight());
        settingsCard->onGrouping = [this] { toggleGrouping(); };
        settingsCard->onProducer = [this] { toggleProducer(); };
        settingsCard->onSwap = [this] { toggleSwap(); };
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
        settingsCard->onColours = [safe = juce::Component::SafePointer<Editor> (this)]
        {
            juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->showColours(); });
        };
        settingsCard->onRestore = [safe = juce::Component::SafePointer<Editor> (this)]
        {
            juce::MessageManager::callAsync ([safe]
            {
                if (safe == nullptr) return;
                const auto paths = safe->current();
                safe->closeMenus();
                safe->proc.stop();
                safe->proc.release();
                safe->marked.clear();
                const int failed = safe->proc.library.restore (paths);
                safe->reload();
                safe->warn (failed);
            });
        };
        settingsCard->onAudio = [safe = juce::Component::SafePointer<Editor> (this)]
        {
            juce::MessageManager::callAsync ([safe] { if (safe != nullptr) { safe->closeMenus(); safe->showAudio(); } });
        };
        settingsCard->onPreset = [this] { showPresetMenu(); };
        settingsCard->onModes = [safe = juce::Component::SafePointer<Editor> (this)]
        {
            juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->showModes(); });
        };
        settingsCard->onData = [safe = juce::Component::SafePointer<Editor> (this)]
        {
            juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->showData(); });
        };
        openOverlay (*settingsCard);
    }

    void showColumnMenu (int x)
    {
        dropCards();
        columnCard = std::make_unique<ColumnCard>();
        for (int i = 0; i < numFields; ++i) columnCard->visible[i] = columnBar.visible[i];
        if (daw)
        {
            columnCard->count = 1;
            columnCard->visible[0] = columnBar.layout.splitName;
            columnCard->panels = true;
            columnCard->onPanel = [this, weak = juce::Component::SafePointer<Editor> (this)] (int which)
            {
                closeMenus();
                juce::MessageManager::callAsync ([safe = weak, which]
                {
                    if (safe != nullptr) safe->toggleDawPanel (which);
                });
            };
        }
        columnCard->setBounds (juce::jlimit (0, getWidth() - 190, columnBar.getX() + x), columnBar.getY() + 34, 190, columnCard->closeAt() + 50);
        columnCard->onClose = [this] { closeMenus(); };
        columnCard->onToggle = [this] (int i)
        {
            if (daw)
            {
                columnBar.layout.splitName = columnCard->visible[0] = ! columnBar.layout.splitName;
                proc.library.setSetting ("dawName", columnBar.layout.splitName);
                columnCard->repaint();
                columnBar.repaint();
                table.updateContent();
                layoutRows();
                applyLimits();
                return;
            }
            const bool now = ! columnBar.visible[i];
            columnBar.visible[i] = meta.visible[i] = columnCard->visible[i] = now;
            int mask = 0;
            for (int k = 0; k < numFields; ++k) if (columnBar.visible[k]) mask |= 1 << k;
            proc.library.setSetting ("columns", mask);
            updateLimits();
            columnCard->repaint();
            columnBar.repaint();
            meta.resized();
            meta.repaint();
            table.updateContent();
            layoutRows();
        };
        openOverlay (*columnCard);
    }

    SampleManagerProcessor& proc;
    Theme theme;
    TitleButton title;
    juce::TextEditor search;
    Pill bpmButton { "BPM" }, keyButton { "Nota" }, loopButton { "Loop" }, shotButton { "One Shot" },
         favButton { "Favoritos (0)" }, addButton { "+ Agregar" }, similarButton { "Similares" };
    CheckLabel metaButton { "Datos" }, foldersButton { "Carpetas" };
    juce::Label dragHint;
    std::unique_ptr<RenameCard> renameCard;
    std::unique_ptr<ShortcutCard> shortcutCard;
    std::unique_ptr<PromptCard> promptCard;
    std::unique_ptr<ColourCard> colourCard;
    std::unique_ptr<DataCard> dataCard;
    std::unique_ptr<ModesCard> modesCard;
    bool daw = false, makingRoom = false, deleteAsked = false, showInfo = true;
    int dawPanel = 0;   // Modo Daw: 1 = Carpetas, 2 = Datos, encima de toda la ventana
    DawSheet sheet;
    int headerExtra = 0, ticks = 0;
    juce::StringArray watched;
    juce::Point<int> limits;
    int roomW = 0, roomH = 0;   // tamano de la ventana antes de agrandarla para una tarjeta
    bool coloursOnly = false;
    std::vector<ColourRule> rules;
    std::map<juce::String, juce::String> followed;   // ruta antigua -> nueva
    struct Nav { juce::String path; int field = 0; bool inMeta = false, pending = false; int serial = 0; } nav;
    std::pair<juce::String, juce::String> afterRename;   // renombrado, y el que iba despues
    juce::SparseSet<int> rangeSet;
    int rangeAnchor = 0, rangeCursor = 0, pickSerial = 0;
    RefreshIcon refreshButton;
    CountLabel countHint;
    ColourDots colourDots;
    RenameCard::PreviewKeys gapKeys, folderKeys;
    struct FolderDrag : juce::MouseListener
    {
        Editor* owner = nullptr;
        void mouseDrag (const juce::MouseEvent& e) override;
        void mouseUp (const juce::MouseEvent& e) override;
    } folderDrag;
    bool showChips = true, showPlayer = true;
    std::vector<Shortcut> shortcuts[numActions];
    std::map<juce::String, juce::String> imageColours;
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
    juce::StringArray flatFolders;
    bool swapSimilar = false, showCount = true;
    int colourFilter = -1;
    juce::String bpmFilter;
    int colour = 0;
    bool grouping = true, hideProducer = false, showMeta = false, dropping = false, onlyLoop = false, onlyShot = false, onlyFav = false;
};

void Editor::FolderDrag::mouseDrag (const juce::MouseEvent& e) { if (owner != nullptr) owner->folderDragged (e, false); }
void Editor::FolderDrag::mouseUp (const juce::MouseEvent& e) { if (owner != nullptr) owner->folderDragged (e, true); }
} // namespace

juce::AudioProcessorEditor* SampleManagerProcessor::createEditor() { return new Editor (*this); }
