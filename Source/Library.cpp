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

// Lo que solo se usa al leer: el titulo cuenta como nombre si lo escribio este programa
struct Extra { juce::String title; bool ownTitle = false; };

void parseId3 (const juce::MemoryBlock& block, Sample& s, Extra& extra)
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

        if (id == "TIT2") extra.title = id3Text (d + 1, size - 1, enc);
        else if (id == "TXXX" && size > 1)
        {
            const int start = terminatorEnd (d, size, 1, enc);
            const auto what = id3Text (d + 1, start - 1, enc);
            const auto value = id3Text (d + start, size - start, enc);
            if (what.equalsIgnoreCase ("TYPE")) s.type = value;
            else if (what.equalsIgnoreCase ("SM_COLOR")) s.color = value;
            else if (what.equalsIgnoreCase ("SM_NAME")) extra.ownTitle = true;
        }
        else if (id == "TPE1") s.author = id3Text (d + 1, size - 1, enc);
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

void readTags (const juce::File& f, Sample& s, Extra& extra)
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
        parseId3 (mb, s, extra);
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

// ---------- Escritura de ID3v2 ----------
using Frames = std::map<juce::String, juce::String>;

struct Frame { juce::String id; juce::uint8 flags[2] = { 0, 0 }; juce::MemoryBlock data; };

int synchsafeAt (const juce::uint8* q) { return ((q[0] & 127) << 21) | ((q[1] & 127) << 14) | ((q[2] & 127) << 7) | (q[3] & 127); }

void putSize (juce::MemoryOutputStream& out, int size, bool synchsafe)
{
    if (synchsafe) for (int shift : { 21, 14, 7, 0 }) out.writeByte ((char) ((size >> shift) & 127));
    else out.writeIntBigEndian (size);
}

bool isAscii (const juce::String& s)
{
    for (auto p = s.getCharPointer(); ! p.isEmpty();)
        if (p.getAndAdvance() > 126) return false;
    return true;
}

// Texto en ISO-8859-1 si es simple, y en UTF-16 si lleva tildes o enes
void putText (juce::MemoryOutputStream& out, const juce::String& s, bool wide, bool terminate)
{
    if (! wide)
    {
        out.write (s.toRawUTF8(), s.getNumBytesAsUTF8());
        if (terminate) out.writeByte (0);
        return;
    }
    out.writeByte ((char) 0xff);
    out.writeByte ((char) 0xfe);
    for (auto p = s.toUTF16(); *p.getAddress() != 0;)
    {
        auto* unit = p.getAddress();
        out.writeShort ((short) *unit);
        p = juce::CharPointer_UTF16 (unit + 1);
    }
    if (terminate) out.writeShort (0);
}

juce::MemoryBlock makeBody (const juce::String& key, const juce::String& value)
{
    const bool wide = ! isAscii (value);
    juce::MemoryOutputStream out;
    out.writeByte (wide ? 1 : 0);
    if (key == "COMM") { out.write ("eng", 3); putText (out, {}, wide, true); }
    else if (key.startsWith ("TXXX:")) putText (out, key.substring (5), wide, true);
    putText (out, value, wide, false);
    return out.getMemoryBlock();
}

// El nombre interno de una trama: "TPE1", "COMM" (sin descripcion) o "TXXX:TYPE"
juce::String keyOf (const Frame& f, juce::String* value = nullptr)
{
    auto* d = static_cast<const juce::uint8*> (f.data.getData());
    const int size = (int) f.data.getSize();
    if (size < 1) return f.id;
    const int enc = d[0];
    if (f.id == "COMM")
    {
        if (size < 4) return f.id;
        const int start = terminatorEnd (d, size, 4, enc);
        if (id3Text (d + 4, start - 4, enc).isNotEmpty()) return "COMM:other";
        if (value != nullptr) *value = id3Text (d + start, size - start, enc);
        return f.id;
    }
    if (f.id == "TXXX")
    {
        const int start = terminatorEnd (d, size, 1, enc);
        if (value != nullptr) *value = id3Text (d + start, size - start, enc);
        return "TXXX:" + id3Text (d + 1, start - 1, enc).toUpperCase();
    }
    if (value != nullptr) *value = id3Text (d + 1, size - 1, enc);
    return f.id;
}

// false = etiqueta que no se sabe reescribir sin perder datos: mejor no tocar el archivo
bool splitTag (const juce::MemoryBlock& tag, int& version, std::vector<Frame>& frames)
{
    auto* p = static_cast<const juce::uint8*> (tag.getData());
    if (tag.getSize() < 10 || memcmp (p, "ID3", 3) != 0 || (p[3] != 3 && p[3] != 4)) return false;
    version = p[3];
    const bool v4 = version == 4, unsync = (p[5] & 0x80) != 0;
    if (v4 && unsync) return false;
    const int size = synchsafeAt (p + 6);
    if (size + 10 > (int) tag.getSize()) return false;

    juce::MemoryOutputStream plain;
    for (int i = 10; i < 10 + size; ++i)
    {
        plain.writeByte ((char) p[i]);
        if (unsync && p[i] == 0xff && i + 1 < 10 + size && p[i + 1] == 0) ++i;
    }
    auto* q = static_cast<const juce::uint8*> (plain.getData());
    const int end = (int) plain.getDataSize();
    int pos = 0;
    if ((p[5] & 0x40) != 0 && end >= 4) pos = v4 ? synchsafeAt (q) : (int) juce::ByteOrder::bigEndianInt (q) + 4;

    while (pos >= 0 && pos + 10 <= end && q[pos] != 0)
    {
        for (int i = 0; i < 4; ++i)
            if (! juce::String ("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789").containsChar ((juce::juce_wchar) q[pos + i])) return false;
        const int n = v4 ? synchsafeAt (q + pos + 4) : (int) juce::ByteOrder::bigEndianInt (q + pos + 4);
        if (n < 0 || n > end - pos - 10) return false;
        Frame f;
        f.id = juce::String (reinterpret_cast<const char*> (q + pos), 4);
        f.flags[0] = q[pos + 8];
        f.flags[1] = q[pos + 9];
        f.data.append (q + pos + 10, (size_t) n);
        frames.push_back (std::move (f));
        pos += 10 + n;
    }
    return true;
}

juce::MemoryBlock joinTag (int version, const std::vector<Frame>& frames)
{
    juce::MemoryOutputStream body;
    for (auto& f : frames)
    {
        body.write (f.id.toRawUTF8(), 4);
        putSize (body, (int) f.data.getSize(), version == 4);
        body.write (f.flags, 2);
        body.write (f.data.getData(), f.data.getSize());
    }
    body.writeRepeatedByte (0, 1024);
    juce::MemoryOutputStream tag;
    tag.write ("ID3", 3);
    tag.writeByte ((char) version);
    tag.writeByte (0);
    tag.writeByte (0);
    putSize (tag, (int) body.getDataSize(), true);
    tag.write (body.getData(), body.getDataSize());
    return tag.getMemoryBlock();
}

// Donde esta la etiqueta dentro del archivo, y que trozos hay que copiar tal cual
struct Layout
{
    enum Kind { mp3, riff, aiff } kind = mp3;
    juce::MemoryBlock tag;
    juce::int64 audioStart = 0;                                  // MP3
    std::vector<std::pair<juce::int64, juce::int64>> chunks;     // WAV / AIFF: inicio y largo
    juce::int64 tail = 0;                                        // bytes despues del contenedor
};

bool readLayout (const juce::File& file, Layout& l)
{
    juce::FileInputStream in (file);
    if (! in.openedOk()) return false;
    const auto length = in.getTotalLength();
    juce::uint8 head[12] = {};
    if (in.read (head, 12) != 12) return false;

    if (memcmp (head, "RIFF", 4) == 0 && memcmp (head + 8, "WAVE", 4) == 0) l.kind = Layout::riff;
    else if (memcmp (head, "FORM", 4) == 0 && memcmp (head + 8, "AIF", 3) == 0) l.kind = Layout::aiff;
    else
    {
        if (! file.hasFileExtension ("mp3")) return false;
        if (memcmp (head, "ID3", 3) != 0) return true;
        const juce::int64 size = 10 + synchsafeAt (head + 6) + ((head[5] & 0x10) != 0 ? 10 : 0);
        if (size > length || size > 32000000) return false;
        in.setPosition (0);
        in.readIntoMemoryBlock (l.tag, (std::ptrdiff_t) size);
        l.audioStart = size;
        return true;
    }

    const bool big = l.kind == Layout::aiff;
    const auto declared = (juce::int64) (big ? juce::ByteOrder::bigEndianInt (head + 4) : juce::ByteOrder::littleEndianInt (head + 4));
    const auto end = juce::jmin (length, declared + 8);
    juce::int64 pos = 12;
    while (pos + 8 <= end)
    {
        in.setPosition (pos);
        char id[4];
        if (in.read (id, 4) != 4) return false;
        const auto size = (juce::int64) (juce::uint32) (big ? in.readIntBigEndian() : in.readInt());
        if (pos + 8 + size > length) return false;    // archivo cortado: no se toca
        if (memcmp (id, "id3 ", 4) == 0 || memcmp (id, "ID3 ", 4) == 0)
        {
            if (size > 32000000) return false;
            l.tag.reset();
            in.readIntoMemoryBlock (l.tag, (std::ptrdiff_t) size);
        }
        else l.chunks.push_back ({ pos, 8 + size });
        pos += 8 + size + (size & 1);
    }
    l.tail = juce::jmin (pos, length);
    return ! l.chunks.empty();
}

Frames readFrames (const juce::File& file, const Frames& wanted, bool& ok)
{
    Frames result;
    for (auto& w : wanted) result[w.first] = {};
    Layout l;
    ok = readLayout (file, l);
    if (! ok || l.tag.getSize() == 0) return result;
    int version = 3;
    std::vector<Frame> frames;
    ok = splitTag (l.tag, version, frames);
    for (auto& f : frames)
    {
        juce::String value;
        const auto key = keyOf (f, &value);
        if (result.count (key) != 0) result[key] = value;
    }
    return result;
}

// Sustituye las tramas pedidas (valor vacio = quitar). Se escribe en un temporal y despues se cambia.
bool writeFrames (const juce::File& file, const Frames& changes)
{
    Layout l;
    if (! file.existsAsFile() || ! readLayout (file, l)) return false;
    int version = 3;
    std::vector<Frame> frames;
    if (l.tag.getSize() > 0 && ! splitTag (l.tag, version, frames)) return false;
    frames.erase (std::remove_if (frames.begin(), frames.end(), [&changes] (const Frame& f) { return changes.count (keyOf (f)) != 0; }),
                  frames.end());
    for (auto& c : changes)
    {
        if (c.second.isEmpty()) continue;
        Frame f;
        f.id = c.first.substring (0, 4);
        f.data = makeBody (c.first, c.second);
        frames.push_back (std::move (f));
    }
    const auto tag = joinTag (version, frames);

    juce::TemporaryFile temp (file);
    {
        juce::FileInputStream in (file);
        juce::FileOutputStream out (temp.getFile());
        if (! in.openedOk() || ! out.openedOk()) return false;
        auto copy = [&] (juce::int64 from, juce::int64 count)
        {
            return in.setPosition (from) && out.writeFromInputStream (in, count) == count;
        };
        if (l.kind == Layout::mp3)
        {
            out.write (tag.getData(), tag.getSize());
            if (! copy (l.audioStart, in.getTotalLength() - l.audioStart)) return false;
        }
        else
        {
            const bool big = l.kind == Layout::aiff;
            auto put = [&] (juce::int64 n) { if (big) out.writeIntBigEndian ((int) n); else out.writeInt ((int) n); };
            juce::int64 total = 4 + 8 + (juce::int64) tag.getSize() + (juce::int64) (tag.getSize() & 1);
            for (auto& c : l.chunks) total += c.second + (c.second & 1);
            char head[12];
            in.read (head, 12);
            out.write (head, 4);
            put (total);
            out.write (head + 8, 4);
            for (auto& c : l.chunks)
            {
                if (! copy (c.first, c.second)) return false;
                if (c.second & 1) out.writeByte (0);
            }
            out.write (big ? "ID3 " : "id3 ", 4);
            put ((juce::int64) tag.getSize());
            out.write (tag.getData(), tag.getSize());
            if (tag.getSize() & 1) out.writeByte (0);
            if (in.getTotalLength() > l.tail && ! copy (l.tail, in.getTotalLength() - l.tail)) return false;
        }
        out.flush();
        if (out.getStatus().failed()) return false;
    }
    return temp.overwriteTargetFileWithTemporary();
}

bool canTag (const juce::String& path) { return juce::File (path).hasFileExtension ("mp3;wav;aif;aiff"); }

// Que trama guarda cada dato del programa
juce::String frameFor (const juce::String& field)
{
    if (field == "name") return "TIT2";
    if (field == "author") return "TPE1";
    if (field == "bpm") return "TBPM";
    if (field == "key") return "TKEY";
    if (field == "tag") return "TCON";
    if (field == "comment") return "COMM";
    if (field == "type") return "TXXX:TYPE";
    if (field == "color") return "TXXX:SM_COLOR";
    return {};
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
            { "conga", "Conga" }, { "timbal", "Timbal" }, { "bongo", "Bongo" }, { "perc", "Perc" }, { "shaker", "Perc" }, { "bass", "Bass" }, { "808", "808" },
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
    // Copias de lo borrado, para Ctrl+Z (una carpeta por cada vez que se abre el programa)
    const auto copies = store.getSiblingFile ("deleted");
    for (auto& old : copies.findChildFiles (juce::File::findDirectories, false))
        if (juce::Time::getCurrentTime() - old.getLastModificationTime() > juce::RelativeTime::days (3)) old.deleteRecursively();
    backups = copies.getChildFile (juce::Uuid().toString());
    load();
    rescan();
}

Library::~Library()
{
    stopThread (10000);
    backups.deleteRecursively();
}

void Library::load()
{
    auto json = juce::JSON::parse (store);
    if (auto* a = json["folders"].getArray()) for (auto& v : *a) folders.add (v.toString());
    if (auto* a = json["files"].getArray()) for (auto& v : *a) looseFiles.add (v.toString());
    if (auto* a = json["excluded"].getArray()) for (auto& v : *a) excluded.add (v.toString());
    if (auto* a = json["dirs"].getArray())
        for (auto& v : *a)
            dirIds[v.toString().fromFirstOccurrenceOf ("\t", false, false)] = v.toString().upToFirstOccurrenceOf ("\t", false, false);
    if (json["edits"].isObject()) edits = json["edits"];
    if (auto* a = json["ids"].getArray())
        for (auto& v : *a)
            fileIds[v.toString().fromFirstOccurrenceOf ("\t", false, false)] = v.toString().upToFirstOccurrenceOf ("\t", false, false);
    baseEdits = edits.clone();
    if (json["settings"].isObject())
    {
        settings = json["settings"];
        baseSettings = settings.clone();
        return;
    }
    // Solo si aun no hay ajustes propios se parte del Default: lo que se cambia despues nunca se pierde
    baseSettings = makeObject();
    const auto saved = defaultSettings();
    if (saved.isObject()) settings = saved;
}

juce::var Library::defaultSettings() const
{
    const auto preset = juce::JSON::parse (store.getSiblingFile ("default.smpreset"));
    return preset["settings"].isObject() ? preset["settings"].clone() : juce::var();
}

bool Library::saveDefault() const
{
    auto preset = makeObject();
    preset.getDynamicObject()->setProperty ("sampleManagerPreset", 1);
    preset.getDynamicObject()->setProperty ("settings", exportSettings());
    store.getParentDirectory().createDirectory();
    return store.getSiblingFile ("default.smpreset").replaceWithText (juce::JSON::toString (preset));
}

// Lo del disco mas lo que cambio aqui desde la ultima vez
static juce::var merged (const juce::var& disk, const juce::var& base, const juce::var& mine)
{
    if (! disk.isObject() || mine.getDynamicObject() == nullptr || base.getDynamicObject() == nullptr) return mine;
    auto result = disk.clone();
    auto* out = result.getDynamicObject();
    const auto& before = base.getDynamicObject()->getProperties();
    const auto& now = mine.getDynamicObject()->getProperties();
    for (auto& p : now)
        if (! before.contains (p.name) || juce::JSON::toString (before[p.name]) != juce::JSON::toString (p.value))
            out->setProperty (p.name, p.value.clone());
    for (auto& p : before)
        if (! now.contains (p.name)) out->removeProperty (p.name);
    return result;
}

void Library::save() const
{
    const juce::ScopedLock sl (lock);
    if (store.getLastModificationTime().toMilliseconds() != storeTime || store.getSize() != storeSize)
    {
        const auto disk = juce::JSON::parse (store);
        edits = merged (disk["edits"], baseEdits, edits);
        settings = merged (disk["settings"], baseSettings, settings);
    }
    baseEdits = edits.clone();
    baseSettings = settings.clone();
    auto root = makeObject();
    juce::Array<juce::var> f, l;
    for (auto& s : folders) f.add (s);
    for (auto& s : looseFiles) l.add (s);
    root.getDynamicObject()->setProperty ("folders", f);
    root.getDynamicObject()->setProperty ("files", l);
    juce::Array<juce::var> x, d;
    for (auto& s : excluded) x.add (s);
    for (auto& entry : dirIds) d.add (entry.second + "\t" + entry.first);
    root.getDynamicObject()->setProperty ("excluded", x);
    root.getDynamicObject()->setProperty ("dirs", d);
    juce::Array<juce::var> ids;
    for (auto& entry : fileIds) ids.add (entry.second + "\t" + entry.first);
    root.getDynamicObject()->setProperty ("ids", ids);
    root.getDynamicObject()->setProperty ("edits", edits);
    root.getDynamicObject()->setProperty ("settings", settings);
    store.getParentDirectory().createDirectory();
    store.replaceWithText (juce::JSON::toString (root));
    storeTime = store.getLastModificationTime().toMilliseconds();
    storeSize = store.getSize();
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
            if (f.isDirectory())
            {
                changed = folders.addIfNotAlreadyThere (p) || changed;
                // Al volver a agregarla regresan las subcarpetas que se habian quitado
                for (int i = excluded.size(); --i >= 0;)
                    if (juce::File (excluded[i]) == f || juce::File (excluded[i]).isAChildOf (f)) { excluded.remove (i); changed = true; }
            }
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
        const juce::File gone (path);
        for (auto& other : folders)
            if (gone.isAChildOf (juce::File (other))) { excluded.addIfNotAlreadyThere (path); break; }
        // Lo que habia dentro sale ya de la lista, salvo lo que este en una carpeta agregada aparte
        auto inGone = [this, &gone] (const juce::File& f)
        {
            if (! f.isAChildOf (gone)) return false;
            for (auto& other : folders)
                if (juce::File (other).isAChildOf (gone) && f.isAChildOf (juce::File (other))) return false;
            return true;
        };
        for (int i = looseFiles.size(); --i >= 0;)
            if (inGone (juce::File (looseFiles[i]))) looseFiles.remove (i);
        samples.erase (std::remove_if (samples.begin(), samples.end(), [&inGone] (const Sample& s) { return inGone (s.file); }), samples.end());
    }
    save();
    startThread();
    sendChangeMessage();
}

juce::StringArray Library::getExcluded() const
{
    const juce::ScopedLock sl (lock);
    return excluded;
}

namespace
{
juce::Identifier idFor (const juce::String& path);
juce::Identifier idFor (const juce::String& path) { return juce::Identifier ("f" + juce::String::toHexString (path.hashCode64())); }

juce::String movedPath (const juce::String& path, const juce::File& from, const juce::File& to)
{
    const juce::File file (path);
    if (file == from) return to.getFullPathName();
    if (file.isAChildOf (from)) return to.getFullPathName() + path.substring (from.getFullPathName().length());
    return path;
}
}

// En el disco; si solo cambian mayusculas, pasa por un nombre temporal
bool Library::moveDirectory (const juce::File& from, const juce::File& to)
{
    if (! from.isDirectory() || to.isAChildOf (from)) return false;
    if (from == to)
    {
        const auto temp = from.getSiblingFile ("~sm-" + from.getFileName()).getNonexistentSibling();
        if (! from.moveFileTo (temp)) return false;
        if (temp.moveFileTo (to)) return true;
        temp.moveFileTo (from);
        return false;
    }
    if (to.exists()) return false;
    return from.moveFileTo (to);
}

bool Library::moveFolder (const juce::File& from, const juce::File& to)
{
    stopThread (10000);
    auto before = capture();
    const bool ok = from.getFullPathName() != to.getFullPathName() && moveDirectory (from, to);
    if (ok)
    {
        const juce::ScopedLock sl (lock);
        remap (from, to);
        // Una carpeta agregada que queda dentro de otra ya no hace falta repetirla
        for (int i = folders.size(); --i >= 0;)
            if (juce::File (folders[i]) == to)
                for (int k = 0; k < folders.size(); ++k)
                    if (k != i && to.isAChildOf (juce::File (folders[k]))) { folders.remove (i); break; }
        before.dirs.push_back ({ from, to });
        remember (std::move (before));
    }
    save();
    startThread();
    sendChangeMessage();
    return ok;
}

bool Library::createFolder (const juce::File& folder)
{
    if (folder.exists() || ! folder.createDirectory()) return false;
    auto before = capture();
    before.made.add (folder.getFullPathName());
    remember (std::move (before));
    sendChangeMessage();
    return true;
}

void Library::bringInto (const juce::StringArray& paths, const juce::File& folder, int& failed)
{
    stopThread (10000);
    failed = 0;
    auto before = capture();
    for (auto& p : paths)
    {
        const juce::File from (p);
        if (! from.existsAsFile() || ! from.hasFileExtension ("wav;mp3;aif;aiff;flac;ogg")) continue;
        auto to = folder.getChildFile (from.getFileName());
        if (to == from) continue;
        if (to.exists()) to = to.getNonexistentSibling();
        if (! from.moveFileTo (to)) { ++failed; continue; }
        // Ctrl+Z lo devuelve a donde estaba
        before.moves.push_back ({ from, to });
        const juce::ScopedLock sl (lock);
        const int loose = looseFiles.indexOf (from.getFullPathName());
        if (loose >= 0) looseFiles.set (loose, to.getFullPathName());
    }
    if (! before.moves.empty()) remember (std::move (before));
    save();
    startThread();
    sendChangeMessage();
}

// La carpeta "from" ahora se llama "to": sus sonidos conservan favoritos, colores y datos
void Library::remap (const juce::File& from, const juce::File& to)
{
    for (auto* list : { &folders, &excluded, &looseFiles })
        for (int i = 0; i < list->size(); ++i)
            list->set (i, movedPath ((*list)[i], from, to));

    std::map<juce::String, juce::String> ids;
    for (auto& entry : dirIds) ids[movedPath (entry.first, from, to)] = entry.second;
    dirIds = std::move (ids);

    for (const auto& entry : juce::RangedDirectoryIterator (to, true, "*", juce::File::findFiles))
    {
        const auto now = entry.getFile().getFullPathName();
        const auto old = from.getFullPathName() + now.substring (to.getFullPathName().length());
        const auto saved = edits.getProperty (idFor (old), {});
        if (saved.isObject())
        {
            edits.getDynamicObject()->setProperty (idFor (now), saved.clone());
            edits.getDynamicObject()->removeProperty (idFor (old));
        }
        if (fileIds.count (old) != 0) { fileIds[now] = fileIds[old]; fileIds.erase (old); }
        if (juce::File (old).getParentDirectory().getFileName() != entry.getFile().getParentDirectory().getFileName())
            keepGroup (now, juce::File (old));
    }
    for (auto& s : samples)
        s.file = juce::File (movedPath (s.file.getFullPathName(), from, to));
}

// Carpetas que cambiaron de nombre con el programa cerrado (o desde el Explorador)
void Library::followRenamed()
{
    for (bool again = true; again && ! threadShouldExit();)
    {
        again = false;
        std::map<juce::String, juce::String> known;
        {
            const juce::ScopedLock sl (lock);
            known = dirIds;
        }
        for (auto& entry : known)
        {
            const juce::File old (entry.first);
            if (old.isDirectory() || ! old.getParentDirectory().isDirectory() || entry.second == "0") continue;
            for (auto& candidate : old.getParentDirectory().findChildFiles (juce::File::findDirectories, false))
                if (known.count (candidate.getFullPathName()) == 0 && juce::String (candidate.getFileIdentifier()) == entry.second)
                {
                    {
                        const juce::ScopedLock sl (lock);
                        remap (old, candidate);
                    }
                    save();
                    again = true;
                    break;
                }
            if (again) break;
        }
    }
}

// Un audio renombrado o movido desde Windows es el mismo: conserva favorito, color y datos
void Library::followFiles (const juce::Array<juce::File>& files)
{
    std::map<juce::String, juce::String> known;
    {
        const juce::ScopedLock sl (lock);
        known = fileIds;
    }
    juce::StringArray present;
    for (auto& f : files) present.add (f.getFullPathName());
    std::set<juce::String> here (present.begin(), present.end());
    std::map<juce::String, juce::String> gone;   // identificador -> ruta que ya no esta
    for (auto& entry : known)
        if (entry.second != "0" && here.count (entry.first) == 0) gone[entry.second] = entry.first;
    if (gone.empty()) return;
    bool changed = false;
    for (auto& f : files)
    {
        if (threadShouldExit()) return;
        const auto now = f.getFullPathName();
        if (known.count (now) != 0) continue;
        const auto found = gone.find (juce::String (f.getFileIdentifier()));
        if (found == gone.end()) continue;
        const juce::File old (found->second);
        if (! old.getFileExtension().equalsIgnoreCase (f.getFileExtension())) continue;
        const juce::ScopedLock sl (lock);
        const auto saved = edits.getProperty (idFor (old.getFullPathName()), {});
        if (saved.isObject())
        {
            edits.getDynamicObject()->setProperty (idFor (now), saved.clone());
            edits.getDynamicObject()->removeProperty (idFor (old.getFullPathName()));
        }
        if (old.getParentDirectory() != f.getParentDirectory()) keepGroup (now, old);
        const int loose = looseFiles.indexOf (old.getFullPathName());
        if (loose >= 0) looseFiles.set (loose, now);
        fileIds.erase (old.getFullPathName());
        gone.erase (found);
        changed = true;
    }
    if (changed) save();
}

void Library::rememberFiles (const juce::Array<juce::File>& files, const juce::StringArray& fresh)
{
    std::map<juce::String, juce::String> found, known;
    {
        const juce::ScopedLock sl (lock);
        known = fileIds;
    }
    const std::set<juce::String> changedFiles (fresh.begin(), fresh.end());
    for (auto& f : files)
    {
        if (threadShouldExit()) return;
        const auto path = f.getFullPathName();
        // Preguntar el identificador abre el archivo: solo se hace con los nuevos o cambiados
        const auto had = known.find (path);
        found[path] = had != known.end() && had->second != "0" && changedFiles.count (path) == 0 ? had->second
                                                                                             : juce::String (f.getFileIdentifier());
    }
    bool changed = false;
    {
        const juce::ScopedLock sl (lock);
        // Lo de un disco desconectado no se olvida
        juce::Array<juce::File> missing;
        for (auto& r : folders)
            if (! juce::File (r).isDirectory()) missing.add (juce::File (r));
        if (! missing.isEmpty())
            for (auto& entry : fileIds)
                for (auto& r : missing)
                    if (juce::File (entry.first).isAChildOf (r)) found[entry.first] = entry.second;
        changed = found != fileIds;
        fileIds = std::move (found);
    }
    if (changed) save();
}

// Al cambiar de carpeta se recuerda la de antes, para que el color automatico no cambie
void Library::keepGroup (const juce::String& path, const juce::File& from)
{
    const auto id = idFor (path);
    if (! edits.getProperty (id, {}).isObject()) edits.getDynamicObject()->setProperty (id, makeObject());
    auto* object = edits.getProperty (id, {}).getDynamicObject();
    if (! object->hasProperty ("group")) object->setProperty ("group", from.getParentDirectory().getFileName());
}

void Library::rememberDirectories()
{
    juce::StringArray roots;
    {
        const juce::ScopedLock sl (lock);
        roots = folders;
    }
    std::map<juce::String, juce::String> found, known;
    {
        const juce::ScopedLock sl (lock);
        known = dirIds;
    }
    auto identify = [&known] (const juce::File& dir)
    {
        const auto had = known.find (dir.getFullPathName());
        return had != known.end() && had->second != "0" ? had->second : juce::String (dir.getFileIdentifier());
    };
    for (auto& r : roots)
    {
        const juce::File root (r);
        if (! root.isDirectory()) continue;
        found[r] = identify (root);
        for (const auto& entry : juce::RangedDirectoryIterator (root, true, "*", juce::File::findDirectories))
        {
            if (threadShouldExit()) return;
            found[entry.getFile().getFullPathName()] = identify (entry.getFile());
        }
    }
    bool changed = false;
    {
        const juce::ScopedLock sl (lock);
        // Lo de un disco desconectado no se olvida
        for (auto& entry : dirIds)
            for (auto& r : roots)
                if (! juce::File (r).isDirectory() && (entry.first == r || juce::File (entry.first).isAChildOf (juce::File (r))))
                    found[entry.first] = entry.second;
        changed = found != dirIds;
        dirIds = std::move (found);
    }
    if (changed) save();
}

void Library::trashFiles (const juce::StringArray& paths, int& failed)
{
    stopThread (10000);
    failed = 0;
    auto before = capture();
    for (auto& p : paths)
    {
        const juce::File file (p);
        if (file.existsAsFile())
        {
            // Antes se guarda una copia: con Ctrl+Z vuelve a su sitio
            const auto copy = backups.getChildFile (juce::Uuid().toString() + file.getFileExtension());
            backups.createDirectory();
            if (! file.copyFileTo (copy)) { ++failed; continue; }
            if (! file.moveToTrash()) { copy.deleteFile(); ++failed; continue; }
            before.removed.push_back ({ file, copy });
        }
        const juce::ScopedLock sl (lock);
        looseFiles.removeString (p);
        samples.erase (std::remove_if (samples.begin(), samples.end(), [&file] (const Sample& s) { return s.file == file; }), samples.end());
    }
    if (! before.removed.empty()) remember (std::move (before));
    save();
    startThread();
    sendChangeMessage();
}

// Todo lo que sale de las etiquetas y del nombre del archivo
void Library::readMetadata (Sample& s) const
{
    s.name = s.file.getFileNameWithoutExtension();
    s.author.clear(); s.bpm.clear(); s.key.clear(); s.type.clear(); s.comment.clear(); s.tag.clear(); s.color.clear();
    s.art = {};
    Extra extra;
    readTags (s.file, s, extra);
    guessFromName (s);
    if (s.type.isEmpty())
        s.type = s.name.containsIgnoreCase ("loop") || s.bpm.isNotEmpty() || s.seconds > 2.5 ? "Loop" : "One Shot";
    s.loop = s.type.equalsIgnoreCase ("Loop");
}

Sample Library::analyse (const juce::File& file)
{
    Sample s;
    s.file = file;
    s.modified = file.getLastModificationTime().toMilliseconds();
    s.format = file.getFileExtension().substring (1).toUpperCase();

    std::unique_ptr<juce::AudioFormatReader> r (formats.createReaderFor (file));
    if (r == nullptr || r->sampleRate <= 0 || r->lengthInSamples <= 0) { readMetadata (s); return s; }
    s.rate = r->sampleRate;
    s.channels = (int) r->numChannels;
    s.bits = (int) r->bitsPerSample;
    s.floating = r->usesFloatingPointData;
    if (s.format == "MP3" || s.format == "OGG")
    {
        // media del archivo sin la etiqueta ID3 (la caratula no cuenta)
        auto size = file.getSize();
        juce::FileInputStream in (file);
        juce::uint8 head[10] = {};
        if (in.openedOk() && in.read (head, 10) == 10 && head[0] == 'I' && head[1] == 'D' && head[2] == '3')
            size -= 10 + ((head[6] & 127) << 21 | (head[7] & 127) << 14 | (head[8] & 127) << 7 | (head[9] & 127));
        const int measured = juce::roundToInt ((double) size * 8.0 / s.seconds / 1000.0);
        s.kbps = measured;
        for (int standard : { 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320 })
            if (std::abs (measured - standard) * 33 <= standard) { s.kbps = standard; break; }
    }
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

    readMetadata (s);
    return s;
}

void Library::applyEdits (Sample& s) const
{
    auto e = edits.getProperty (juce::Identifier ("f" + juce::String::toHexString (s.file.getFullPathName().hashCode64())), {});
    auto get = [&] (const char* key, juce::String& target) { if (e.hasProperty (key)) target = e[key].toString(); };
    get ("group", s.group); get ("author", s.author); get ("bpm", s.bpm); get ("key", s.key);
    get ("comment", s.comment); get ("tag", s.tag); get ("image", s.image); get ("color", s.color);
    if (e["type"].toString().isNotEmpty()) s.type = e["type"].toString();
    s.loop = s.type.equalsIgnoreCase ("Loop");
    s.favorite = (bool) e.getProperty ("favorite", false);
}

void Library::run()
{
    followRenamed();

    juce::Array<juce::File> files;
    juce::StringArray dirs, loose, hidden;
    {
        const juce::ScopedLock sl (lock);
        dirs = folders;
        loose = looseFiles;
        hidden = excluded;
    }
    // Quitada: dentro de una subcarpeta excluida (salvo que ahi se haya agregado otra carpeta)
    auto isHidden = [&dirs, &hidden] (const juce::File& f)
    {
        for (auto& x : hidden)
        {
            const juce::File gone (x);
            if (! f.isAChildOf (gone)) continue;
            bool kept = false;
            for (auto& d : dirs)
            {
                const juce::File root (d);
                kept = kept || ((root == gone || root.isAChildOf (gone)) && f.isAChildOf (root));
            }
            if (! kept) return true;
        }
        return false;
    };
    // La fecha de cada audio viene con la lista de la carpeta: no hay que preguntar archivo por archivo
    std::vector<juce::int64> times;
    std::set<juce::String> listed;
    auto add = [&] (const juce::File& f, juce::int64 time)
    {
       #if JUCE_WINDOWS
        const auto name = f.getFullPathName().toLowerCase();
       #else
        const auto name = f.getFullPathName();
       #endif
        if (! listed.insert (name).second) return;
        files.add (f);
        times.push_back (time);
    };
    for (auto& d : dirs)
        for (const auto& entry : juce::RangedDirectoryIterator (juce::File (d), true, audioPattern, juce::File::findFiles))
        {
            if (threadShouldExit()) return;
            if (! isHidden (entry.getFile())) add (entry.getFile(), entry.getModificationTime().toMilliseconds());
        }
    for (auto& p : loose)
        if (juce::File (p).existsAsFile()) add (juce::File (p), juce::File (p).getLastModificationTime().toMilliseconds());

    // La fecha de cada carpeta antes de leer: si cambia despues, se vuelve a leer
    std::map<juce::String, juce::int64> seen;
    {
        std::map<juce::String, juce::String> known;
        {
            const juce::ScopedLock sl (lock);
            known = dirIds;
        }
        for (auto& d : dirs) seen[d] = juce::File (d).getLastModificationTime().toMilliseconds();
        for (auto& f : files)
        {
            const auto dir = f.getParentDirectory();
            if (seen.count (dir.getFullPathName()) == 0) seen[dir.getFullPathName()] = dir.getLastModificationTime().toMilliseconds();
        }
        for (auto& entry : known)
            if (juce::File (entry.first).isDirectory() && seen.count (entry.first) == 0)
                seen[entry.first] = juce::File (entry.first).getLastModificationTime().toMilliseconds();
    }
    followFiles (files);

    std::vector<Sample> known, result;
    juce::StringArray fresh;   // los que hubo que leer
    {
        const juce::ScopedLock sl (lock);
        known = samples;
    }
    std::map<juce::String, const Sample*> cache;
    for (auto& s : known) cache[s.file.getFullPathName()] = &s;

    int done = 0;
    for (int i = 0; i < files.size(); ++i)
    {
        if (threadShouldExit()) return;
        const auto& f = files.getReference (i);
        auto hit = cache.find (f.getFullPathName());
        const bool same = hit != cache.end() && hit->second->modified / 1000 == times[(size_t) i] / 1000;
        if (hit != cache.end() && ! same) fresh.add (f.getFullPathName());
        auto s = same ? *hit->second : analyse (f);
        result.push_back (std::move (s));
        // Solo la primera vez se va mostrando por partes: al releer, la lista cambia de una sola vez
        if (++done % 100 == 0 && known.empty())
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
               { return sortName (a.file.getFileName()).compareNatural (sortName (b.file.getFileName())) < 0; });
    {
        const juce::ScopedLock sl (lock);
        samples = std::move (result);
    }
    sendChangeMessage();
    rememberDirectories();
    rememberFiles (files, fresh);
    const juce::ScopedLock sl (lock);
    stamps = std::move (seen);
}

bool Library::changedOnDisk()
{
    std::map<juce::String, juce::int64> seen;
    {
        const juce::ScopedLock sl (lock);
        seen = stamps;
    }
    bool changed = false;
    for (auto& entry : seen)
    {
        const juce::File dir (entry.first);
        if (dir.getLastModificationTime().toMilliseconds() != entry.second) changed = true;
    }
    if (changed)
    {
        const juce::ScopedLock sl (lock);
        stamps.clear();
    }
    return changed;
}

namespace
{
bool byFileName (const Sample& a, const Sample& b) { return sortName (a.file.getFileName()).compareNatural (sortName (b.file.getFileName())) < 0; }
}

void Library::refreshSample (const juce::String& path)
{
    const juce::File file (path);
    const juce::ScopedLock sl (lock);
    for (auto& s : samples)
        if (s.file == file) { readMetadata (s); break; }
}

// Pasa al archivo los datos que estan guardados en el programa; lo escrito deja de guardarse aparte,
// para que despues mande el archivo (por si se cambia con Mp3tag)
bool Library::writeFields (const juce::String& path, const juce::StringArray& fields, std::vector<TagWrite>& previous)
{
    Frames frames;
    juce::StringArray written;
    {
        const juce::ScopedLock sl (lock);
        const auto e = edits.getProperty (idFor (path), {});
        for (auto& field : fields)
        {
            const auto frame = frameFor (field);
            if (frame.isEmpty() || ! e.hasProperty (juce::Identifier (field))) continue;
            frames[frame] = e[juce::Identifier (field)].toString();
            if (field == "name") frames["TXXX:SM_NAME"] = frames[frame].isEmpty() ? "" : "1";
            written.add (field);
        }
    }
    if (frames.empty()) return true;
    bool ok = false;
    const auto old = readFrames (juce::File (path), frames, ok);
    if (! ok || ! writeFrames (juce::File (path), frames)) return false;
    previous.push_back ({ path, old });
    keepOriginal (path, old);
    {
        const juce::ScopedLock sl (lock);
        const auto e = edits.getProperty (idFor (path), {});
        if (auto* object = e.getDynamicObject())
            for (auto& field : written)
                // Un dato borrado si se recuerda: si no, volveria a deducirse del nombre
                if (e[juce::Identifier (field)].toString().isNotEmpty()) object->removeProperty (juce::Identifier (field));
    }
    refreshSample (path);
    return true;
}

// Guarda, la primera vez que se toca, como estaba cada dato dentro del archivo
void Library::keepOriginal (const juce::String& path, const Frames& old)
{
    const juce::ScopedLock sl (lock);
    const auto e = edits.getProperty (idFor (path), {});
    if (! e.isObject()) return;
    if (! e["original"].isObject()) e.getDynamicObject()->setProperty ("original", makeObject());
    const auto original = e["original"];
    juce::Array<juce::var> frames;
    if (auto* a = original["frames"].getArray()) frames = *a;
    for (auto& f : old)
    {
        bool known = false;
        for (auto& pair : frames) known = known || pair[0].toString() == f.first;
        if (! known) frames.add (juce::Array<juce::var> { f.first, f.second });
    }
    original.getDynamicObject()->setProperty ("frames", frames);
}

// Al cambiar un dato se guardan tambien los demas que muestra el programa (por ejemplo una etiqueta
// deducida del nombre), para que Mp3tag vea lo mismo
void Library::addShownValues (const juce::String& path, juce::StringArray& fields)
{
    const juce::ScopedLock sl (lock);
    const juce::File file (path);
    for (auto s : samples)
    {
        if (s.file != file) continue;
        applyEdits (s);
        const auto e = edits.getProperty (idFor (path), {});
        if (! e.isObject()) return;
        const std::pair<const char*, juce::String> values[] = { { "name", s.name }, { "author", s.author },
            { "bpm", s.bpm }, { "key", s.key }, { "tag", s.tag }, { "comment", s.comment }, { "type", s.type }, { "color", s.color } };
        for (auto& v : values)
            if (v.second.isNotEmpty())
            {
                e.getDynamicObject()->setProperty (v.first, v.second);
                fields.addIfNotAlreadyThere (v.first);
            }
        return;
    }
}

int Library::edit (const std::vector<Change>& changes, const juce::NamedValueSet& newSettings)
{
    const bool scanning = isThreadRunning();
    stopThread (10000);
    auto before = capture();
    std::map<juce::String, juce::StringArray> touched;
    {
        const juce::ScopedLock sl (lock);
        for (auto& c : changes)
        {
            const auto id = idFor (c.path);
            if (! edits.getProperty (id, {}).isObject()) edits.getDynamicObject()->setProperty (id, makeObject());
            edits.getProperty (id, {}).getDynamicObject()->setProperty (c.field, c.value);
            touched[c.path].addIfNotAlreadyThere (c.field);
        }
        for (int i = 0; i < newSettings.size(); ++i)
            settings.getDynamicObject()->setProperty (newSettings.getName (i), newSettings.getValueAt (i));
    }
    int failed = 0;
    for (auto& f : touched)
    {
        bool tagged = false;
        for (auto& field : f.second) tagged = tagged || frameFor (field).isNotEmpty();
        if (! tagged || ! canTag (f.first)) continue;
        addShownValues (f.first, f.second);
        if (! writeFields (f.first, f.second, before.tags)) ++failed;
    }
    remember (std::move (before));
    save();
    if (scanning) startThread();
    sendChangeMessage();
    return failed;
}

bool Library::canRestore (const juce::StringArray& paths) const
{
    const juce::ScopedLock sl (lock);
    for (auto& p : paths)
        if (auto* e = edits.getProperty (idFor (p), {}).getDynamicObject())
            for (auto& property : e->getProperties())
                if (property.name.toString() != "favorite") return true;
    return false;
}

int Library::restore (const juce::StringArray& paths)
{
    if (! canRestore (paths)) return 0;
    const bool scanning = isThreadRunning();
    stopThread (10000);
    int failed = 0;
    auto before = capture();

    std::vector<FileMove> moves;
    {
        const juce::ScopedLock sl (lock);
        for (auto& p : paths)
        {
            const juce::File file (p);
            const auto name = edits.getProperty (idFor (p), {})["original"]["file"].toString();
            if (name.isNotEmpty() && name != file.getFileName()) moves.push_back ({ file, file.getSiblingFile (name) });
        }
    }
    before.moves = moveOnDisk (moves, failed);

    juce::StringArray now;
    for (auto& p : paths)
    {
        auto actual = p;
        for (auto& m : before.moves)
            if (m.from.getFullPathName() == p) actual = m.to.getFullPathName();
        now.add (actual);

        juce::var e;
        {
            const juce::ScopedLock sl (lock);
            e = edits.getProperty (idFor (p), {}).clone();
        }
        Frames frames;
        if (auto* a = e["original"]["frames"].getArray())
            for (auto& pair : *a) frames[pair[0].toString()] = pair[1].toString();
        if (! frames.empty() && canTag (actual))
        {
            bool ok = false;
            const auto old = readFrames (juce::File (actual), frames, ok);
            if (! ok || ! writeFrames (juce::File (actual), frames)) { ++failed; continue; }
            before.tags.push_back ({ p, old });
        }
        const juce::ScopedLock sl (lock);
        edits.getDynamicObject()->removeProperty (idFor (p));
        if ((bool) e["favorite"])
        {
            auto kept = makeObject();
            kept.getDynamicObject()->setProperty ("favorite", true);
            edits.getDynamicObject()->setProperty (idFor (actual), kept);
        }
    }
    {
        const juce::ScopedLock sl (lock);
        relocate (before.moves);
    }
    for (auto& p : now) refreshSample (p);
    remember (std::move (before));
    save();
    if (scanning) startThread();
    sendChangeMessage();
    return failed;
}

juce::var Library::exportSettings() const
{
    const juce::ScopedLock sl (lock);
    return settings.clone();
}

void Library::importSettings (const juce::var& values)
{
    {
        const juce::ScopedLock sl (lock);
        settings = values.isObject() ? values.clone() : makeObject();
    }
    save();
}

juce::var Library::exportData() const
{
    const juce::ScopedLock sl (lock);
    auto data = makeObject();
    juce::Array<juce::var> f, l;
    for (auto& s : folders) f.add (s);
    for (auto& s : looseFiles) l.add (s);
    data.getDynamicObject()->setProperty ("folders", f);
    data.getDynamicObject()->setProperty ("files", l);
    juce::Array<juce::var> x;
    for (auto& s : excluded) x.add (s);
    data.getDynamicObject()->setProperty ("excluded", x);
    data.getDynamicObject()->setProperty ("edits", edits.clone());
    return data;
}

// Se suma a lo que ya hay: nada se quita, y donde coinciden manda el preset
void Library::importData (const juce::var& data)
{
    if (! data.isObject()) return;
    stopThread (10000);
    {
        const juce::ScopedLock sl (lock);
        remember (capture());
        if (auto* a = data["folders"].getArray()) for (auto& v : *a) if (juce::File (v.toString()).isDirectory()) folders.addIfNotAlreadyThere (v.toString());
        if (auto* a = data["files"].getArray()) for (auto& v : *a) if (juce::File (v.toString()).existsAsFile()) looseFiles.addIfNotAlreadyThere (v.toString());
        if (auto* a = data["excluded"].getArray()) for (auto& v : *a) excluded.addIfNotAlreadyThere (v.toString());
        if (auto* saved = data["edits"].getDynamicObject())
            for (auto& p : saved->getProperties()) edits.getDynamicObject()->setProperty (p.name, p.value.clone());
        samples.clear();
    }
    save();
    startThread();
    sendChangeMessage();
}

Library::State Library::capture() const
{
    const juce::ScopedLock sl (lock);
    return { edits.clone(), settings.getProperty ("searches", {}).clone(), settings.getProperty ("hiddenTags", {}).clone(),
             settings.getProperty ("searchesDaw", {}).clone(), settings.getProperty ("hiddenTagsDaw", {}).clone(),
             folders, looseFiles, excluded, {}, {}, false, {}, false, {}, {} };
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

juce::StringArray Library::moveFiles (const std::vector<FileMove>& moves, bool renaming, int& failed,
                                      const juce::NamedValueSet& extra)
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
                for (int i = 0; i < extra.size(); ++i) e.getDynamicObject()->setProperty (extra.getName (i), extra.getValueAt (i));
                // El primer nombre que tuvo, para "Restaurar"
                if (! e["original"].isObject()) e.getDynamicObject()->setProperty ("original", makeObject());
                if (e["original"]["file"].toString().isEmpty())
                    e["original"].getDynamicObject()->setProperty ("file", d.from.getFileName());
            }
            kept.push_back (e);
        }
        for (auto& d : done) edits.getDynamicObject()->removeProperty (idFor (d.from.getFullPathName()));
        for (size_t i = 0; i < done.size(); ++i)
        {
            edits.getDynamicObject()->setProperty (idFor (done[i].to.getFullPathName()), kept[i]);
            result.add (done[i].to.getFullPathName());
        }
        for (auto& d : done)
        {
            if (d.from.getParentDirectory() != d.to.getParentDirectory()) keepGroup (d.to.getFullPathName(), d.from);
            fileIds.erase (d.from.getFullPathName());
            fileIds[d.to.getFullPathName()] = juce::String (d.to.getFileIdentifier());
        }
        relocate (done);
    }
    if (renaming)
    {
        std::vector<TagWrite> written;
        const juce::StringArray fields { "name", "author", "bpm", "key", "tag", "comment", "type", "color" };
        for (auto& d : done)
        {
            const auto path = d.to.getFullPathName();
            if (canTag (path)) writeFields (path, fields, written);
            // En el estado anterior el archivo se llamaba como antes
            if (! written.empty() && written.back().path == path) written.back().path = d.from.getFullPathName();
        }
        before.tags = std::move (written);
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

    // Carpetas renombradas o movidas: vuelven a como estaban
    for (auto& m : target.dirs)
    {
        if (moveDirectory (m.to, m.from)) current.dirs.push_back ({ m.to, m.from });
        else ++failed;
    }
    // Archivos borrados: regresan desde la copia (o se vuelven a borrar)
    for (auto& r : target.removed)
    {
        if (target.removeAgain) { if (r.from.existsAsFile() && ! r.from.moveToTrash()) ++failed; }
        else
        {
            r.from.getParentDirectory().createDirectory();
            if (r.from.exists() || ! r.to.copyFileTo (r.from)) ++failed;
        }
    }
    current.removed = target.removed;
    current.removeAgain = ! target.removeAgain;

    // Carpetas nuevas: se quitan (solo si siguen vacias) o se vuelven a crear
    for (auto& path : target.made)
    {
        const juce::File dir (path);
        if (target.makeAgain) dir.createDirectory();
        else if (dir.isDirectory() && (dir.getNumberOfChildFiles (juce::File::findFilesAndDirectories) > 0 || ! dir.deleteFile())) ++failed;
    }
    current.made = target.made;
    current.makeAgain = ! target.makeAgain;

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
        settings.getDynamicObject()->setProperty ("searchesDaw", target.searchesDaw.clone());
        settings.getDynamicObject()->setProperty ("hiddenTagsDaw", target.hiddenTagsDaw.clone());
        for (auto& m : current.dirs)
        {
            auto ids = dirIds;
            dirIds.clear();
            for (auto& entry : ids) dirIds[movedPath (entry.first, m.from, m.to)] = entry.second;
            for (auto& s : samples) s.file = juce::File (movedPath (s.file.getFullPathName(), m.from, m.to));
        }
        folders = target.folders;
        excluded = target.excluded;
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
    for (auto& w : target.tags)
    {
        // Donde estaba el archivo antes de este paso, y donde esta ahora
        auto before = w.path, after = w.path;
        for (auto& m : back)
            if (m.to.getFullPathName() == w.path)
            {
                before = after = m.from.getFullPathName();
                for (auto& d : current.moves)
                    if (d.from == m.from) after = d.to.getFullPathName();
            }
        bool ok = false;
        const auto old = readFrames (juce::File (after), w.frames, ok);
        if (ok && writeFrames (juce::File (after), w.frames)) current.tags.push_back ({ before, old });
        else ++failed;
        refreshSample (after);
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
