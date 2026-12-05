; UnityFlow - Peace Audio Labs
; Windows installer (Inno Setup). Built automatically by CMake on Windows:
;   ISCC /DAppVersion=2.0.0 /DSrcDir=<...\UnityFlow_artefacts\Release\VST3> /O<output> UnityFlow.iss
; Installs "UnityFlow.vst3" into C:\Program Files\Common Files\VST3 and registers an uninstaller.

#ifndef AppVersion
  #define AppVersion "2.0.0"
#endif
#ifndef SrcDir
  #define SrcDir "..\..\build\UnityFlow_artefacts\Release\VST3"
#endif
#define Art AddBackslash(SourcePath) + "..\artwork\"

[Setup]
AppId={{34F87FF5-3DCD-5842-9A37-9716DC9CE422}
AppName=UnityFlow
AppVersion={#AppVersion}
AppVerName=UnityFlow {#AppVersion}
AppPublisher=Peace Audio Labs
AppCopyright=Copyright (c) Peace Audio Labs
VersionInfoVersion={#AppVersion}
VersionInfoCompany=Peace Audio Labs
VersionInfoDescription=UnityFlow installer
; The uninstaller lives here; the plug-in itself goes to the standard VST3 folder.
DefaultDirName={commonpf64}\Peace Audio Labs\UnityFlow
DisableDirPage=yes
DisableProgramGroupPage=yes
DisableReadyPage=no
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
MinVersion=10.0
; Dark wizard in the UnityFlow colours (near-black blue, mint and azure artwork)
WizardStyle=modern dark
WizardBackColor=#0b0e13
Compression=lzma2
SolidCompression=yes
OutputBaseFilename=UnityFlow-{#AppVersion}-Windows-Installer
UninstallDisplayName=UnityFlow {#AppVersion} (VST3)
ShowLanguageDialog=no
LanguageDetectionMethod=uilanguage
; Ask to close the DAW if it is using the plug-in
CloseApplications=yes
RestartApplications=no
; UnityFlow artwork (packaging/artwork), used when present
#if FileExists(Art + "win_wizard_164.bmp")
WizardImageFile={#Art}win_wizard_164.bmp,{#Art}win_wizard_246.bmp,{#Art}win_wizard_328.bmp
WizardImageStretch=no
#endif
#if FileExists(Art + "win_small_55.bmp")
WizardSmallImageFile={#Art}win_small_55.bmp,{#Art}win_small_83.bmp,{#Art}win_small_110.bmp
#endif
#if FileExists(Art + "UnityFlow.ico")
SetupIconFile={#Art}UnityFlow.ico
UninstallDisplayIcon={app}\unins000.exe
#endif

[Languages]
Name: "spanish"; MessagesFile: "compiler:Languages\Spanish.isl"
Name: "english"; MessagesFile: "compiler:Default.isl"

[Messages]
spanish.WelcomeLabel2=Este asistente instalará UnityFlow {#AppVersion} (VST3) de Peace Audio Labs.%n%nProfessional auto gain staging: misma entrada, misma salida, pistas parejas.%n%nEl plugin se copiará en:%nC:\Program Files\Common Files\VST3%n%nSi ya tenías una versión anterior, se reemplazará automáticamente.%n%nCierra tu DAW antes de continuar.
english.WelcomeLabel2=This wizard will install UnityFlow {#AppVersion} (VST3) by Peace Audio Labs.%n%nProfessional auto gain staging: same level in, same level out, even tracks.%n%nThe plug-in will be copied to:%nC:\Program Files\Common Files\VST3%n%nAny previous version will be replaced automatically.%n%nPlease close your DAW before continuing.
spanish.FinishedLabel=UnityFlow está instalado.%n%nAbre tu DAW, vuelve a escanear los plugins si hace falta y búscalo en Peace Audio Labs > UnityFlow.%n%nInsértalo como primer plugin de cada pista.
english.FinishedLabel=UnityFlow is installed.%n%nOpen your DAW, rescan plug-ins if needed and look for Peace Audio Labs > UnityFlow.%n%nInsert it first in each track.

[InstallDelete]
; Remove any previous copy first so no stale files remain inside the bundle
Type: filesandordirs; Name: "{commoncf64}\VST3\UnityFlow.vst3"

[Files]
Source: "{#SrcDir}\UnityFlow.vst3\*"; DestDir: "{commoncf64}\VST3\UnityFlow.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs

[UninstallDelete]
Type: filesandordirs; Name: "{commoncf64}\VST3\UnityFlow.vst3"
