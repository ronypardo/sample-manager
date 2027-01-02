#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <map>
#include <set>

inline juce::String tr8 (const char* s) { return juce::String::fromUTF8 (s); }

// Para ordenar: los superindices (¹²³) cuentan como numeros normales
inline juce::String sortName (juce::String s)
{
    const juce::juce_wchar digits[] = { 0x2070, 0xb9, 0xb2, 0xb3, 0x2074, 0x2075, 0x2076, 0x2077, 0x2078, 0x2079 };
    for (int d = 0; d < 10; ++d)
        s = s.replace (juce::String::charToString (digits[d]), juce::String (d));
    return s;
}

struct Sample
{
    juce::File file;
    juce::String shown;   // el nombre que se ve (puede ir sin el productor)
    juce::String name, author, bpm, key, type, comment, tag, image, color, format;
    juce::int64 modified = 0;
    juce::String group;   // carpeta de la que salio: da el color automatico aunque se mueva
    bool loop = false, favorite = false;
    double seconds = 0, rate = 0;
    int channels = 0, bits = 0, kbps = 0;
    bool floating = false;
    std::vector<float> peaks;      // forma de onda real del archivo
    std::array<float, 20> features {};  // para "sonidos similares"
    juce::Image art;               // caratula incrustada en ID3 (APIC)
};

// Carpetas, archivos sueltos, ediciones del usuario y ajustes.
// Los datos editados se escriben en el ID3v2 de cada audio (MP3, WAV, AIFF), para que viajen con el
// archivo y se lean en Mp3tag. En FLAC y OGG solo quedan en la base de datos del programa.
class Library : private juce::Thread, public juce::ChangeBroadcaster
{
public:
    Library();
    ~Library() override;

    void addPaths (const juce::StringArray& paths);
    // Quita una carpeta (o subcarpeta) de la lista, sin borrar nada del disco
    void removeFolder (const juce::String& path);
    // Renombra o mueve la carpeta ORIGINAL, conservando los datos de sus sonidos
    bool moveFolder (const juce::File& from, const juce::File& to);
    // Crea una carpeta nueva (Ctrl+Z la quita)
    bool createFolder (const juce::File& folder);
    // Mueve audios de fuera dentro de una carpeta (Ctrl+Z los devuelve)
    void bringInto (const juce::StringArray& paths, const juce::File& folder, int& failed);
    // Algo cambio en las carpetas desde fuera del programa?
    bool changedOnDisk();
    juce::StringArray getExcluded() const;
    // Vuelve a mirar que archivos hay en el disco
    void refreshFolders() { rescan(); }
    // Manda los archivos ORIGINALES a la Papelera
    void trashFiles (const juce::StringArray& paths, int& failed);
    // Un cambio de un dato de un sonido. Todos los cambios de una llamada se deshacen juntos.
    struct Change { juce::String path, field; juce::var value; };
    // Devuelve cuantos archivos no se pudieron escribir (los datos quedan igualmente en el programa).
    int edit (const std::vector<Change>& changes, const juce::NamedValueSet& newSettings = {});

    // Devuelve esos sonidos a como estaban antes de que el programa los cambiara (nombre y metadatos)
    int restore (const juce::StringArray& paths);
    bool canRestore (const juce::StringArray& paths) const;

    // Los ajustes completos, para guardar y cargar presets
    juce::var exportSettings() const;
    void importSettings (const juce::var& values);
    // Carpetas, audios sueltos y los datos de cada sonido (etiquetas, favoritos, colores...)
    juce::var exportData() const;
    void importData (const juce::var& data);
    // La configuracion con la que se abre el programa (Guardar Default)
    bool saveDefault() const;
    juce::var defaultSettings() const;

    bool canUndo() const { return ! undoStack.empty(); }
    bool undo (int& failed) { return step (undoStack, redoStack, failed); }
    bool redo (int& failed) { return step (redoStack, undoStack, failed); }

    // Mueve o renombra los archivos ORIGINALES, conservando favoritos y datos editados.
    // Devuelve las rutas nuevas; nunca sobrescribe un archivo existente.
    struct FileMove { juce::File from, to; };
    juce::StringArray moveFiles (const std::vector<FileMove>& moves, bool renaming, int& failed,
                                 const juce::NamedValueSet& extra = {});

    std::vector<Sample> snapshot() const;
    juce::StringArray getFolders() const;
    bool isScanning() const { return isThreadRunning(); }

    juce::var getSetting (const juce::String& name, const juce::var& fallback) const;
    void setSetting (const juce::String& name, const juce::var& value);

    juce::AudioFormatManager formats;

private:
    void run() override;
    void rescan();
    void load();
    void save() const;
    // Lo guardado la ultima vez: solo se escribe encima lo que cambio aqui (programa y VST3 a la vez)
    mutable juce::var baseEdits, baseSettings;
    void followFiles (const juce::Array<juce::File>&);
    void rememberFiles (const juce::Array<juce::File>&, const juce::StringArray& fresh);
    std::map<juce::String, juce::String> fileIds;   // audio -> identificador en el disco
    std::map<juce::String, juce::int64> stamps;     // carpeta -> fecha de cambio
    void keepGroup (const juce::String& path, const juce::File& from);
    Sample analyse (const juce::File&);
    void readMetadata (Sample&) const;

    // Valores anteriores de las tramas ID3 de un archivo, para poder deshacer
    using Frames = std::map<juce::String, juce::String>;
    struct TagWrite { juce::String path; Frames frames; };
    void applyEdits (Sample&) const;

    // Estado anterior a una accion, para Ctrl+Z
    struct State
    {
        juce::var edits, searches, hiddenTags, searchesDaw, hiddenTagsDaw;
        juce::StringArray folders, looseFiles, excluded;
        std::vector<FileMove> dirs;                        // carpetas movidas al salir de este estado
        std::vector<FileMove> removed;                     // borrados: { original, copia de seguridad }
        bool removeAgain = false;                          // en Rehacer: volver a borrarlos
        juce::StringArray made;                            // carpetas nuevas
        bool makeAgain = false;                            // en Rehacer: volver a crearlas
        std::vector<FileMove> moves;   // los movimientos que se hicieron al salir de este estado
        std::vector<TagWrite> tags;    // tramas tal como estaban en este estado
    };
    State capture() const;
    bool moveDirectory (const juce::File& from, const juce::File& to);
    void remap (const juce::File& from, const juce::File& to);   // con el candado cogido
    void followRenamed();
    void rememberDirectories();
    void remember (State);
    bool step (std::vector<State>& from, std::vector<State>& to, int& failed);
    std::vector<FileMove> moveOnDisk (const std::vector<FileMove>&, int& failed);
    void relocate (const std::vector<FileMove>&);
    bool writeFields (const juce::String& path, const juce::StringArray& fields, std::vector<TagWrite>& previous);
    void refreshSample (const juce::String& path);
    void keepOriginal (const juce::String& path, const Frames& old);
    void addShownValues (const juce::String& path, juce::StringArray& fields);
    std::vector<State> undoStack, redoStack;

    mutable juce::CriticalSection lock;
    std::vector<Sample> samples;
    juce::StringArray folders, looseFiles, excluded;
    std::map<juce::String, juce::String> dirIds;   // carpeta -> identificador en el disco
    mutable juce::var edits, settings;
    juce::File store, backups;
    mutable juce::int64 storeTime = 0, storeSize = -1;   // como quedo library.json la ultima vez que se escribio
};
