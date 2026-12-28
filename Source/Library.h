#pragma once
#include <juce_audio_utils/juce_audio_utils.h>

inline juce::String tr8 (const char* s) { return juce::String::fromUTF8 (s); }

struct Sample
{
    juce::File file;
    juce::String name, author, bpm, key, type, comment, tag, image, color, format;
    bool loop = false, favorite = false;
    double seconds = 0, rate = 0;
    int channels = 0;
    std::vector<float> peaks;      // forma de onda real del archivo
    std::array<float, 20> features {};  // para "sonidos similares"
    juce::Image art;               // caratula incrustada en ID3 (APIC)
};

// Carpetas, archivos sueltos, ediciones del usuario y ajustes.
// Las ediciones se guardan en la base de datos del programa: los audios no se modifican.
class Library : private juce::Thread, public juce::ChangeBroadcaster
{
public:
    Library();
    ~Library() override;

    void addPaths (const juce::StringArray& paths);
    void removeFolder (const juce::String& path);
    // Un cambio de un dato de un sonido. Todos los cambios de una llamada se deshacen juntos.
    struct Change { juce::String path, field; juce::var value; };
    void edit (const std::vector<Change>& changes, const juce::NamedValueSet& newSettings = {});

    bool canUndo() const { return ! undoStack.empty(); }
    bool undo (int& failed) { return step (undoStack, redoStack, failed); }
    bool redo (int& failed) { return step (redoStack, undoStack, failed); }

    // Mueve o renombra los archivos ORIGINALES, conservando favoritos y datos editados.
    // Devuelve las rutas nuevas; nunca sobrescribe un archivo existente.
    struct FileMove { juce::File from, to; };
    juce::StringArray moveFiles (const std::vector<FileMove>& moves, bool renaming, int& failed);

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
    Sample analyse (const juce::File&);
    void applyEdits (Sample&) const;

    // Estado anterior a una accion, para Ctrl+Z
    struct State
    {
        juce::var edits, searches, hiddenTags;
        juce::StringArray folders, looseFiles;
        std::vector<FileMove> moves;   // los movimientos que se hicieron al salir de este estado
    };
    State capture() const;
    void remember (State);
    bool step (std::vector<State>& from, std::vector<State>& to, int& failed);
    std::vector<FileMove> moveOnDisk (const std::vector<FileMove>&, int& failed);
    void relocate (const std::vector<FileMove>&);
    std::vector<State> undoStack, redoStack;

    mutable juce::CriticalSection lock;
    std::vector<Sample> samples;
    juce::StringArray folders, looseFiles;
    juce::var edits, settings;
    juce::File store;
};
