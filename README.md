# UnityFlow

**Gain staging automático** en formato VST3 para Windows (x64) y macOS (Universal: Apple Silicon + Intel).

UnityFlow mide el nivel de la pista y ajusta la ganancia de forma suave y transparente, para que cada pista llegue a un nivel de trabajo constante (por defecto −18 dBFS RMS ≈ 0 VU) antes de tus compresores, EQs, saturadores y plugins con emulación analógica.

Está pensado para funcionar en **Fender Studio Pro / Studio One** y **FL Studio**, y debería funcionar en cualquier DAW compatible con VST3.

## Controles

| Control | Qué hace |
|---|---|
| **Target Level** | Nivel al que quieres que llegue la pista (−30 a −6 dB). −18 es el punto de referencia clásico para plugins analógicos. |
| **Response** | Slow / Medium / Fast: rapidez con la que UnityFlow sigue los cambios de nivel. Slow es lo más transparente. |
| **Detection** | **RMS**: nivel eléctrico, ideal para gain staging. **LUFS**: sonoridad percibida (ITU-R BS.1770, ponderación K). |
| **Range** | Corrección máxima, hacia arriba o hacia abajo (0–24 dB). |
| **Gate** | Por debajo de este nivel la ganancia se congela, así los silencios y el ruido de fondo no se suben. |
| **Output** | Ajuste final de salida (±12 dB). |
| **Freeze** | Fija la ganancia actual: deja que UnityFlow "aprenda" el nivel y luego congélalo como un trim estático. |
| **Bypass** | Bypass sin clics (con crossfade), integrado con el bypass del DAW. |

Doble clic en una perilla para devolverla a su valor por defecto. La ventana se puede redimensionar desde la esquina.

**Uso recomendado:** colócalo como **primer plugin** del canal.

## Descargar

Ve a **Releases** (columna derecha del repo) y descarga el `.zip` de tu sistema. Cada vez que se sube un cambio a `main`, GitHub Actions compila y publica una versión nueva automáticamente.

## Instalación

### Windows
1. Descomprime `UnityFlow-Windows-VST3.zip`.
2. Copia la carpeta `UnityFlow.vst3` en `C:\Program Files\Common Files\VST3\`.

### macOS
1. Descomprime `UnityFlow-macOS-VST3.zip`.
2. Copia `UnityFlow.vst3` en `/Library/Audio/Plug-Ins/VST3/` (o en `~/Library/Audio/Plug-Ins/VST3/`).
3. El plugin no está firmado por Apple, así que hay que quitarle la cuarentena una vez desde la Terminal:
   ```
   xattr -dr com.apple.quarantine /Library/Audio/Plug-Ins/VST3/UnityFlow.vst3
   ```

### En el DAW
- **Fender Studio Pro / Studio One:** Opciones → Ubicaciones → Plug-ins VST → *Volver a escanear* (o reinicia el programa).
- **FL Studio:** Options → Manage plugins → *Find more plugins*. UnityFlow aparece en *Effects*.

## Compilar tú mismo

Requisitos: CMake 3.22+, un compilador C++17 (Visual Studio 2022 o Xcode) y Git.

```
cmake -S . -B build
cmake --build build --config Release
```

JUCE (8.0.15) se descarga automáticamente. El plugin queda en `build/UnityFlow_artefacts/Release/VST3/`.

## Licencia

Construido con [JUCE](https://juce.com). JUCE tiene licencia dual: AGPLv3 o comercial. Antes de distribuir o vender el plugin, revisa la licencia que te corresponde.
