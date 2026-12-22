#!/bin/bash
# Assemble dist/ (portable): exe + Qt plugins + translations + all MinGW DLLs it needs.
cd "$(dirname "$0")"
mkdir -p dist
cp -ru 3rdparty/microtex/res dist/ 2>/dev/null || { mkdir -p dist; cp -ru 3rdparty/microtex/res dist/; }
cp -ru build/scidavis/{scidavis.exe,*.dll,iconengines,imageformats,platforms,printsupport,styles,translations} dist/
cd dist
for i in 1 2 3; do
  for f in *.exe *.dll platforms/*.dll; do ldd "$f" | grep -i '/ucrt64/' | awk '{print $3}'; done | sort -u |
  while read d; do [ -f "$(basename "$d")" ] || cp "$d" .; done
done
echo "dist ready: $(ls | wc -l) entries"
