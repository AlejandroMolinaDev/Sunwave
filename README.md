# Sunwave

**Sunwave** = *sun* + *wave*. Efecto de inserción con estética de verano tropical, pensado
para sintes (plucks, keys, pads, leads, arpegios). Simple por fuera, potente con las ondas
por dentro.

Formatos: VST3 (Windows/macOS), AU (macOS), CLAP (Windows/macOS) y Standalone.
Proyecto personal y educativo.

- **Guía de usuario:** [`docs/GUIA_USUARIO_es.md`](docs/GUIA_USUARIO_es.md)
- Cómo funciona por dentro: [`docs/COMO_FUNCIONA.md`](docs/COMO_FUNCIONA.md)
- Compatibilidad con DAW: [`docs/DAW_MATRIX.md`](docs/DAW_MATRIX.md)
- Especificación: [`docs/SPEC.md`](docs/SPEC.md)
- Estado por fases: [`docs/ROADMAP.md`](docs/ROADMAP.md)
- Decisiones: [`docs/DECISIONS.md`](docs/DECISIONS.md)
- Parámetros: [`docs/PARAMETERS.md`](docs/PARAMETERS.md)
- Pruebas en FL Studio: [`docs/TESTING_FL.md`](docs/TESTING_FL.md)

## Descargar builds
Pestaña **Actions** → último run verde de **CI** → **Artifacts**
(`Sunwave-Windows` o `Sunwave-macOS`, con todos los formatos y la guía. Los ejemplos de audio están
en `Sunwave-renders` y `Sunwave-renders-presets`).

## Compilar
Requiere CMake ≥ 3.25, Ninja y un compilador C++20 (VS 2022, Xcode o GCC/Clang).
```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```
Las dependencias (JUCE 8.0.15, clap-juce-extensions, Catch2) se descargan solas con CPM.
