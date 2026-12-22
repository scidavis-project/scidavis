@echo off
rem One-click rebuild: compiles and refreshes dist\ (self-contained portable folder).
set MSYSTEM=UCRT64
set MSYS2=D:\Programs\Programming\msys64
"%MSYS2%\usr\bin\bash.exe" -lc "cd '%~dp0' && [ -d build ] || cmake -S . -B build -G 'MinGW Makefiles' -DCMAKE_BUILD_TYPE=Release -DORIGIN_IMPORT=ON -DSEARCH_FOR_UPDATES=OFF -DDOWNLOAD_LINKS=OFF; cmake --build build -j8 && bash dist.sh"
