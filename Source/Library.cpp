#include "Library.h"
#include <map>

namespace
{
const char* audioPattern = "*.wav;*.mp3;*.aif;*.aiff;*.flac;*.ogg";

juce::var makeObject() { return juce::var (new juce::DynamicObject()); }

// ---------- ID3v2.3 / 2.4 (MP3, y bloques "id3 " dentro de WAV/AIFF) ----------
juce::String id3Text (const juce::uint8* d, int n, int encoding)
{
    if (n <= 0) return {};
    if (encoding == 1 || encoding == 2)
    {
        bool big = encoding == 2;
        if (n >= 2 && d[0] == 0xfe && d[1] == 0xff) { big = true; d += 2; n -= 2; }
        else if (n >= 2 && d[0] == 0xff && d[1] == 0xfe) { big = false; d += 2; n -= 2; }
        juce::String out;
        for (int i = 0; i + 1 < n; i += 2)
        {
            auto c = (juce::juce_wchar) (big ? (d[i] << 8 | d[i + 1]) : (d[i + 1] << 8 | d[i]));
            if (c == 0) break;
            if (c >= 0xd800 && c <= 0xdfff) continue;
            out += juce::String::charToString (c);
        }
        return out.trim();
    }
    int len = 0;
    while (len < n && d[len] != 0) ++len;
    if (encoding == 3) return juce::String::fromUTF8 ((const char*) d, len).trim();
    juce::String out;
    for (int i = 0; i < len; ++i) out += juce::String::charToString ((juce::juce_wchar) d[i]);
    return out.trim();
}

int terminatorEnd (const juce::uint8* d, int n, int from, int encoding)
{
    const bool wide = encoding == 1 || encoding == 2;
    for (int i = from; i < n; i += wide ? 2 : 1)
        if (d[i] == 0 && (! wide || (i + 1 < n && d[i + 1] == 0)))
            return i + (wide ? 2 : 1);
    return n;
}

void parseId3 (const juce::MemoryBlock& block, Sample& s)
{
    auto* p = static_cast<const juce::uint8*> (block.getData());
    const int total = (int) block.getSize();
    if (total < 10 || memcmp (p, "ID3", 3) != 0 || p[3] < 3) return;
    const bool v4 = p[3] == 4;
    auto synchsafe = [] (const juce::uint8* q) { return (q[0] << 21) | (q[1] << 14) | (q[2] << 7) | q[3]; };
    auto plain = [] (const juce::uint8* q) { return (int) juce::ByteOrder::bigEndianInt (q); };
    const int end = juce::jmin (total, 10 + synchsafe (p + 6));
    int pos = 10;
    if (p[5] & 0x40 && pos + 4 <= end) pos += v4 ? synchsafe (p + pos) : plain (p + pos) + 4;

    while (pos >= 10 && pos + 10 <= end && p[pos] != 0)
    {
        const juce::String id (reinterpret_cast<const char*> (p + pos), 4);
        const int size = v4 ? synchsafe (p + pos + 4) : plain (p + pos + 4);
        const auto* d = p + pos + 10;
        if (size <= 0 || size > end - pos - 10) break;
        const int enc = d[0];

        if (id == "TPE1") s.author = id3Text (d + 1, size - 1, enc);
        else if (id == "TBPM") s.bpm = id3Text (d + 1, size - 1, enc);
        else if (id == "TKEY") s.key = id3Text (d + 1, size - 1, enc);
        else if (id == "TCON") s.tag = id3Text (d + 1, size - 1, enc);
        else if (id == "COMM" && size > 4)
        {
            const int start = terminatorEnd (d, size, 4, enc);
            s.comment = id3Text (d + start, size - start, enc);
        }
        else if (id == "APIC" && size > 4)
        {
            const int mimeEnd = terminatorEnd (d, size, 1, 0);
            const int start = terminatorEnd (d, size, mimeEnd + 1, enc);
            if (start < size) s.art = juce::ImageFileFormat::loadFrom (d + start, (size_t) (size - start));
        }
        pos += 10 + size;
    }
}

void readTags (const juce::File& f, Sample& s)
{
    juce::FileInputStream in (f);
    if (! in.openedOk()) return;
    char head[12] = {};
    in.read (head, 12);
    auto readBlock = [&] (juce::int64 at, juce::int64 size)
    {
        juce::MemoryBlock mb;
        in.setPosition (at);
        in.readIntoMemoryBlock (mb, (int) juce::jlimit ((juce::int64) 0, (juce::int64) 16000000, size));
        parseId3 (mb, s);
    };
    if (memcmp (head, "ID3", 3) == 0) { readBlock (0, 16000000); return; }

    const bool riff = memcmp (head, "RIFF", 4) == 0, aiff = memcmp (head, "FORM", 4) == 0;
    if (! riff && ! aiff) return;
    juce::int64 pos = 12;
    while (pos + 8 <= in.getTotalLength())
    {
        in.setPosition (pos);
        char id[4];
        if (in.read (id, 4) != 4) break;
        const auto size = (juce::int64) (juce::uint32) (riff ? in.readInt() : in.readIntBigEndian());
        if (memcmp (id, "id3 ", 4) == 0 || memcmp (id, "ID3 ", 4) == 0) { readBlock (pos + 8, size); return; }
        pos += 8 + size + (size & 1);
    }
}

void guessFromName (Sample& s)
{
    auto words = juce::StringArray::fromTokens (s.name, " _-()[].", "");
    words.removeEmptyStrings();
    for (int i = 0; i < words.size(); ++i)
    {
        auto w = words[i];
        auto lower = w.toLowerCase();
        if (s.bpm.isEmpty() && lower.endsWith ("bpm"))
        {
            auto number = lower.dropLastCharacters (3);
            if (number.isEmpty() && i > 0) number = words[i - 1];
            if (number.containsOnly ("0123456789") && number.getIntValue() >= 40 && number.getIntValue() <= 250) s.bpm = number;
        }
        if (s.key.isEmpty() && juce::String ("ABCDEFG").containsChar (w[0]))
        {
            auto rest = w.substring (1);
            const bool accidental = rest.startsWithChar ('#') || rest.startsWithChar ('b');
            if (accidental) rest = rest.substring (1);
            if (rest == "m" || rest == "min" || rest == "maj" || (accidental && rest.isEmpty())) s.key = w;
        }
    }
    if (s.tag.isEmpty())
    {
        const char* pairs[][2] = { { "kick", "Kick" }, { "snare", "Snare" }, { "clap", "Clap" }, { "hat", "Hi-Hat" },
            { "conga", "Conga" }, { "perc", "Perc" }, { "shaker", "Perc" }, { "bass", "Bass" }, { "808", "808" },
            { "drum", "Drums" }, { "vocal", "Voz" }, { "vox", "Voz" }, { "synth", "Synth" }, { "guitar", "Guitarra" },
            { "piano", "Piano" }, { "pad", "Pad" }, { "fx", "FX" } };
        const auto lower = s.name.toLowerCase();
        for (auto& p : pairs)
            if (lower.contains (p[0])) { s.tag = p[1]; break; }
    }
}
} // namespace

Library::Library() : juce::Thread ("Sample scan")
{
    formats.registerBasicFormats();
    edits = makeObject();
    settings = makeObject();
    store = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                .getChildFile ("SampleManager").getChildFile ("library.json");
    load();
    rescan();
}

Library::~Library() { stopThread (10000); }

void Library::load()
{
    auto json = juce::JSON::parse (store);
    if (auto* a = json["folders"].getArray()) for (auto& v : *a) folders.add (v.toString());
    if (auto* a = json["files"].getArray()) for (auto& v : *a) looseFiles.add (v.toString());
    if (json["edits"].isObject()) edits = json["edits"];
    if (json["settings"].isObject()) settings = json["settings"];
}

void Library::save() const
{
    const juce::ScopedLock sl (lock);
    auto root = makeObject();
    juce::Array<juce::var> f, l;
    for (auto& s : folders) f.add (s);
    for (auto& s : looseFiles) l.add (s);
    root.getDynamicObject()->setProperty ("folders", f);
    root.getDynamicObject()->setProperty ("files", l);
    root.getDynamicObject()->setProperty ("edits", edits);
    root.getDynamicObject()->setProperty ("settings", settings);
    store.getParentDirectory().createDirectory();
    store.replaceWithText (juce::JSON::toString (root));
}

void Library::rescan()
{
    stopThread (10000);
    startThread();
}

void Library::addPaths (const juce::StringArray& paths)
{
    bool changed = false;
    const auto before = capture();
    {
        const juce::ScopedLock sl (lock);
        for (auto& p : paths)
        {
            juce::File f (p);
            if (f.isDirectory()) changed = folders.addIfNotAlreadyThere (p) || changed;
            else if (f.existsAsFile() && f.hasFileExtension ("wav;mp3;aif;aiff;flac;ogg"))
                changed = looseFiles.addIfNotAlreadyThere (p) || changed;
        }
    }
    if (changed) { remember (before); save(); rescan(); sendChangeMessage(); }
}

void Library::removeFolder (const juce::String& path)
{
    stopThread (10000);
    remember (capture());
    {
        const juce::ScopedLock sl (lock);
        folders.removeString (path);
    }
    save();
    startThread();
    sendChangeMessage();
}

Sample Library::analyse (const juce::File& file)
{
    Sample s;
    s.file = file;
    s.name = file.getFileNameWithoutExtension();
    s.format = file.getFileExtension().substring (1).toUpperCase();
    readTags (file, s);

    std::unique_ptr<juce::AudioFormatReader> r (formats.createReaderFor (file));
    if (r == nullptr || r->sampleRate <= 0 || r->lengthInSamples <= 0) return s;
    s.rate = r->sampleRate;
    s.channels = (int) r->numChannels;
    s.seconds = (double) r->lengthInSamples / r->sampleRate;

    const int bins = 200;
    s.peaks.assign (bins, 0.0f);
    const auto length = juce::jmin (r->lengthInSamples, (juce::int64) (r->sampleRate * 600));
    juce::AudioBuffer<float> buffer (juce::jmin (2, (int) r->numChannels), 32768);
    double energy = 0, diffEnergy = 0;
    juce::int64 crossings = 0;
    float previous = 0, peak = 0;

    for (juce::int64 pos = 0; pos < length && ! threadShouldExit(); pos += buffer.getNumSamples())
    {
        const int n = (int) juce::jmin ((juce::int64) buffer.getNumSamples(), length - pos);
        r->read (&buffer, 0, n, pos, true, true);
        for (int i = 0; i < n; ++i)
        {
            float v = buffer.getSample (0, i);
            if (buffer.getNumChannels() > 1) v = 0.5f * (v + buffer.getSample (1, i));
            auto& bin = s.peaks[(size_t) juce::jmin ((juce::int64) bins - 1, (pos + i) * bins / length)];
            bin = juce::jmax (bin, std::abs (v));
            peak = juce::jmax (peak, std::abs (v));
            energy += (double) v * v;
            diffEnergy += (double) (v - previous) * (v - previous);
            if ((v >= 0) != (previous >= 0)) ++crossings;
            previous = v;
        }
    }

    // Rasgos simples: envolvente (16), duracion, cruces por cero, brillo y factor de cresta
    for (int i = 0; i < 16; ++i)
    {
        float sum = 0;
        for (int j = i * bins / 16; j < (i + 1) * bins / 16; ++j) sum += s.peaks[(size_t) j];
        s.features[(size_t) i] = peak > 0 ? sum / (bins / 16.0f) / peak : 0.0f;
    }
    const double rms = std::sqrt (energy / (double) length);
    s.features[16] = (float) (std::log (1.0 + s.seconds) * 1.5);
    s.features[17] = (float) ((double) crossings / (double) length * 6.0);
    s.features[18] = (float) (energy > 0 ? std::sqrt (diffEnergy / energy) * 2.0 : 0.0);
    s.features[19] = (float) (peak > 0 ? rms / peak * 2.0 : 0.0);

    guessFromName (s);
    s.loop = s.name.containsIgnoreCase ("loop") || s.bpm.isNotEmpty() || s.seconds > 2.5;
    s.type = s.loop ? "Loop" : "One Shot";
    return s;
}

void Library::applyEdits (Sample& s) const
{
    auto e = edits.getProperty (juce::Identifier ("f" + juce::String::toHexString (s.file.getFullPathName().hashCode64())), {});
    auto get = [&] (const char* key, juce::String& target) { if (e.hasProperty (key)) target = e[key].toString(); };
    get ("name", s.name); get ("author", s.author); get ("bpm", s.bpm); get ("key", s.key);
    get ("comment", s.comment); get ("tag", s.tag); get ("image", s.image); get ("color", s.color);
    if (e["type"].toString().isNotEmpty()) s.type = e["type"].toString();
    s.loop = s.type.equalsIgnoreCase ("Loop");
    s.favorite = (bool) e.getProperty ("favorite", false);
}

void Library::run()
{
    juce::Array<juce::File> files;
    juce::StringArray dirs, loose;
    {
        const juce::ScopedLock sl (lock);
        dirs = folders;
        loose = looseFiles;
    }
    for (auto& d : dirs)
        for (const auto& entry : juce::RangedDirectoryIterator (juce::File (d), true, audioPattern, juce::File::findFiles))
        {
            if (threadShouldExit()) return;
            files.addIfNotAlreadyThere (entry.getFile());
        }
    for (auto& p : loose)
        if (juce::File (p).existsAsFile()) files.addIfNotAlreadyThere (juce::File (p));

    std::vector<Sample> known, result;
    {
        const juce::ScopedLock sl (lock);
        known = samples;
    }
    std::map<juce::String, const Sample*> cache;
    for (auto& s : known) cache[s.file.getFullPathName()] = &s;

    int done = 0;
    for (auto& f : files)
    {
        if (threadShouldExit()) return;
        auto hit = cache.find (f.getFullPathName());
        auto s = hit != cache.end() ? *hit->second : analyse (f);
        result.push_back (std::move (s));
        if (++done % 100 == 0)
        {
            {
                const juce::ScopedLock sl (lock);
                samples = result;
            }
            sendChangeMessage();
        }
    }
    if (threadShouldExit()) return;
    std::sort (result.begin(), result.end(), [] (const Sample& a, const Sample& b)
               { return a.file.getFileName().compareNatural (b.file.getFileName()) < 0; });
    {
        const juce::ScopedLock sl (lock);
        samples = std::move (result);
    }
    sendChangeMessage();
}

namespace
{
juce::Identifier idFor (const juce::String& path) { return juce::Identifier ("f" + juce::String::toHexString (path.hashCode64())); }
bool byFileName (const Sample& a, const Sample& b) { return a.file.getFileName().compareNatural (b.file.getFileName()) < 0; }
}

void Library::edit (const std::vector<Change>& changes, const juce::NamedValueSet& newSettings)
{
    const auto before = capture();
    {
        const juce::ScopedLock sl (lock);
        for (auto& c : changes)
        {
            const auto id = idFor (c.path);
            if (! edits.getProperty (id, {}).isObject()) edits.getDynamicObject()->setProperty (id, makeObject());
            edits.getProperty (id, {}).getDynamicObject()->setProperty (c.field, c.value);
        }
        for (int i = 0; i < newSettings.size(); ++i)
            settings.getDynamicObject()->setProperty (newSettings.getName (i), newSettings.getValueAt (i));
    }
    remember (before);
    save();
    sendChangeMessage();
}

Library::State Library::capture() const
{
    const juce::ScopedLock sl (lock);
    return { edits.clone(), settings.getProperty ("searches", {}).clone(), settings.getProperty ("hiddenTags", {}).clone(),
             folders, looseFiles, {} };
}

void Library::remember (State state)
{
    undoStack.push_back (std::move (state));
    if (undoStack.size() > 100) undoStack.erase (undoStack.begin());
    redoStack.clear();
}

// Mueve archivos en el disco sin sobrescribir nunca; devuelve lo que de verdad se movio
std::vector<Library::FileMove> Library::moveOnDisk (const std::vector<FileMove>& moves, int& failed)
{
    // Primero a un nombre temporal, para poder renumerar "01, 02" sin choques entre ellos
    std::vector<std::pair<juce::File, FileMove>> waiting;
    for (size_t i = 0; i < moves.size(); ++i)
    {
        const auto& m = moves[i];
        const auto temp = m.from.getSiblingFile ("~sm" + juce::String ((int) i) + "-" + m.from.getFileName()).getNonexistentSibling();
        if (m.from.existsAsFile() && m.from.moveFileTo (temp)) waiting.push_back ({ temp, m });
        else ++failed;
    }

    std::vector<FileMove> done;
    for (auto& w : waiting)
    {
        auto target = w.second.to;
        if (target.exists()) target = target.getNonexistentSibling();
        target.getParentDirectory().createDirectory();
        if (w.first.moveFileTo (target)) done.push_back ({ w.second.from, target });
        else { w.first.moveFileTo (w.second.from); ++failed; }
    }
    return done;
}

// Actualiza la lista en memoria despues de mover (con el candado cogido)
void Library::relocate (const std::vector<FileMove>& done)
{
    std::vector<bool> updated (samples.size(), false);
    for (auto& d : done)
    {
        for (size_t k = 0; k < samples.size(); ++k)
            if (! updated[k] && samples[k].file == d.from)
            {
                updated[k] = true;
                samples[k].file = d.to;
                samples[k].name = d.to.getFileNameWithoutExtension();
                break;
            }
        const int loose = looseFiles.indexOf (d.from.getFullPathName());
        if (loose >= 0) looseFiles.set (loose, d.to.getFullPathName());
    }
    std::sort (samples.begin(), samples.end(), byFileName);
}

juce::StringArray Library::moveFiles (const std::vector<FileMove>& moves, bool renaming, int& failed)
{
    stopThread (10000);
    failed = 0;
    auto before = capture();
    before.moves = moveOnDisk (moves, failed);
    const auto& done = before.moves;

    juce::StringArray result;
    {
        const juce::ScopedLock sl (lock);
        std::vector<juce::var> kept;
        for (auto& d : done)
        {
            auto e = edits.getProperty (idFor (d.from.getFullPathName()), {}).clone();
            if (! e.isObject()) e = makeObject();
            if (renaming)
            {
                // Lo que se habia deducido del nombre antiguo (BPM, nota, etiqueta, tipo) no se pierde
                for (auto& s : samples)
                    if (s.file == d.from)
                    {
                        const std::pair<const char*, juce::String> guessed[] = { { "bpm", s.bpm }, { "key", s.key }, { "tag", s.tag }, { "type", s.type } };
                        for (auto& g : guessed)
                            if (g.second.isNotEmpty() && ! e.hasProperty (g.first)) e.getDynamicObject()->setProperty (g.first, g.second);
                        break;
                    }
                e.getDynamicObject()->setProperty ("name", d.to.getFileNameWithoutExtension());
            }
            kept.push_back (e);
        }
        for (auto& d : done) edits.getDynamicObject()->removeProperty (idFor (d.from.getFullPathName()));
        for (size_t i = 0; i < done.size(); ++i)
        {
            edits.getDynamicObject()->setProperty (idFor (done[i].to.getFullPathName()), kept[i]);
            result.add (done[i].to.getFullPathName());
        }
        relocate (done);
    }
    if (! done.empty()) remember (std::move (before));
    save();
    startThread();
    sendChangeMessage();
    return result;
}

bool Library::step (std::vector<State>& from, std::vector<State>& to, int& failed)
{
    failed = 0;
    if (from.empty()) return false;
    stopThread (10000);
    const auto target = std::move (from.back());
    from.pop_back();
    auto current = capture();

    std::vector<FileMove> back;
    for (auto& m : target.moves) back.push_back ({ m.to, m.from });
    current.moves = moveOnDisk (back, failed);

    {
        const juce::ScopedLock sl (lock);
        edits = target.edits.clone();
        // Si un archivo no pudo volver a su sitio exacto, sus datos le acompanan
        for (auto& m : back)
        {
            auto actual = m.from;
            for (auto& d : current.moves)
                if (d.from == m.from) actual = d.to;
            if (actual == m.to) continue;
            const auto e = edits.getProperty (idFor (m.to.getFullPathName()), {});
            if (e.isObject()) edits.getDynamicObject()->setProperty (idFor (actual.getFullPathName()), e);
        }
        settings.getDynamicObject()->setProperty ("searches", target.searches.clone());
        settings.getDynamicObject()->setProperty ("hiddenTags", target.hiddenTags.clone());
        folders = target.folders;
        looseFiles = target.looseFiles;
        for (auto& m : back)
        {
            auto actual = m.from;
            for (auto& d : current.moves)
                if (d.from == m.from) actual = d.to;
            const int loose = looseFiles.indexOf (m.to.getFullPathName());
            if (loose >= 0 && actual != m.to) looseFiles.set (loose, actual.getFullPathName());
        }
        relocate (current.moves);
    }
    to.push_back (std::move (current));
    save();
    startThread();
    sendChangeMessage();
    return true;
}

std::vector<Sample> Library::snapshot() const
{
    const juce::ScopedLock sl (lock);
    auto result = samples;
    for (auto& s : result) applyEdits (s);
    return result;
}

juce::StringArray Library::getFolders() const
{
    const juce::ScopedLock sl (lock);
    return folders;
}

juce::var Library::getSetting (const juce::String& name, const juce::var& fallback) const
{
    const juce::ScopedLock sl (lock);
    return settings.getProperty (juce::Identifier (name), fallback);
}

void Library::setSetting (const juce::String& name, const juce::var& value)
{
    {
        const juce::ScopedLock sl (lock);
        settings.getDynamicObject()->setProperty (juce::Identifier (name), value);
    }
    save();
}
