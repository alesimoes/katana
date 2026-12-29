#!/bin/sh
# Monta o instalador do Windows. Roda no Git Bash com o ambiente do MSVC (cl no PATH) e o Qt (qmake no PATH), com katana.exe ja compilado:
#   desktop-qt/packaging/windows.sh   ->  desktop-qt/packaging/out/katana-studio-setup-x64.exe
set -e
here="$(cd "$(dirname "$0")" && pwd)"; root="$(cd "$here/../.." && pwd)"; b="$root/desktop-qt/build"; w="$here/win"; out="$here/out"
[ -f "$root/katana.exe" ] || { echo "windows.sh: compile o motor antes (build.bat)"; exit 1; }
rm -rf "$w"; mkdir -p "$b" "$w" "$out"
i="$root/desktop-qt/icons"; python "$here/ico.py" "$b/katana.ico" "$i/katana-16.png" "$i/katana-32.png" "$i/katana-48.png" "$i/katana-64.png" "$i/katana-128.png" "$i/katana-256.png"
# o cl antes do gcc que tambem esta no PATH do Git Bash
cmake -S "$root/desktop-qt" -B "$b" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=cl -DKATANA_ICO="$(cygpath -m "$b/katana.ico")"
cmake --build "$b"
cp "$b/katana-desktop-qt.exe" "$w/katana-desktop.exe"; cp "$root/katana.exe" "$w/"
windeployqt --release --no-translations --no-compiler-runtime --no-system-d3d-compiler --qmldir "$(cygpath -m "$root/desktop-qt/qml")" "$(cygpath -m "$w/katana-desktop.exe")"
for p in "$(qmake -query QT_INSTALL_PLUGINS)"/platforms/qoffscreen.dll; do cp "$(cygpath -u "$p")" "$w/platforms/"; done      # para a conferencia sem tela
# as bibliotecas do compilador vao ao lado do programa: o instalador da Microsoft pediria administrador
for f in "$(cygpath -u "$VCToolsRedistDir")"/x64/Microsoft.VC*.CRT/*.dll; do cp "$f" "$w/"; done
sh "$here/stage.sh" "$w" "$w/licenses" "$(qmake -query QT_VERSION)"
iscc="$(command -v ISCC || true)"; [ -n "$iscc" ] || iscc="$(cygpath -u "${ProgramFiles_x86:-C:\\Program Files (x86)}")/Inno Setup 6/ISCC.exe"
v="$(date +%Y.%-m.%-d)"
MSYS2_ARG_CONV_EXCL='*' "$iscc" /Qp "/DKtVer=$v" "/DKtSrc=$(cygpath -w "$w")" "/DKtIco=$(cygpath -w "$b/katana.ico")" "/O$(cygpath -w "$out")" "$(cygpath -w "$here/katana.iss")"
ls -l "$out"
