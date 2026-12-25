# SciDAVis plugins

A plugin is a folder `<program>/plugins/<id>/` with a `plugin.json` and Python code. The program reads
only `plugin.json` at start-up; the code is imported when a menu entry of the plugin is chosen.
SciDAVis does not have to be rebuilt to add, change or remove a plugin.

*Scripting > Plugins > Manage plugins...* switches plugins on and off, installs them from a zip and
removes them. Updating the program keeps the plugins you installed. A plugin is ordinary code that runs
with your rights: install only plugins you trust.

## Layout

```
plugins/symreg/
    plugin.json
    lang/              translations: uk.json, ru.json ...
    symreg/            Python package ("module" in plugin.json)
    native/            optional C/C++ sources of a DLL: not installed, only the built DLL is
```

## plugin.json

```json
{
  "id": "hello",
  "name": "Hello",
  "version": "1.0.0",
  "scidavis": "3.5",
  "module": "hello",
  "description": "Shows the number of tables.",
  "actions": [
    {"id": "open", "menu": "analysis", "call": "show",
     "text": "&Hello...", "tooltip": "...", "shortcut": "Ctrl+Alt+H"}
  ]
}
```

- `id`: the folder name (Latin letters, digits, `_`, `-`); `scidavis`: the oldest program version it works with.
- Texts are in English; the translations are in `lang/`, see below. (An object with languages, `{"en": "Hello", "de": "Hallo"}`, works too.)
- `menu`: `analysis` (Analysis menus of tables and graphs) or `plugins` (Scripting > Plugins).
- `call`: a function of the module without arguments; `dialog.open_dialog` is `open_dialog` in the submodule `dialog`.
- `shortcut` is optional.
- `order` (a number, 0 by default) is the place in the menu; plugins with the same one are sorted by the name.

## Code

`hello.py` for the example above:

```python
import scidavisPlugins as sp

T = sp.translator(__file__)

def show():
    sp.message(T("Tables: %d", len(sp.tables())))
```

## Translations

The code and `plugin.json` hold only English texts. `lang/<language>.json` of the plugin translates them, for
example `lang/de.json`:

```json
{
 "Hello": "Hallo",
 "Tables: %d": "Tabellen: %d"
}
```

A new language is a new file; a text that is not in it stays English. A text kept in a list or a dictionary and
translated later with `T(variable)` is marked with `N = sp.mark`: `MODELS = [N("Line"), N("Parabola")]`. The
texts of the program's own Python parts are translated in the same way in `scidavis/pylib/lang/`.
`tests/py/test_translations.py` finds texts without a translation and translations that nobody uses.

The modules of the installed plugins can be imported in scripts, notes and the console: `import scidavisTools`.

`scidavisPlugins` has `lang()`, `translator()`, `main_window()` (parent for dialogs), `tables()`, `table(name)`,
`column_values(t, col)`, `add_column(t, name, values)` and `message()`. PyQt6, numpy and scipy are bundled.
Keep a reference to a dialog that is not modal, or Python deletes it at once.

## Building and packing

```
bash plugins/build-plugin.sh symreg      # -> build-plugins/symreg-1.0.0.zip
```

This builds `native/` on its own (for symreg only GSL is needed) and packs the zip. The full build of
SciDAVis also builds the bundled plugins; `-DBUILD_BUNDLED_PLUGINS=OFF` leaves their native parts out.
