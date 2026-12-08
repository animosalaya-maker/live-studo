#!/usr/bin/env bash
# Assemble the portable Windows package of a cross-compiled live.studio build.
#
#   package-windows.sh OUT_DIR APP_BUILD OBS_INSTALL OBS_DEPS QT_WINDOWS
#
# Layout (same as the CI package): bin/64bit (exe + DLLs + Qt plugins), obs-plugins/64bit, data.
# Copies every DLL the binaries import that exists in OBS_DEPS/bin or QT_WINDOWS/bin.
set -euo pipefail
out=$1 app=$2 obs=$3 deps=$4 qt=$5
readobj=$(command -v llvm-readobj || ls /usr/bin/llvm-readobj-* | sort -V | tail -1)

rm -rf "$out"
mkdir -p "$out/bin/64bit"
cp -r "$obs/bin" "$obs/obs-plugins" "$obs/data" "$out/"
rm -f "$out"/bin/64bit/*.pdb "$out"/obs-plugins/64bit/*.pdb
rm -f "$out"/bin/64bit/obs-frontend-api.dll
cp "$app/live.studio.exe" "$out/bin/64bit/"

bin="$out/bin/64bit"
# Qt plugins the app needs (windeployqt cannot run here).
for p in platforms/qwindows.dll styles/qwindowsvistastyle.dll \
         imageformats/qico.dll imageformats/qjpeg.dll imageformats/qgif.dll imageformats/qsvg.dll \
         iconengines/qsvgicon.dll tls/qschannelbackend.dll tls/qcertonlybackend.dll \
         networkinformation/qnetworklistmanager.dll; do
  if [ -f "$qt/plugins/$p" ]; then
    mkdir -p "$bin/$(dirname "$p")"
    cp "$qt/plugins/$p" "$bin/$p"
  fi
done
mkdir -p "$bin/translations"
for t in qtbase_ar.qm qtbase_en.qm; do
  [ -f "$qt/translations/$t" ] && cp "$qt/translations/$t" "$bin/translations/"
done

# Transitive closure of imported DLLs.
changed=1
while [ $changed = 1 ]; do
  changed=0
  while IFS= read -r dll; do
    lower=$(echo "$dll" | tr A-Z a-z)
    if find "$out" -iname "$lower" -print -quit | grep -q .; then continue; fi
    src=$(find "$deps/bin" "$qt/bin" -maxdepth 1 -iname "$lower" -print -quit)
    if [ -n "$src" ]; then
      cp "$src" "$bin/"
      changed=1
    fi
  done < <(find "$out" \( -iname '*.dll' -o -iname '*.exe' \) -print0 |
           xargs -0 "$readobj" --coff-imports 2>/dev/null | sed -n 's/^ *Name: \(.*\.dll\)$/\1/Ip' | sort -u)
done

# Report what is still unresolved (should only be Windows system DLLs and the VC++ runtime).
find "$out" \( -iname '*.dll' -o -iname '*.exe' \) -print0 |
  xargs -0 "$readobj" --coff-imports 2>/dev/null | sed -n 's/^ *Name: \(.*\.dll\)$/\1/Ip' | sort -uf |
  while read -r dll; do
    find "$out" -iname "$dll" -print -quit | grep -q . || echo "$dll"
  done > "$out/../unresolved-dlls.txt"
