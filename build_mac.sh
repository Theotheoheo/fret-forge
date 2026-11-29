#!/bin/bash
# Build Fretforge on a Mac and create Fretforge-macOS.pkg (AU + VST3, universal arm64+x86_64).
# Needs: Xcode command line tools (xcode-select --install) and CMake (brew install cmake).
set -euo pipefail
cd "$(dirname "$0")"

cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release -j "$(sysctl -n hw.ncpu)"

ART=build/Fretforge_artefacts/Release
AU="$ART/AU/Fretforge.component"; VST3="$ART/VST3/Fretforge.vst3"

# Ad-hoc sign so Apple Silicon Macs will load the bundles (no paid developer account needed)
for b in "$AU" "$VST3"; do codesign --force --deep --sign - "$b"; done

rm -rf pkgroot out && mkdir -p out pkgroot/au/Library/Audio/Plug-Ins/Components pkgroot/vst3/Library/Audio/Plug-Ins/VST3
cp -R "$AU"   pkgroot/au/Library/Audio/Plug-Ins/Components/
cp -R "$VST3" pkgroot/vst3/Library/Audio/Plug-Ins/VST3/
pkgbuild --root pkgroot/au   --identifier com.fretforge.au   --version 0.1.0 out/AU.pkg
pkgbuild --root pkgroot/vst3 --identifier com.fretforge.vst3 --version 0.1.0 out/VST3.pkg
productbuild --package out/AU.pkg --package out/VST3.pkg Fretforge-macOS.pkg

echo
echo "Done: $(pwd)/Fretforge-macOS.pkg"
echo "Install it (right-click > Open the first time, since it is not notarised), then rescan plug-ins in Ableton."
