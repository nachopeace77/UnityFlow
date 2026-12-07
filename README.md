# UnityFlow 2

**Professional auto gain staging** — VST3 para Windows (x64) y VST3 + AU para macOS (Universal: Apple Silicon + Intel).
Peace Audio Labs · Designed by Nacho Peace.

UnityFlow empareja cada pista **por dentro** sin cambiar su volumen general: **la pista sale con el mismo volumen promedio con el que entró**, pero sin partes que suben y bajan. Está pensado para preparar y nivelar sesiones antes de mezclar: tu sesión sigue sumando lo mismo (por ejemplo −10 a −12 dB RMS), solo que más pareja.

Está pensado para **Fender Studio Pro / Studio One** y **FL Studio**, y funciona en cualquier DAW compatible con VST3.

## Cómo funciona

1. Insertas UnityFlow como **primer plugin** de la pista.
2. Le das play: **analiza solo** el nivel de la pista (LEARNING xx%) y se fija (UNITY · LOCKED).
3. **Detecta solo qué tipo de sonido es** y lo nivela como corresponde:
   - **Notas separadas o que caen** (bajo, 808, piano, plucks, guitarras, violín staccato): cada nota recibe su propia ganancia en el ataque y la mantiene. Empareja una nota con otra sin tocar su caída natural.
   - **Sonidos sostenidos** (rap, voces cantadas, violín legato, synths): nivelación continua del volumen percibido, centrada en cada nota gracias a la anticipación.
   - **Pads y sonidos sin ataques**: ventana amplia y centrada que respeta las entradas y salidas suaves.
4. Mantiene el promedio igual al original (el indicador **Δ vs input** marca ~0 dB; tolerancia ±0.8 dB).

El volumen se mide como lo percibe el oído (filtro K, ITU-R BS.1770), con compuerta para que los silencios y el ruido no cuenten.

Al volver a abrir una sesión guardada **no re-analiza**: conserva su referencia y suena igual. Para repetir el análisis, pulsa **RE-ANALYZE**.

## Controles

| Control | Qué hace |
|---|---|
| **PRESET** | El plugin detecta el sonido solo; el preset solo fija cuánto puede corregir como máximo (los de batería usan un modo propio que no toca los golpes). Grupos: *Vocals* (Rap Vocal, Sung Vocal, Backing Vocals), *Drums & Percussion* (Kick, Snare, Hi-Hat, Percussion) e *Instruments* (Bass / 808, Pads, Rhythm Guitar, Lead Guitar, Plucks, Strings / Violin). |
| **TARGET** | **AUTO (Unity)**, por defecto: el objetivo es el propio volumen promedio de la pista. Si **arrastras** la perilla pasa a **MANUAL** (nivela hacia un nivel fijo en dBFS RMS); doble clic vuelve a AUTO. La rueda del mouse no cambia el modo. |
| **THRESHOLD** | **AUTO**, por defecto: detecta el ruido de fondo y se coloca por encima. Por debajo de este nivel (silencios, respiraciones, ruido) el plugin no se mueve y no cuenta ese audio. Girar = manual, doble clic = AUTO. |
| **ANALYZE** | Aprende el nivel de referencia de la pista (se detiene solo). |
| **⏻ (Bypass)** | Bypass sin clics. |
| **⚙ (Configuración)** | Idioma de la interfaz (**English / Español**, al principio sigue el idioma del sistema), **actualizaciones** (estado, *Buscar ahora* y *Buscar automáticamente* sí/no) y **Ver tutorial**. La elección se guarda para todo el equipo. |

**Actualizaciones:** al abrir el plugin (como máximo cada 12 horas) pregunta a GitHub, de forma anónima y en segundo plano, cuál es la última versión. Si hay una nueva, en la barra inferior aparece **Nueva versión x.y.z disponible · Descargar**: descarga el instalador de tu sistema; cierra el DAW y ejecútalo. No envía ningún dato y se puede desactivar en ⚙.

**Tutorial:** la primera vez que se abre el plugin en un equipo aparece un recorrido guiado que ilumina cada control y explica para qué sirve (Siguiente / Atrás / Saltar, o las flechas y Esc). Se puede volver a ver desde ⚙.

**Automático e interno (sin botones):** velocidad de respuesta adaptativa y **Peak Guard** (las subidas nunca llevan picos por encima de −1 dBFS, con un limitador de seguridad a −0.3 dBFS).

**Medición:** RMS de 300 ms con calibración **AES17**, igual que Peace Monitor. Medidores estilo bx_meter: pico + RMS por canal, con retención de pico.

**Latencia:** 250 ms (el plugin decide la ganancia con antelación para que la nivelación sea más natural). Tu DAW la compensa automáticamente.

## Descargar e instalar

En **Releases** (columna derecha del repo) descarga el instalador de tu sistema. Cada versión se compila automáticamente y pasa **pluginval** (nivel 10) en Windows y macOS, y **auval** para el AU de Mac, antes de publicarse.

### Windows — `UnityFlow-2.0.4-Windows-Installer.exe`
Ábrelo y sigue el asistente. Copia `UnityFlow.vst3` en `C:\Program Files\Common Files\VST3\` y añade un desinstalador en *Configuración → Aplicaciones*. Si Windows muestra «Windows protegió su PC» (el instalador no tiene firma de pago), pulsa **Más información → Ejecutar de todas formas**.

### macOS — `UnityFlow-2.0.4-macOS-Installer.pkg`
Ábrelo y sigue el asistente (Apple Silicon e Intel). Instala:
- **VST3** → `/Library/Audio/Plug-Ins/VST3/`
- **Audio Unit (AU)** → `/Library/Audio/Plug-Ins/Components/` (Logic Pro, GarageBand)

Sin comandos de Terminal. Como el instalador no está firmado con un certificado de Apple, la primera vez macOS puede bloquearlo: clic derecho sobre el `.pkg` → **Abrir** → **Abrir** (o *Ajustes del Sistema → Privacidad y seguridad → Abrir igualmente*).

### Instalación manual (zip)
También están los `.zip` con el plugin suelto: en Windows copia `UnityFlow.vst3` a la carpeta VST3; en Mac copia `UnityFlow.vst3` y `UnityFlow.component` a sus carpetas y quita la cuarentena:
```
xattr -dr com.apple.quarantine /Library/Audio/Plug-Ins/VST3/UnityFlow.vst3 /Library/Audio/Plug-Ins/Components/UnityFlow.component
```

### En el DAW
- **Fender Studio Pro / Studio One:** Opciones → Ubicaciones → Plug-ins VST → *Volver a escanear*.
- **FL Studio:** Options → Manage plugins → *Find more plugins*.
- **Logic Pro:** Audio Units → Peace Audio Labs → UnityFlow.

UnityFlow aparece bajo el fabricante **Peace Audio Labs**.

### Prueba recomendada antes de usarlo en un proyecto
Carga el plugin, abre y cierra su ventana, cierra el DAW y comprueba en el Administrador de tareas (Windows) o Monitor de actividad (Mac) que el proceso del DAW desaparece por completo.

## Compilar

Requisitos: CMake 3.22+, compilador C++17 (Visual Studio 2022 o Xcode) y Git.

```
cmake -S . -B build
cmake --build build --config Release
```

JUCE 8.0.15 y las fuentes (Barlow y Allura, licencia SIL OFL) se descargan automáticamente. El instalador se genera en `build/installer/` (en Windows se descarga Inno Setup solo).

Pruebas del motor de audio (sin JUCE):
```
g++ -O2 -std=c++17 -ISource Tests/EngineTests.cpp -o engine-tests && ./engine-tests
```

## Licencia

Construido con [JUCE](https://juce.com) (AGPLv3 / comercial). Fuentes: Barlow y Allura (SIL Open Font License).
