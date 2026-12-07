# Arquitectura de bvrco FX

## Flujo de datos

```
Host (DAW) ──► PluginProcessor::processBlock
                 │  1. copia valores de parámetros (atómicos APVTS) ► ParamStore
                 │  2. lee transporte (BPM, PPQ, playing)
                 ▼
              Engine::process
                 │  ganancia de entrada, copia dry
                 │  por trozos de 64 muestras (kChunk):
                 │     ModulationEngine::update   ► offsets por destino
                 │     StepSequencer::process     ► gate / on por módulo y muestra
                 │     para cada EffectModule:  process(chunk, ctx, lane)
                 │  mezcla global, ganancia de salida, limitador de seguridad
                 ▼
              Medidores / scope (atómicos, lectura desde la GUI)
```

**`ParamStore`** es la única fuente de verdad: cada módulo declara sus `ParamSpec` (id, rango, skew, unidad). El plugin los convierte en parámetros JUCE (`AudioProcessorValueTreeState`), por lo que automatización, MIDI-learn del DAW y guardado de estado salen gratis. El motor DSP solo conoce `ParamStore`, de modo que se prueba sin GUI.

**Control rate:** secuenciador y modulación se evalúan cada 64 muestras (≈ 1.3 ms a 48 kHz, ≈ 0.33 ms a 192 kHz); dentro del trozo los módulos suavizan por muestra, así que no hay "escalones" audibles. Los disparos del secuenciador se calculan por muestra a partir del PPQ del host (precisión de muestra).

## EffectModule

```cpp
class EffectModule {
  getId() / getName()
  declareParameters (std::vector<ParamSpec>&)   // sus parámetros
  bind (const ParamStore&)                      // resuelve ParamRef (índice) una sola vez
  prepare (sampleRate, numChannels)             // única fase que reserva memoria
  reset()
  process (AudioBuffer& chunk, BlockContext&, LaneView&)
  getLatencySamples()
};
```

- `ParamRef::get (ctx.mod)` devuelve el valor con la modulación aplicada en espacio normalizado (un offset +0.25 sobre un cutoff logarítmico se mueve musicalmente).
- `LaneView.gate` (0..1 suavizado) multiplica la cantidad de efecto; `LaneView.on` es el estado crudo del paso (los módulos de disparo — Glitch, Tape Stop — usan sus flancos).
- Cada módulo guarda su propio estado interno; `reset()` lo borra (se llama en `prepare` y al cambiar de configuración).

## Secuenciador

Una fila por módulo (el id de fila = id del módulo). Parámetros por paso: `seq_<id>_s<n>` (on), `_p<n>` (probabilidad), `_l<n>` (nivel); por fila: `seq_<id>_len` (longitud de gate). Globales: `seq_enable`, `seq_steps` (1/2/4/8/16), `seq_div`, `seq_smooth`.

Paso actual = `floor(ppq / divisiónEnNegras) mod pasos`. La probabilidad usa un hash determinista del número absoluto de paso, así un render offline repite exactamente el mismo patrón.

## Modulación

Fuentes: LFO1, LFO2 (6 formas, libre o sync), Envelope (attack/release/gain), Random (S&H con glide, sync), Step Mod (8 valores, sync). Matriz de 6 slots `fuente → destino, profundidad ±1`. Los destinos son la tabla `modDestinations()` (`EffectModule.h`); para hacer modulable un parámetro nuevo, añade su id ahí.

## Presets

`PresetDef` = nombre + categoría + lista `(idParámetro, valor real)`. Se guardan como XML (`.bvrcopreset`). Al aplicarlos, primero se restablecen todos los parámetros a su valor por defecto y luego se aplican los valores del preset, así un preset nunca hereda ajustes del anterior. Los de fábrica están en `FactoryPresets.cpp` (constructor `B` con atajos `filter()`, `glitch()`, `pat()`, `mod()`...) y el test valida que cada id y rango sea real.

## Estado guardado

`getStateInformation` serializa el `ValueTree` del APVTS (+ nombre de preset y versión de estado). Los parámetros usan `ParameterID{id, 1}`; no cambies ids existentes (ver README, "Actualizar versiones").
