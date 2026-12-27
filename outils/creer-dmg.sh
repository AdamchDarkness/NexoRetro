#!/bin/bash
# Fabrique NexoRetro-<version>-mac-<arch>.dmg (à lancer sur un Mac, ou par
# GitHub Actions : voir .github/workflows/autres-systemes.yml).
#
#   ./outils/creer-dmg.sh arm64     Mac Apple (M1, M2, M3...)
#   ./outils/creer-dmg.sh x86_64    Mac Intel
#
# Étapes : compiler NexoRetro.app, lui donner son icône, le signer « ad hoc »
# (sans compte développeur Apple : macOS demandera une confirmation à la
# première ouverture), puis le ranger dans une image disque (.dmg) avec un
# raccourci vers le dossier Applications, pour l'installer en le faisant glisser.

set -euo pipefail
arch="${1:-arm64}"
projet="$(cd "$(dirname "$0")/.." && pwd)"
version="$(sed -nE 's/^project\(NexoRetro VERSION ([0-9]+\.[0-9]+\.[0-9]+).*/\1/p' "$projet/CMakeLists.txt")"
build="$projet/build-mac-$arch"
dist="$projet/dist"
dmg="$dist/NexoRetro-$version-mac-$arch.dmg"

echo "Nexo Retro $version pour Mac ($arch)"

# 1. Compiler. CMAKE_OSX_DEPLOYMENT_TARGET : la plus vieille version de macOS
#    acceptée (11 Big Sur, la première pour les Mac Apple).
cmake -S "$projet" -B "$build" -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_OSX_ARCHITECTURES="$arch" -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0
cmake --build "$build" --target emulateur --parallel "$(sysctl -n hw.ncpu)"
app="$build/NexoRetro.app"

# 2. L'icône : un .icns (plusieurs tailles) fait à partir du logo 1024 px,
#    avec les outils de macOS (sips redimensionne, iconutil assemble).
iconset="$build/NexoRetro.iconset"
rm -rf "$iconset" && mkdir -p "$iconset"
for taille in 16 32 128 256 512; do
    sips -z $taille $taille "$projet/assets/logo/nexo-1024.png" --out "$iconset/icon_${taille}x${taille}.png" > /dev/null
    double=$((taille * 2))
    sips -z $double $double "$projet/assets/logo/nexo-1024.png" --out "$iconset/icon_${taille}x${taille}@2x.png" > /dev/null
done
iconutil -c icns "$iconset" -o "$app/Contents/Resources/NexoRetro.icns"

# 3. Signature « ad hoc » (-s -) : obligatoire pour qu'un Mac Apple lance le
#    programme. Ce n'est pas une signature d'Apple : le premier lancement se
#    fait par clic droit > Ouvrir.
codesign --force --deep --sign - "$app"
codesign --verify --verbose "$app"

# 4. L'image disque : l'appli et un raccourci vers /Applications.
mkdir -p "$dist"
dossier="$build/dmg"
rm -rf "$dossier" && mkdir -p "$dossier"
cp -R "$app" "$dossier/"
ln -s /Applications "$dossier/Applications"
rm -f "$dmg"
hdiutil create -volname "Nexo Retro $version" -srcfolder "$dossier" -ov -format UDZO "$dmg"
echo "Prêt : $dmg ($(du -h "$dmg" | cut -f1))"
