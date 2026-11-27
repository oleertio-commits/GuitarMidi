# GuitarMidi (VST3, Windows)

Plugin VST3 que convierte la senal de una guitarra (por interfaz de audio) en notas MIDI polifonicas
en tiempo real, con un sinte interno opcional para oir las notas al instante.

## Controles
Ganancia (de entrada), Umbral, Voces (1-6), Octava (-2..+2), Nota grave / Nota aguda (rango),
Modo (Rapido = menos latencia, Preciso = mejor en cuerdas graves), Canal MIDI, Audio directo,
Sinte interno + Nivel. Tambien graba lo detectado: Guardar .mid o arrastrar a una pista.

## Compilar en GitHub
1. Crea un repositorio vacio `GuitarMidi`.
2. Crea `.github/workflows/build.yml` con el contenido de este proyecto (Add file > Create new file).
3. Sube el resto de archivos (CMakeLists.txt, Source/...).
4. Pestana Actions: compila solo. Descarga el artefacto `GuitarMidi-VST3-Windows`.

## Instalar
Copia la carpeta `GuitarMidi.vst3` a `C:\Program Files\Common Files\VST3\` y reescanea en Cakewalk.
