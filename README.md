# UnityFlow 2

**Professional auto gain staging** — VST3 para Windows (x64) y macOS (Universal: Apple Silicon + Intel).
Peace Audio Labs · Designed by Nacho Peace.

UnityFlow empareja cada pista **por dentro** sin cambiar su volumen general: **la pista sale con el mismo volumen promedio con el que entró**, pero sin partes que suben y bajan. Está pensado para preparar y nivelar sesiones antes de mezclar: tu sesión sigue sumando lo mismo (por ejemplo −10 a −12 dB RMS), solo que más pareja.

Está pensado para **Fender Studio Pro / Studio One** y **FL Studio**, y funciona en cualquier DAW compatible con VST3.

## Cómo funciona

1. Insertas UnityFlow como **primer plugin** de la pista.
2. Le das play: **analiza solo** el nivel de la pista (LEARNING xx%) y se fija (UNITY · LOCKED).
3. A partir de ahí sube las partes bajas y baja las partes altas con movimientos suaves, y mantiene el promedio igual al original (el indicador **Δ vs input** marca ~0.0 dB).

Al volver a abrir una sesión guardada **no re-analiza**: conserva su referencia y suena igual. Para repetir el análisis, pulsa **RE-ANALYZE**.

## Controles

| Control | Qué hace |
|---|---|
| **PRESET** | Elige el tipo de sonido. Ajusta la velocidad y el rango de la nivelación. Grupos: *Vocals* (Rap Vocal, Sung Vocal, Backing Vocals), *Drums & Percussion* (Kick, Snare, Hi-Hat, Percussion) e *Instruments* (Bass / 808, Pads, Rhythm Guitar, Lead Guitar, Plucks). |
| **TARGET** | **AUTO (Unity)**, por defecto: el objetivo es el propio volumen promedio de la pista. Si giras la perilla pasa a **MANUAL** (nivela hacia un nivel fijo en dBFS RMS); doble clic vuelve a AUTO. |
| **THRESHOLD** | **AUTO**, por defecto: detecta el ruido de fondo y se coloca por encima. Por debajo de este nivel (silencios, respiraciones, ruido) el plugin no se mueve y no cuenta ese audio. Girar = manual, doble clic = AUTO. |
| **ANALYZE** | Aprende el nivel de referencia de la pista (se detiene solo). |
| **⏻ (Bypass)** | Bypass sin clics. |

**Automático e interno (sin botones):** velocidad de respuesta adaptativa y **Peak Guard** (las subidas nunca llevan picos por encima de −1 dBFS, con un limitador de seguridad a −0.3 dBFS).

**Medición:** RMS de 300 ms con calibración **AES17**, igual que Peace Monitor. Medidores estilo bx_meter: pico + RMS por canal, con retención de pico.

**Latencia:** 250 ms (el plugin decide la ganancia con antelación para que la nivelación sea más natural). Tu DAW la compensa automáticamente.

## Descargar

En **Releases** (columna derecha del repo) descarga el `.zip` de tu sistema. Cada versión se compila automáticamente y pasa **pluginval** (nivel 10) en Windows y macOS antes de publicarse.

## Instalación

### Windows
1. Descomprime `UnityFlow-Windows-VST3.zip`.
2. Copia la carpeta `UnityFlow.vst3` en `C:\Program Files\Common Files\VST3\`.

### macOS
1. Descomprime `UnityFlow-macOS-VST3.zip`.
2. Copia `UnityFlow.vst3` en `/Library/Audio/Plug-Ins/VST3/`.
3. Quita la cuarentena una vez desde la Terminal:
   ```
   xattr -dr com.apple.quarantine /Library/Audio/Plug-Ins/VST3/UnityFlow.vst3
   ```

### En el DAW
- **Fender Studio Pro / Studio One:** Opciones → Ubicaciones → Plug-ins VST → *Volver a escanear*.
- **FL Studio:** Options → Manage plugins → *Find more plugins*.

UnityFlow aparece bajo el fabricante **Peace Audio Labs**.

### Prueba recomendada antes de usarlo en un proyecto
Carga el plugin, abre y cierra su ventana, cierra el DAW y comprueba en el Administrador de tareas (Windows) o Monitor de actividad (Mac) que el proceso del DAW desaparece por completo.

## Compilar

Requisitos: CMake 3.22+, compilador C++17 (Visual Studio 2022 o Xcode) y Git.

```
cmake -S . -B build
cmake --build build --config Release
```

JUCE 8.0.15 y las fuentes (Barlow y Allura, licencia SIL OFL) se descargan automáticamente.

Pruebas del motor de audio (sin JUCE):
```
g++ -O2 -std=c++17 -ISource Tests/EngineTests.cpp -o engine-tests && ./engine-tests
```

## Licencia

Construido con [JUCE](https://juce.com) (AGPLv3 / comercial). Fuentes: Barlow y Allura (SIL Open Font License).
