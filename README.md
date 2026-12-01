# FC Drop v1.0.0
Pedal de bajar afinacion VST3 (JUCE 8 + CMake) basado en el DigiTech Drop.
Perilla de 9 posiciones: 1-7 semitonos abajo, OCT (octava abajo) y OCT DRY (octava abajo + directo).
LEDs como el original, interruptor MOMENTARY ON/OFF y pedal de pie con LED de estado.

## Compilar
Subir esta carpeta a GitHub (incluido `.github/workflows/build.yml`). Se compila en Windows
y deja los artefactos `FCDrop-VST3-Windows` y `FCDrop-Standalone-Windows` en la pestana Actions.

## Ajustar
- Calidad / latencia del pitch shifter: namespace `fcdrop::tuning` en `Source/PitchShifter.h`
- Posiciones de LEDs, perilla y pedal sobre la imagen: namespace `layout` en `Source/PluginEditor.h`
