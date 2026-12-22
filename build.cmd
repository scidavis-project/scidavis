@echo off
rem One-click rebuild: compiles (with Python scripting) and refreshes dist\ (self-contained portable folder).
rem dist\python is the bundled Python; delete that folder and the program runs without Python scripting.
set MSYSTEM=UCRT64
set MSYS2=D:\Programs\Programming\msys64
"%MSYS2%\usr\bin\bash.exe" -lc "cd '%~dp0' && [ -d build-py ] || cmake -S . -B build-py -G 'MinGW Makefiles' -DCMAKE_BUILD_TYPE=Release -DORIGIN_IMPORT=ON -DSEARCH_FOR_UPDATES=OFF -DDOWNLOAD_LINKS=OFF -DSCRIPTING_PYTHON=ON; cmake --build build-py -j8 && bash dist.sh"
