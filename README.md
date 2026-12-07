# bvrco FX

Plugin de efectos creativos (VST3 + AU) hecho con JUCE 8 y C++20: glitch, reverse, tape stop y filtros rítmicos controlados por un secuenciador por pasos sincronizado al DAW, con un sistema de modulación y 57 presets de fábrica.

> **Versión 0.1.0 – primer hito.** Lee la sección [Estado del proyecto](#estado-del-proyecto) antes de usarlo: no todo lo pedido en el alcance original está implementado todavía.

---

## Estado del proyecto

| Área | Estado |
|---|---|
| Motor de audio, arquitectura modular, parámetros, estado | ✅ Implementado y probado |
| **Filter** (LP/HP/BP/Notch 12-24 dB, Comb, Formant, resonancia, sweep LFO libre o sync al BPM, drive) | ✅ |
| **Glitch** (Stutter, Repeat, Retrigger, Beat Repeat, Random, Microchops, probabilidad, Bitcrush, Sample-rate reduction) | ✅ |
| **Reverse** (2 cabezas solapadas, buffer libre o sync al BPM, porción, mezcla) | ✅ |
| **Tape Stop** (frenado, stop + reverse, spin-up, curva, wow, pitch cae con la velocidad) | ✅ |
| Secuenciador 1/2/4/8/16 pasos, división, probabilidad, nivel, longitud de gate, varios efectos por paso | ✅ |
| Modulación: 2 LFO, envelope follower, random, step mod, matriz de 6 slots, sync al BPM | ✅ |
| Interfaz (negro + rojo), presets (guardar/importar/exportar), ajustes | ✅ |
| CMake Windows/macOS (Intel + ARM universal), GitHub Actions | ✅ escrito (ver "Verificación") |
| **TIME** (time stretch, pitch shift, half/double time…) | ❌ **No implementado** |
| **Efectos adicionales** (delay, reverb, shimmer, distorsión, phaser, flanger, chorus, compresor, granular, etc.) | ❌ **No implementados** |
| Binarios `.vst3` / `.component` | ⚙️ Los produce el workflow de GitHub Actions (ver abajo) |

### Verificación: qué se probó y qué no

**Probado automáticamente** (`Tests/DspTests.cpp`, 381 comprobaciones, 0 fallos, compilado con GCC 13 contra JUCE 8.0.6):

- Respuesta de cada tipo de filtro (pasa/rechaza donde corresponde, 24 dB más empinado que 12 dB, resonancia, sweep sincronizado).
- Tape stop: el tono cae al frenar, silencio al parar, audio inverso en modo Stop+Reverse, vuelve al tono original al soltar.
- Reverse: coincide muestra a muestra con una implementación de referencia del algoritmo; frecuencia dominante conservada.
- Glitch: Stutter periódico, probabilidad 0 = transparente, bitcrush cae exactamente en la rejilla de cuantización, SRR mantiene muestras, los 6 modos son activos y finitos.
- Secuenciador: bloqueado al PPQ con precisión de muestra, sigue saltos de transporte, longitud de gate, probabilidad (determinista para render offline).
- Modulación: LFO y envelope follower mueven realmente el cutoff.
- Robustez: 34 configuraciones aleatorias de todos los parámetros a 44.1/48/88.2/96/192 kHz, mono y estéreo, bloques de 1 a 513 muestras; salida siempre finita y ≤ 0 dBFS.
- Presets: los 57 usan IDs y rangos válidos, no quedan en silencio y modifican la señal.

**Comprobado solo por compilación** (sintaxis y tipos contra JUCE, sin enlazar ni ejecutar): procesador del plugin, editor, paneles de UI, gestor de presets.

**No verificado en este entorno** (no había Windows, macOS ni librerías gráficas de Linux): el enlazado final del plugin, el aspecto real de la interfaz, la carga en FL Studio / Ableton / Cubase / Logic / Reaper, `pluginval` y `auval`. El workflow de CI ejecuta pluginval/auval como paso informativo; **hasta que corras el CI y pruebes los binarios en tus DAW, trata esas partes como no verificadas.**

**No se hizo audición a oído.** Los parámetros de los presets están elegidos con criterio musical y validados técnicamente, pero conviene afinarlos escuchándolos.

---

## Instalación (usuarios)

Descarga los `.zip` de la pestaña *Actions → último run → Artifacts* (o de *Releases* si hay un tag `vX.Y.Z`).

**Windows 10/11 (VST3)**
1. Copia `bvrco FX.vst3` a `C:\Program Files\Common Files\VST3\`.
2. Reescanea plugins en tu DAW.

**macOS (VST3 + AU, Intel y Apple Silicon)**
1. Copia `bvrco FX.vst3` a `/Library/Audio/Plug-Ins/VST3/` y `bvrco FX.component` a `/Library/Audio/Plug-Ins/Components/` (o las carpetas equivalentes dentro de `~/Library`).
2. Los binarios no están firmados ni notarizados. Si macOS los bloquea: `xattr -cr "/Library/Audio/Plug-Ins/VST3/bvrco FX.vst3"` (idem para el `.component`). Para distribuir públicamente necesitas una cuenta Apple Developer y firmar/notarizar (ver *Actualizar versiones*).
3. Logic Pro usa el AU: tras instalarlo, reinicia Logic para que lo valide.

Presets de usuario: `%APPDATA%\bvrco\bvrco FX\Presets` (Windows) · `~/Library/bvrco/bvrco FX/Presets` (macOS). El botón *Open preset folder* en Settings los abre.

---

## Compilar (desarrolladores)

Requisitos: CMake ≥ 3.22, Git, y
- **Windows:** Visual Studio 2022 (carga de trabajo "Desarrollo para el escritorio con C++").
- **macOS:** Xcode 13+ (Command Line Tools). Genera binario universal arm64 + x86_64, objetivo macOS 10.15.

JUCE 8.0.6 se descarga solo con `FetchContent` (necesita internet la primera vez). Para usar una copia local: `-DBVRCO_JUCE_PATH=/ruta/a/JUCE`.

```bash
# Windows (PowerShell / cmd)
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --parallel
# -> build\Source\Plugin\bvrco_fx_plugin_artefacts\Release\VST3\bvrco FX.vst3

# macOS
cmake -S . -B build -G Xcode
cmake --build build --config Release --parallel
# -> build/Source/Plugin/bvrco_fx_plugin_artefacts/Release/VST3/bvrco FX.vst3
# -> build/Source/Plugin/bvrco_fx_plugin_artefacts/Release/AU/bvrco FX.component
```

Opciones CMake: `-DBVRCO_COPY_AFTER_BUILD=ON` copia el plugin a la carpeta del sistema tras compilar (desarrollo local) · `-DBVRCO_BUILD_TESTS=OFF` · `-DBVRCO_BUILD_PLUGIN=OFF` (solo el test-suite).

### Tests

```bash
ctest --test-dir build -C Release --output-on-failure      # o directamente: build/.../bvrco_dsp_tests
```

El motor DSP no depende de la GUI, así que los tests corren en cualquier máquina (también en CI sin pantalla).

### Automatización (GitHub Actions)

`.github/workflows/build.yml` compila Windows y macOS en cada push/PR, ejecuta los tests DSP, empaqueta y sube artefactos. Al empujar un tag `vX.Y.Z` publica además un GitHub Release con los `.zip`.

### Actualizar versiones

1. Cambia `project(bvrco_fx VERSION x.y.z)` en `CMakeLists.txt`.
2. `git commit`, `git tag vx.y.z`, `git push --tags` → el workflow publica el release.
3. **Compatibilidad de automatización:** nunca cambies ni reutilices el `id` de un parámetro existente (están en `ParamStore` con versión de ParameterID `1`). Si cambias el significado de un parámetro, créalo con un id nuevo; así los proyectos guardados siguen cargando.
4. Para firmar/notarizar en macOS añade tus certificados como *secrets* de GitHub y un paso `codesign` + `notarytool` en el job de macOS (no incluido: requiere tu cuenta de Apple Developer).

---

## Uso rápido

- **Barra superior:** navegador de presets (◀ ▶ y menú por categorías), SAVE / IMPORT / EXPORT, ganancia de entrada/salida, mezcla global, medidores y osciloscopio de salida.
- **FX:** una tarjeta por módulo; el interruptor de la esquina lo activa. Con el secuenciador activado, cada módulo solo actúa en los pasos encendidos de su fila.
- **Secuenciador:** clic = encender/apagar paso · arrastrar vertical = nivel del paso · Alt/clic derecho + arrastrar = probabilidad (barra ámbar) · doble clic = reiniciar paso. *Steps* (1-16) y *Division* ajustan la rejilla; *Gate* de cada fila controla cuánto dura el efecto dentro del paso. Varios módulos pueden coincidir en el mismo paso.
- **Tape Stop** sin secuenciador: usa el interruptor automatizable **Hold**.
- **Modulation:** elige fuente → destino y profundidad (±100 %) en la matriz. Hay 11 destinos (cutoff, resonancia, probabilidad de glitch, mezclas, etc.).
- Si el DAW está parado o no da posición, el motor usa un reloj interno al BPM del host para que el sync siga funcionando.

---

## Arquitectura

Ver [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md). Resumen:

```
Source/
  Core/      ParamStore, BlockContext, EffectModule (interfaz), Sequencer, Modulation, Divisions
  Engine/    Engine: cadena de módulos, ganancias, mezcla global, limitador de seguridad, medidores
  Modules/   FilterModule, GlitchModule, ReverseModule, TapeStopModule   (1 archivo = 1 efecto)
  Presets/   PresetData (XML), FactoryPresets (57 presets)
  Plugin/    PluginProcessor/Editor (JUCE), PresetManager, CMake del plugin
  UI/        LookAndFeel, widgets, ModulePanel (por descriptor), SequencerView, ModulationPanel, Meters
Tests/       DspTests.cpp (sin GUI)
```

### Añadir un efecto nuevo (sin tocar el resto)

1. Crea `Source/Modules/MiEfectoModule.h` implementando `EffectModule` (ids de parámetro con prefijo propio, p. ej. `de_*`).
2. Regístralo en `Engine::Engine()` con una línea: `modules.push_back (std::make_unique<MiEfectoModule>());` — su fila de secuenciador, sus parámetros automatizables y su estado se crean solos.
3. Añade un descriptor en `moduleLayouts()` (`Source/UI/ModulePanel.cpp`) — la tarjeta de UI se genera sola.
4. (Opcional) añade parámetros a `modDestinations()` para hacerlos modulables.

Los tests de parámetros y de robustez aleatoria cubren automáticamente el módulo nuevo.

### Calidad de audio (cómo se resuelve cada requisito)

- **Sin clics:** todos los gains y mezclas se suavizan por muestra (`SmoothedValue` / un-polo); los lazos de glitch tienen crossfade de punto de bucle y fades de borde; el tape stop modula amplitud con la velocidad y hace crossfade al volver a vivo.
- **Sin asignaciones en el hilo de audio:** todos los buffers se reservan en `prepare()`; el hilo de audio solo lee atómicos. Si el host entrega más muestras que `maxBlock`, se procesa por trozos sin reservar memoria.
- **Denormales:** `juce::ScopedNoDenormals` en el motor y en `processBlock`.
- **Clipping:** limitador suave de seguridad en la salida (rodilla sobre −0.9 dBFS, tope 0 dBFS, desactivable); NaN/Inf se anulan.
- **BPM y transporte:** la posición PPQ del host manda; los cambios de tempo, saltos y loops se siguen sin estado acumulado. Parado → reloj libre.
- **Latencia:** los módulos actuales no introducen latencia (Reverse y Tape Stop son efectos de tiempo creativos, no retardos a compensar). `EffectModule::getLatencySamples()` ya está conectado a `setLatencySamples` para el futuro módulo TIME.
- **Mono/estéreo y multicanal:** el motor procesa hasta 8 canales; el plugin declara mono y estéreo.

---

## Limitaciones conocidas y hoja de ruta

1. **TIME no está hecho.** Un time-stretch/pitch-shift real en tiempo real necesita un algoritmo WSOLA o phase-vocoder con latencia (≈ 20–50 ms) que debe compensarse; el módulo previsto es `TimeModule` con WSOLA para estiramiento/pitch independiente y `getLatencySamples()` reportando la latencia al host. "Half time / Double time / Slow / Speed up" se montarán sobre el mismo motor. Un tape-style speed (tono y velocidad acoplados) ya existe en Tape Stop.
2. **Efectos adicionales pendientes** (delay/ping-pong/tape delay, reverb, shimmer, distorsión/saturación/overdrive, freq shifter, ring mod, phaser/flanger/chorus, width, lo-fi, vinilo, ruido, transient shaper, compresor, gate, volume shaper, pitch mod, granular). La arquitectura está lista para añadirlos módulo a módulo; propuesta de orden: Delay familia → Distorsión familia → Modulación (phaser/flanger/chorus) → Dinámica → Reverb/Shimmer → Granular/TIME.
3. **Reverse** produce un retraso musical de un trozo (inherente a cualquier reverse en tiempo real).
4. **Interfaz:** tamaño base 1180×790, escalable 75–150 % desde Settings. No hay layout adaptable a pantallas muy pequeñas.
5. **Un solo patrón** por preset (sin banco de patrones conmutables).
6. **Sin firmar:** ver instalación en macOS.
7. Los parámetros por paso del secuenciador (16 × 3 × módulos) son parámetros del host: ocupan lista de automatización pero permiten "automatización por patrones" desde el DAW.
