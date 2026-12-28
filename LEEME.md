# Sample Manager 1.0

## Descargar e instalar
1. En GitHub, abre **Releases** y descarga `SampleManager-Instalador.exe`.
2. Ejecutalo. Windows puede avisar de editor desconocido: "Mas informacion" > "Ejecutar de todas formas".
3. Instala el programa y el VST3. En tu DAW, vuelve a escanear plugins (aparece como instrumento).

## Uso
- Arrastra carpetas o audios a la ventana, o usa "+ Agregar".
- Arrastra la onda o el nombre hacia tu DAW o al Explorador.
- Doble clic en un dato para editarlo. Clic derecho en la barra de columnas para mostrar u ocultar.
- "Sample Manager ▾": packs y color de cabecera.
- Flechas del teclado: recorrer y escuchar. Ctrl y Shift + clic: seleccionar varios.
- Arrastra sonidos sobre una carpeta para **mover el archivo original**.
- Clic derecho en uno o varios sonidos: abrir ubicacion, renombrar, elegir color.
- Ctrl+Z deshace (datos, colores, etiquetas quitadas, mover y renombrar); Ctrl+Y rehace.
- TAB / Shift+TAB: la misma edicion en el sonido siguiente / anterior.
- Con varios seleccionados, un clic en un dato lo cambia en todos.
- Clic derecho en una etiqueta de arriba: aparece la X para quitarla.
- Renombrado: patrones guardados, usados antes, numeracion y datos como {nombre} o {nota}.

## Limites de la version 1.0
- Las ediciones, favoritos e imagenes se guardan en la base del programa; no se escriben etiquetas ID3 en los
  archivos. Si mueves o renombras desde el programa se conservan; si lo haces desde Windows, se pierden.
- BPM y Nota se leen de las etiquetas o del nombre del archivo; no se detectan escuchando el audio.
- "Sonidos similares" es una comparacion sencilla (forma, duracion y brillo).
- Formatos: WAV, MP3, AIFF, FLAC y OGG.
- Usa JUCE: si vas a vender o distribuir el programa, revisa su licencia en juce.com.
