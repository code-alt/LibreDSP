#!/usr/bin/env bash
# Puts the built plugins, the install steps and every license into one zip.
#   package/package.sh <Windows|macOS> <build folder> <JUCE folder>
set -euo pipefail
platform=$1 build=$2 juce=$3/modules

version=$(sed -n 's/^project(LibreDSP VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)
if [ "${GITHUB_REF_TYPE:-}" = tag ] && [ "$GITHUB_REF_NAME" != "v$version" ]; then
  echo "The tag is $GITHUB_REF_NAME but CMakeLists.txt says $version."
  exit 1
fi

stage=$build/package/stage
rm -rf "$build/package"
mkdir -p "$stage/LibreDSP" "$stage/Licenses"
cp -Rp "$build"/*_artefacts/Release/VST3/*.vst3 "$stage/LibreDSP/"
built=$(find "$stage/LibreDSP" -maxdepth 1 -name '*.vst3' | wc -l)
wanted=$(grep -c '^ldsp_plugin(' CMakeLists.txt)
[ "$built" -eq "$wanted" ] || { echo "Found $built plugins, expected $wanted."; exit 1; }

cp "package/INSTALL-$platform.txt" "$stage/INSTALL.txt"
cp LICENSE "$stage/LICENSE.txt"

# Everything below ends up inside the plugins, and asks for its notice to travel with them.
to=$stage/Licenses
sed '/\*\//q' third_party/pffft/pffft.c > "$to/PFFFT.txt"
cp assets/sounds/CREDITS.md "$to/Sounds.txt"
cp assets/fonts/YoungSerif-OFL.txt "$to/Young Serif.txt"
cp assets/fonts/IBMPlexSansCondensed-OFL.txt "$to/IBM Plex Sans Condensed.txt"
cp "$3/LICENSE.md" "$to/JUCE.txt"
cp "$juce/juce_audio_processors_headless/format_types/VST3_SDK/LICENSE.txt" "$to/VST3 SDK.txt"
cp "$juce/juce_core/zip/zlib/LICENSE" "$to/zlib.txt"
cp "$juce/juce_graphics/fonts/harfbuzz/COPYING" "$to/HarfBuzz.txt"
cp "$juce/juce_graphics/unicode/sheenbidi/LICENSE" "$to/SheenBidi.txt"
cp "$juce/juce_graphics/drawables/lunasvg/LICENSE" "$to/LunaSVG.txt"
cp "$juce/juce_graphics/drawables/lunasvg/plutovg/LICENSE" "$to/PlutoVG.txt"
cp "$juce/juce_graphics/image_formats/pnglib/LICENSE" "$to/libpng.txt"
cp "$juce/juce_graphics/image_formats/jpglib/README" "$to/jpeglib.txt"
cp "$juce/juce_graphics/image_formats/libwebp/COPYING" "$to/libwebp.txt"
cp "$juce/juce_audio_formats/codecs/flac/Flac Licence.txt" "$to/FLAC.txt"
cp "$juce/juce_audio_formats/codecs/ogg/COPYING" "$to/libogg.txt"
cp "$juce/juce_audio_formats/codecs/vorbis/COPYING" "$to/libvorbis.txt"
cp "$juce/juce_audio_formats/codecs/opus/opus/COPYING" "$to/Opus.txt"
cp "$juce/juce_audio_formats/codecs/opus/opusfile/COPYING" "$to/opusfile.txt"
cp "$juce/juce_audio_formats/codecs/opus/libopusenc/COPYING" "$to/libopusenc.txt"

zip=$PWD/$build/package/LibreDSP-$version-$platform.zip
if [ "$platform" = macOS ]; then
  # JUCE adds moduleinfo.json after it signs, which breaks the seal, so sign again now that nothing else changes.
  for plugin in "$stage"/LibreDSP/*.vst3; do codesign --force --sign - "$plugin"; done
  ditto -c -k --norsrc "$stage" "$zip"   # keeps the bundles and their signatures intact
else
  (cd "$stage" && 7z a -tzip -mx=9 -bso0 "$zip" .)
fi
echo "made $zip"
