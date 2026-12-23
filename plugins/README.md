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
    symreg/            Python package ("module" in plugin.json)
    native/            optional C/C++ sources of a DLL: not installed, only the built DLL is
```

## plugin.json

```json
{
  "id": "hello",
  "name": {"en": "Hello", "uk": "Привіт"},
  "version": "1.0.0",
  "scidavis": "3.5",
  "module": "hello",
  "description": {"en": "Shows the number of tables."},
  "actions": [
    {"id": "open", "menu": "analysis", "call": "show",
     "text": {"en": "&Hello...", "uk": "&Привіт..."}, "tooltip": {"en": "..."}, "shortcut": "Ctrl+Alt+H"}
  ]
}
```

- `id`: the folder name (Latin letters, digits, `_`, `-`); `scidavis`: the oldest program version it works with.
- Texts are a string or an object with languages; `en` is used when the language of the program is missing.
- `menu`: `analysis` (Analysis menus of tables and graphs) or `plugins` (Scripting > Plugins).
- `call`: a function of the module without arguments; `dialog.open_dialog` is `open_dialog` in the submodule `dialog`.
- `shortcut` is optional.

## Code

`hello.py` for the example above:

```python
import scidavisPlugins as sp

def show():
    sp.message(sp.tr({"en": "Tables: %d", "uk": "Таблиць: %d"}, len(sp.tables())))
```

`scidavisPlugins` has `lang()`, `tr()`, `main_window()` (parent for dialogs), `tables()`, `table(name)`,
`column_values(t, col)`, `add_column(t, name, values)` and `message()`. PyQt6, numpy and scipy are bundled.
Keep a reference to a dialog that is not modal, or Python deletes it at once.

## Building and packing

```
bash plugins/build-plugin.sh symreg      # -> build-plugins/symreg-1.0.0.zip
```

This builds `native/` on its own (for symreg only GSL is needed) and packs the zip. The full build of
SciDAVis also builds the bundled plugins; `-DBUILD_BUNDLED_PLUGINS=OFF` leaves their native parts out.
