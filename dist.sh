#!/bin/bash
# Assemble dist/ (portable): exe + Qt plugins + translations + all MinGW DLLs it needs,
# and (when WITH_PYTHON=1, default) the bundled Python in dist/python.
# One exe: if dist/python is deleted the program simply runs without Python scripting.
cd "$(dirname "$0")"
BUILD=${BUILD:-build-py}
[ -d "$BUILD" ] || BUILD=build
PREFIX=/ucrt64
mkdir -p dist
cp -ru 3rdparty/microtex/res dist/
cp -f $BUILD/scidavis/scidavis_*.qm dist/translations/ 2>/dev/null; cp -ruf $BUILD/scidavis/{scidavis.exe,*.dll,iconengines,imageformats,platforms,printsupport,styles,translations} dist/ 2>/dev/null
cp -u scidavis/scidavisrc.py scidavis/scidavisUtil.py dist/

if [ "${WITH_PYTHON:-1}" = 1 ] && ldd dist/scidavis.exe | grep -qi libpython; then
  PYV=$(ls $PREFIX/lib | grep -E '^python3\.[0-9]+$' | sort -V | tail -1)
  echo "bundling $PYV"
  mkdir -p dist/python/lib/$PYV/site-packages
  tar -C $PREFIX/lib/$PYV --exclude='__pycache__' --exclude='test' --exclude='tests' \
      --exclude='idlelib' --exclude='tkinter' --exclude='turtledemo' --exclude='ensurepip' \
      --exclude='site-packages' --exclude='lib2to3' -cf - . | tar -C dist/python/lib/$PYV -xf -
  SP=$PREFIX/lib/$PYV/site-packages
  for pkg in PyQt5 numpy scipy sip* PyQt5_sip* numpy-* scipy-*; do
    for d in $SP/$pkg; do
      [ -e "$d" ] && tar -C $SP --exclude='__pycache__' --exclude='tests' --exclude='test' \
          --exclude='*.pyi' --exclude='Qt5/qml' -cf - "$(basename $d)" | tar -C dist/python/lib/$PYV/site-packages -xf -
    done
  done
fi

cd dist
# copy every MinGW DLL that an exe / dll / .pyd needs (objdump also works on .pyd, ldd does not)
for i in 1 2 3 4; do
  for f in *.exe *.dll platforms/*.dll $(find python \( -name '*.pyd' -o -name '*.dll' \) 2>/dev/null); do
    objdump -p "$f" 2>/dev/null | awk '/DLL Name:/ {print $3}'
  done | sort -u | while read n; do
    [ -f "$n" ] || { [ -f "$PREFIX/bin/$n" ] && cp "$PREFIX/bin/$n" . ; }
  done
done
echo "dist ready: $(ls | wc -l) entries, $(du -sh . | cut -f1)"
