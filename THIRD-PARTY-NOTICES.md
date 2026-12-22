# Third-party components

SciDAVis itself is free software under the GNU General Public License, version 2 or (at your
option) any later version (see `gpl.txt` / `LICENSE`). The source code of every release is the
tagged state of <https://github.com/sergiokapone/scidavis>.

The portable Windows build bundles the components below. Each keeps its own licence; the exact
terms are in the files named here, in the component's own folder (for the Python packages, in
its `*.dist-info` folder) or at the given address.

**Note on the licence of the binary.** The portable build includes PyQt5 and GSL, which are
available under the GNU GPL version 3. SciDAVis allows "version 2 or any later version", so the
build as a whole is distributed under the GPL version 3. If you build SciDAVis yourself without
the optional Python part (`WITH_PYTHON=0`), PyQt5 is not part of it.

## Compiled into the program (source in `3rdparty/`)

| Component | Licence | Where |
|---|---|---|
| Qwt 5 (Qt5 port) | Qwt License 1.0 (LGPL with exceptions) | `3rdparty/qwt5-qt5/COPYING` |
| QwtPlot3D (with gl2ps) | QwtPlot3D licence (zlib-like); gl2ps: GL2PS licence or LGPL | `3rdparty/qwtplot3d/LICENSE`, `COPYING.GL2PS` |
| liborigin (Origin project import) | GPL 3 | `3rdparty/liborigin/COPYING` |
| MicroTeX (LaTeX in plots) | MIT | `3rdparty/microtex/LICENSE` |
| MicroTeX fonts and symbol sets | Knuth licence, SIL OFL, and the licences next to them | `res/fonts/licences/`, `res/*/LICENSE` |
| minigzip / zlib code | zlib licence | `3rdparty/minigzip/` |

## Libraries next to the program (`*.dll`)

| Component | Licence |
|---|---|
| Qt 5 (Core, Gui, Widgets, Network, Svg, OpenGL, PrintSupport, Xml, ...) | LGPL 3 / GPL, dynamically linked; sources: <https://download.qt.io/> |
| GNU Scientific Library (libgsl) | GPL 3 |
| muParser | MIT |
| GCC runtime (libgcc, libstdc++, libgomp, libgfortran), mingw-w64 runtime (winpthreads) | GPL 3 with the GCC Runtime Library Exception; MIT/ZPL |
| zlib, libpng, libjpeg-turbo, libtiff, libwebp, libzstd, libbrotli, libdeflate, libLerc, libaom, libdav1d, SVT-AV1, libavif | zlib, libpng, IJG/BSD, libtiff, BSD, BSD, MIT, BSD |
| FreeType, HarfBuzz, FriBidi, ICU, PCRE2, SQLite, expat, libffi, OpenSSL | FreeType licence, MIT, LGPL, ICU licence, BSD, public domain, MIT, MIT, Apache 2.0 |

These DLLs are the unmodified builds of the MSYS2 / MinGW-w64 UCRT64 packages; the sources and
exact licences of each package are listed at <https://packages.msys2.org/>.

## Python (optional, `python/`)

| Component | Licence |
|---|---|
| Python 3.14 | PSF licence (`python/lib/python3.14/LICENSE.txt`) |
| PyQt5, sip | GPL 3 (Riverbank Computing) |
| numpy, scipy | BSD 3-clause |
| IPython, ipykernel, jupyter_client, jupyter_core, traitlets, comm, qtconsole, qtpy | BSD 3-clause / MIT |
| matplotlib, contourpy, cycler, kiwisolver, fonttools, pyparsing, python-dateutil, Pillow | Matplotlib (PSF-style), BSD, MIT, HPND and similar |
| prompt_toolkit, Pygments, jedi, parso, tornado, pyzmq, psutil, six, packaging, platformdirs, ... | BSD, Apache 2.0, MIT, LGPL (libzmq) |

The licence file of each package is in `python/lib/python3.14/site-packages/<package>*.dist-info/`.

## Original SciDAVis and QtiPlot

SciDAVis was written by the original team up to release 2.8 and is based on QtiPlot; the credits
are in *Help > About SciDAVis*. Since release 3.0 it is developed further by
[sergiokapone](https://github.com/sergiokapone).
