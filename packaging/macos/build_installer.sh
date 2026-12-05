#!/bin/bash
# UnityFlow - Peace Audio Labs
# Builds the macOS installer (.pkg) that copies the VST3 and the AU to the standard
# plug-in folders and removes the quarantine flag (no Terminal commands needed).
# Called automatically by CMake on macOS after both plug-ins are built.
#   $1 = JUCE artefacts folder (…/UnityFlow_artefacts/Release)
#   $2 = version (e.g. 2.0.0)
#   $3 = output folder for the .pkg
set -euo pipefail

ART="$1"; VERSION="$2"; OUT="$3"
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

VST3="$ART/VST3/UnityFlow.vst3"
AU="$ART/AU/UnityFlow.component"
[ -d "$VST3" ] || { echo "VST3 not found: $VST3"; exit 1; }
[ -d "$AU" ]   || { echo "AU not found: $AU"; exit 1; }

mkdir -p "$WORK/root-vst3" "$WORK/root-au" "$WORK/resources" "$OUT"
cp -R "$VST3" "$WORK/root-vst3/"
cp -R "$AU"   "$WORK/root-au/"

# Ad-hoc signature (same as the plain ZIP download)
codesign --force --deep --sign - "$WORK/root-vst3/UnityFlow.vst3"
codesign --force --deep --sign - "$WORK/root-au/UnityFlow.component"

cp -R "$HERE/scripts-vst3" "$HERE/scripts-au" "$WORK/"
chmod +x "$WORK/scripts-vst3/postinstall" "$WORK/scripts-au/postinstall"
cp "$HERE/resources/"*.html "$WORK/resources/"
cp "$HERE/distribution.xml" "$WORK/distribution.xml"

# Installer artwork (UnityFlow colours). Uses packaging/artwork when present,
# otherwise no background.
ARTWORK="$ROOT/packaging/artwork"
if [ -f "$ARTWORK/mac_background.png" ]; then
    cp "$ARTWORK/mac_background.png" "$WORK/resources/background.png"
else
    sed -i '' '/<background/d' "$WORK/distribution.xml"
fi
# Plugin screenshot shown on the welcome page. productbuild only keeps the resources
# named in distribution.xml, so the picture is embedded in the page itself.
if [ -f "$ARTWORK/mac_plugin.png" ]; then
    UF_SHOT="$ARTWORK/mac_plugin.png" perl -MMIME::Base64 -0pi -e \
        'BEGIN { open my $f, "<", $ENV{UF_SHOT} or die; binmode $f; local $/; $b64 = encode_base64(<$f>, "") }
         s#src="mac_plugin.png"#src="data:image/png;base64,$b64"#' "$WORK/resources/welcome.html"
    grep -q 'data:image/png;base64,' "$WORK/resources/welcome.html"
else
    sed -i '' '/class="shot"/d' "$WORK/resources/welcome.html"
fi

# Bundles must always go to the standard plug-in folders (never "relocated")
for k in vst3 au; do
    pkgbuild --analyze --root "$WORK/root-$k" "$WORK/comp-$k.plist"
    i=0
    while /usr/libexec/PlistBuddy -c "Print :$i" "$WORK/comp-$k.plist" >/dev/null 2>&1; do
        /usr/libexec/PlistBuddy -c "Delete :$i:BundleIsRelocatable" "$WORK/comp-$k.plist" >/dev/null 2>&1 || true
        /usr/libexec/PlistBuddy -c "Add :$i:BundleIsRelocatable bool false" "$WORK/comp-$k.plist"
        i=$((i+1))
    done
done

pkgbuild --root "$WORK/root-vst3" --component-plist "$WORK/comp-vst3.plist" \
         --identifier com.peaceaudiolabs.unityflow.vst3 --version "$VERSION" \
         --install-location "/Library/Audio/Plug-Ins/VST3" --scripts "$WORK/scripts-vst3" \
         "$WORK/UnityFlow-VST3.pkg"
pkgbuild --root "$WORK/root-au" --component-plist "$WORK/comp-au.plist" \
         --identifier com.peaceaudiolabs.unityflow.au --version "$VERSION" \
         --install-location "/Library/Audio/Plug-Ins/Components" --scripts "$WORK/scripts-au" \
         "$WORK/UnityFlow-AU.pkg"

# Sanity check: each component package carries its plug-in
pkgutil --payload-files "$WORK/UnityFlow-VST3.pkg" > "$WORK/vst3.txt"
pkgutil --payload-files "$WORK/UnityFlow-AU.pkg"   > "$WORK/au.txt"
grep -q "UnityFlow.vst3" "$WORK/vst3.txt"
grep -q "UnityFlow.component" "$WORK/au.txt"

PKG="$OUT/UnityFlow-${VERSION}-macOS-Installer.pkg"
rm -f "$PKG"
productbuild --distribution "$WORK/distribution.xml" --resources "$WORK/resources" \
             --package-path "$WORK" "$PKG"

echo "Installer created: $PKG"
