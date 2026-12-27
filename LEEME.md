# Sample Manager 1.0

## Descargar e instalar
1. En GitHub, abre **Releases** y descarga `SampleManager-Instalador.exe`.
2. Ejecutalo. Windows puede avisar de editor desconocido: "Mas informacion" > "Ejecutar de todas formas".
3. Instala el programa y el VST3. En tu DAW, vuelve a escanear plugins (aparece como instrumento).

## Uso
- Arrastra carpetas o audios a la ventana, o usa "+ Agregar carpeta".
- Arrastra la onda o el nombre hacia tu DAW o al Explorador.
- Doble clic en un dato para editarlo. Clic derecho en la barra de columnas para mostrar u ocultar.
- "Sample Manager ▾": packs y color de cabecera.

## Limites de la version 1.0
- Las ediciones, favoritos e imagenes se guardan en la base del programa; **tus audios no se modifican**
  (no se escriben etiquetas ID3 en los archivos). Si mueves o renombras un archivo, se pierden sus ediciones.
- BPM y Nota se leen de las etiquetas o del nombre del archivo; no se detectan escuchando el audio.
- "Sonidos similares" es una comparacion sencilla (forma, duracion y brillo).
- Formatos: WAV, MP3, AIFF, FLAC y OGG.
- Usa JUCE: si vas a vender o distribuir el programa, revisa su licencia en juce.com.
