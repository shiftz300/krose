#!/bin/bash
set -euo pipefail
build_dir="$1"
version="$2"
[[ "$version" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] || { echo 'Invalid product version' >&2; exit 1; }
out="$build_dir/out"
if [[ ! -d "$out/Krose.app" && -d "$out/Release/Krose.app" ]]; then out="$out/Release"; fi
app_archs=$(lipo -archs "$out/Krose.app/Contents/MacOS/Krose")
bundles=(Applications/Krose.app Library/Audio/Plug-Ins/VST3/Krose.vst3 Library/Audio/Plug-Ins/Components/Krose.component)
for bundle in "${bundles[@]}"; do
  [[ "$(lipo -archs "$out/${bundle##*/}/Contents/MacOS/Krose")" == "$app_archs" ]]
done
case "$app_archs" in
  *arm64*x86_64*|*x86_64*arm64*) platform=macos-universal ;;
  arm64) platform=macos-arm64 ;;
  x86_64) platform=macos-x86_64 ;;
  *) echo "Unsupported architectures: $app_archs" >&2; exit 1 ;;
esac
stage="$build_dir/installer-root"
# A fresh staging tree cannot retain resources removed from a previous build.
rm -rf -- "$stage"
mkdir -p dist
for bundle in "${bundles[@]}"; do
  mkdir -p "$stage/${bundle%/*}"
  /usr/bin/ditto "$out/${bundle##*/}" "$stage/$bundle"
done
samples="$stage/Library/Application Support/Krose/Samples/$version"
mkdir -p "$samples"
for bank in Factory.samples SEGrand.samples; do
  /usr/bin/ditto "$stage/Applications/Krose.app/Contents/Resources/$bank" "$samples/$bank"
  for bundle in "${bundles[@]}"; do
    rm "$stage/$bundle/Contents/Resources/$bank"
  done
done
expansions="$stage/Library/Application Support/Krose/Expansions"
mkdir -p "$expansions"
/usr/bin/install -m 644 "$out/EXPCM001.pcm" "$expansions/EXPCM001.pcm"
for bundle in "${bundles[@]}"; do
  codesign --force --sign - "$stage/$bundle"
  codesign --verify --deep --strict "$stage/$bundle"
done
pkgbuild --analyze --root "$stage" "$build_dir/installer-components.plist"
python3 - "$build_dir/installer-components.plist" <<'PYCODE'
import plistlib, sys
from pathlib import Path
p = Path(sys.argv[1])
components = plistlib.loads(p.read_bytes())
for component in components:
    component['BundleIsRelocatable'] = False
    component['BundleOverwriteAction'] = 'upgrade'
p.write_bytes(plistlib.dumps(components))
PYCODE
script_dir="$(cd -- "$(dirname -- "$0")/../../packaging/macos/scripts" && pwd)"
pkgbuild --component-plist "$build_dir/installer-components.plist" --root "$stage" --scripts "$script_dir" --identifier dev.LocalInstruments.Krose.installer \
  --version "$version" --install-location / "dist/Krose-$version-$platform.pkg"
pkgutil --payload-files "dist/Krose-$version-$platform.pkg" > dist/macos-payload.txt
rm -rf -- "$stage"
