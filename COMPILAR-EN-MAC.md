# Compilar en la Mac las versiones de Mac (UnityLink 1.1.16, UnityLink Studio, Unity Flow 2.0.7)

Instrucciones para Claude en la Mac mini de Nacho (23/12/2026). Nacho habla español: explícale todo en español, simple y paso a paso.

## Por qué hace falta
GitHub Actions no asigna máquinas Mac a la cuenta (5 cancelaciones seguidas con "The job was not acquired by Runner").
Windows y Linux ya compilaron y están publicados. Solo falta la parte de Mac, y se hace en esta Mac, a mano.

## Reglas
- **No cambies código ni flujos de trabajo.** Compila exactamente lo que hay en `main`. Si algo falla, explícalo y para.
- No pases ningún repositorio a privado. No borres Releases ni etiquetas.
- No escribas contraseñas ni tokens. Para `gh auth login` el que entra es Nacho, en su navegador.
- Antes de subir nada, enséñale a Nacho qué archivos vas a subir y adónde, y espera su sí.

## 0. Herramientas (instala solo lo que falte; pregunta antes de instalar)
- Xcode Command Line Tools: `xcode-select --install`
- Homebrew, y con brew: `cmake`, `node@22`, `gh`, `python` (más `pip3 install pillow`)
- `pluginval` es opcional: solo para validar Unity Flow.
- Inicio de sesión en GitHub: `gh auth login --web`. Nacho copia el código en su navegador.

## 1. UnityLink 1.1.16 (plugin VST3 + AU + Standalone)
Repo: `https://github.com/nachopeace77/UnityLink` (rama `main`). Ya existe la Release **v1.1.16** (con Windows y Linux).
1. `git clone https://github.com/nachopeace77/UnityLink && cd UnityLink`
2. `export UNITYLINK_VERSION=1.1.16`
3. Sigue los pasos de `.github/workflows/build.yml` que corren en macOS, en este orden:
   - "Configurar": `cmake -B build -DCMAKE_BUILD_TYPE=Release -DUNITYLINK_BUILD_TESTS=ON`
   - "Compilar": `cmake --build build --config Release --parallel 4`
   - "Generar arte de marca (macOS)"
   - "Empaquetar macOS"
   - La "instalación real de prueba" con `sudo installer` es opcional: pregunta a Nacho antes.
4. Resultado en `dist/`: `UnityLink-macOS-Installer.pkg`, `UnityLink-macOS-VST3.zip`, `UnityLink-macOS-AU.zip`.
5. Subir, con el sí de Nacho:
   `gh release upload v1.1.16 dist/UnityLink-macOS-Installer.pkg dist/UnityLink-macOS-VST3.zip dist/UnityLink-macOS-AU.zip --repo nachopeace77/UnityLink --clobber`
   y lo mismo con `--repo nachopeace77/unitylink-releases`.

## 2. UnityLink Studio (app de escritorio, .dmg universal)
En el mismo repo, carpeta `desktop/`. Sigue `.github/workflows/desktop.yml` (job macOS):
1. `cd desktop && npm install`
2. "Generar icono": `mkdir -p build`, luego el comando `node -e "require('sharp')(...)"` del flujo de trabajo, y la copia de `studio_icon.ico`.
3. "Generar arte de marca": desde la raíz del repo, `python3 installer/assets/brand.py --out desktop/build`
4. `npm run dist:mac`. Se crea `desktop/dist/UnityLink-Studio-macOS.dmg`.
5. Subir, con el sí de Nacho: `gh release upload v1.1.16 desktop/dist/UnityLink-Studio-macOS.dmg --repo nachopeace77/UnityLink --clobber`
   y lo mismo con `--repo nachopeace77/unitylink-releases`.

## 3. Unity Flow 2.0.7 (VST3 + AU, universal)
Repo: `https://github.com/nachopeace77/UnityFlow` (rama `main`; `CMakeLists.txt` ya dice 2.0.7). **Todavía no existe la Release v2.0.7.**
1. Clona el repo y sigue el job macOS de `.github/workflows/release.yml`:
   - "Installer artwork": baja el artefacto `installer-artwork` del run 51279906513:
     `gh run download 51279906513 --repo nachopeace77/UnityFlow -n installer-artwork -D <carpeta que use el flujo de trabajo>`
   - "Configure": `cmake -S . -B build -DCMAKE_BUILD_TYPE=Release "-DCMAKE_OSX_ARCHITECTURES=arm64;x86_64"`
   - "Build", "Check universal binaries", "Ad-hoc code sign", "Validate Audio Unit (auval)". pluginval es opcional.
   - "Package": crea `UnityFlow-2.0.7-macOS-Installer.pkg` y el zip de Mac.
2. Baja el instalador de Windows ya compilado: `gh run download 51279906513 --repo nachopeace77/UnityFlow -n UnityFlow-Windows -D win`
3. Arma la carpeta `publish/` con los **mismos nombres fijos** que usa el job "Publish release" de `release.yml`. Léelo: renombra a `UnityFlow-Windows-Installer.exe` y `UnityFlow-macOS-Installer.pkg`, más los zips.
4. Crear la Release, con el sí de Nacho, con las mismas notas del flujo de trabajo:
   `gh release create v2.0.7 publish/* --repo nachopeace77/UnityFlow --latest --title "UnityFlow 2.0.7" --notes "..."`
   y lo mismo en `--repo nachopeace77/unityflow-releases`.

## 4. Comprobar y avisar
- Comprueba que los links fijos descargan:
  - `https://github.com/nachopeace77/unitylink-releases/releases/latest/download/UnityLink-macOS-Installer.pkg`
  - `.../unitylink-releases/releases/latest/download/UnityLink-Studio-macOS.dmg`
  - `https://github.com/nachopeace77/unityflow-releases/releases/latest/download/UnityFlow-macOS-Installer.pkg` (y el `.exe`)
- Dile a Nacho, en español, qué quedó subido. Luego él vuelve a la conversación de Windows. Allí se devuelven los botones de Mac
  del panel (`server/public/admin.html`) a `unitylink-releases` y se le dan los links finales. **No lo hagas desde la Mac.**
