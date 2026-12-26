# Compilar en la Mac la versión de Mac de Unity Flow 2.0.8 (VST3 + AU, universal)

Instrucciones para Claude en la Mac mini de Nacho (26/12/2026). Nacho habla español: explícale todo en español, simple y paso a paso.

## Por qué hace falta
GitHub Actions no asigna máquinas Mac a la cuenta (ni `macos-latest` ni `macos-15-intel`: "The job was not acquired by Runner").
Windows ya compiló y pasó pluginval en el run **51926471082**. Solo falta la parte de Mac, y se hace en esta Mac, a mano.
La versión de Mac lleva exactamente el mismo código que la de Windows (rama `main`, `CMakeLists.txt` dice 2.0.8).
**Todavía no existe la Release v2.0.8.** La 2.0.7 sigue siendo la publicada.

## Reglas
- **No cambies código ni flujos de trabajo.** Compila exactamente lo que hay en `main`. Si algo falla, explícalo y para.
- No pases ningún repositorio a privado. No borres Releases ni etiquetas.
- No escribas contraseñas ni tokens. Para `gh auth login` el que entra es Nacho, en su navegador.
- Antes de subir nada, enséñale a Nacho qué archivos vas a subir y adónde, y espera su sí.

## 0. Herramientas (instala solo lo que falte; pregunta antes de instalar)
- Xcode Command Line Tools: `xcode-select --install`
- Homebrew, y con brew: `cmake`, `gh`, `python` (más `pip3 install pillow`)
- `pluginval` es opcional (validación extra).
- Inicio de sesión en GitHub: `gh auth login --web`. Nacho copia el código en su navegador.

## 1. Compilar (sigue el job macOS de `.github/workflows/release.yml`)
1. `git clone https://github.com/nachopeace77/UnityFlow && cd UnityFlow` (rama `main`).
2. "Installer artwork": `gh run download 51926471082 --repo nachopeace77/UnityFlow -n installer-artwork -D packaging/artwork`
3. "Configure": `cmake -S . -B build -DCMAKE_BUILD_TYPE=Release "-DCMAKE_OSX_ARCHITECTURES=arm64;x86_64"`
4. "Build": `cmake --build build --config Release --parallel 4`
5. "Check universal binaries", "Ad-hoc code sign (macOS)", "Validate Audio Unit (auval)": copia esos pasos del flujo de trabajo tal cual.
   pluginval es opcional.
6. "Package": crea `build/installer/UnityFlow-2.0.8-macOS-Installer.pkg`.

## 2. Armar la carpeta de publicación (mismos nombres fijos que el job "Publish release")
1. Instalador de Windows ya compilado y validado:
   `gh run download 51926471082 --repo nachopeace77/UnityFlow -n UnityFlow-Windows -D win`
2. `mkdir publish`
   - `cp win/UnityFlow-2.0.8-Windows-Installer.exe publish/UnityFlow-Windows-Installer.exe`
   - `cp build/installer/UnityFlow-2.0.8-macOS-Installer.pkg publish/UnityFlow-macOS-Installer.pkg`

## 3. Publicar (solo con el sí de Nacho)
Mismas notas que usa el flujo de trabajo:
```
NOTES="UnityFlow 2.0.8 by Peace Audio Labs — Unity leveling (same level in, same level out). Windows: UnityFlow-Windows-Installer.exe (VST3). macOS: UnityFlow-macOS-Installer.pkg (VST3 + AU, Apple Silicon + Intel). Fixed download links (always the latest version): https://github.com/nachopeace77/UnityFlow/releases/latest/download/UnityFlow-Windows-Installer.exe and https://github.com/nachopeace77/UnityFlow/releases/latest/download/UnityFlow-macOS-Installer.pkg"
gh release create v2.0.8 publish/* --repo nachopeace77/UnityFlow --target main --latest --title "UnityFlow 2.0.8" --notes "$NOTES"
gh release create v2.0.8 publish/* --repo nachopeace77/unityflow-releases --latest --title "UnityFlow 2.0.8" --notes "UnityFlow 2.0.8 by Peace Audio Labs. Fixed download links: https://github.com/nachopeace77/unityflow-releases/releases/latest/download/UnityFlow-Windows-Installer.exe and https://github.com/nachopeace77/unityflow-releases/releases/latest/download/UnityFlow-macOS-Installer.pkg"
```

## 4. Comprobar y avisar
- Comprueba que descargan:
  - `https://github.com/nachopeace77/unityflow-releases/releases/latest/download/UnityFlow-macOS-Installer.pkg`
  - `https://github.com/nachopeace77/unityflow-releases/releases/latest/download/UnityFlow-Windows-Installer.exe`
- Si Nacho quiere, instala el .pkg y prueba en su DAW de Mac que UnityFlow abre y dice 2.0.8.
- Dile a Nacho, en español, qué quedó subido. Luego él vuelve a la conversación de Windows
  (ahí queda pendiente pasar el repositorio a privado).
