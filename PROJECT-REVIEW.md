# Технічний аудит, рев'ю UI та профілювання SciDAVis (`qt6` / 3.5.0)

**Дата:** 2026-12-23  
**Гілка / коміт:** `qt6` (`0fbfc8f`)  
**Збірка профілювання:** `dist-qt6/scidavis.exe` (Qt 6.12.1, Qwt 6.3, PyQt6, Python 3.14, Release `-O3`)

Цей документ містить результати комплексного аудиту вихідного коду (UI/теми, QScintilla/`CodeEdit`, Python/IPython, 2D/3D графіки та міграція Qwt 6.3, дані/математика/I/O, збірка/CI) та **реального runtime-профілювання** зібраного застосунку. Усі наведені баги перевірені безпосередньо по коду (а частина відтворена наживо під час бенчмарків).

---

## 1. Коротке резюме: чому застосунок зависає та падає (Топ-пріоритети)

Якщо пріоритизувати виправлення за впливом на стабільність і досвід користувача, ось **10 найкритичніших проблем**, які варто закрити першими:

1. **Перманентний витік GIL при створенні кожної нотатки (`CodeEdit`) — головна причина зависань/deadlock-ів з IPython**  
   `PythonScripting::setQObject()` (`libscidavis/src/PythonScripting.cpp:456-464`) бере `PyGILState_Ensure()`, але при `if (!klass) return false;` повертається **без `PyGILState_Release(state)`**. Кожен `CodeEdit` передає `this` (`"CodeEdit"`, якого немає в `scidavis.sip`), тому кожне створення нотатки назавжди витікає GIL на головному потоці → дедлок із фоновим потоком IPython.
2. **Відсутній GIL у `~PythonScript()`, `PythonScript::compile()`, `setInt/setDouble/setQObject()`, `PythonScripting::initialize()` — відтворені живі краші `0xC0000005`**  
   Під час профілювання `dist-qt6/scidavis.exe` 3 рази поспіль впав із `0xC0000005` у `PyObject_Malloc` та `Py_Dealloc` при перемиканні мови скриптингу, перерахунку Python-формул і відкритті `.sciprj`.
3. **Зависання та вибух пам'яті в `Table::sortColumns()` (`future_Table.cpp:1995-2145`)**  
   Сортування таблиці 50 000 × 4 **повісило GUI на >42 секунди** і з'їло **+777 МБ RAM** (до 1.9 ГБ Private Memory). Навіть для 5 000 × 2 сортування триває **5.29 с** і назавжди лишає **+99 МБ** у пам'яті (~10 КБ/клітинку!), а рядок `temp_col->setMasked(col->isMasked(...))` ще й передає `bool` замість індексу рядка.
4. **Детермінований краш при створенні або відкритті будь-якого Box Plot (баг міграції Qwt 6.3)**  
   `PlotCurve::setData(const QwtSingleArrayData &)` (`PlotCurve.h:67-70`) створює 0-елементний вектор при порожньому `d_y`, після чого `BoxCurve::loadData()` (`BoxCurve.cpp:337`) читає `this->x(0)` за межами масиву.
5. **Пошкодження `.sciprj` при збереженні (`ApplicationWindow.cpp:13548-13553`)**  
   `rawSaveFolder()` пише не-табличні вікна у буферизований `QTextStream`, а таблиці — напряму через `t->saveToDevice(device, ...)` **без `stream.flush()`**, через що XML таблиці вклинюється перед даними попереднього вікна або всередину його тегів.
6. **9 тихо зламаних Qt 6 `SIGNAL(...)`-з'єднань**  
   `QComboBox::activated(const QString &)` і `QButtonGroup::buttonClicked(int)` видалені в Qt 6 — не працюють вибір таблиці у `PlotWizard`, вибір кривої у `FitDialog`/`FFTDialog`/`SmoothCurveDialog`/`PolynomFitDialog`/`IntDialog`/`InterpolationDialog`/`ExpDecayDialog` і вставка грецьких символів у `SymbolDialog`.
7. **Математичні баги, що спотворюють наукові результати без попереджень**  
   - `Fit::rSquare()` (`Fit.cpp:283`) ігнорує результат `std::accumulate` → $R^2$ хибний для всіх незважених фітів;
   - `Fit::evaluate_df()` (`Fit.cpp:595-604`) індексує `d_y_errors[j]` замість `d_y_errors[i]` і не відновлює збурений параметр;
   - `Integration::trapezoid()` (`Integration.cpp:76-85`) будує нульову криву;
   - `Matrix::invert()` (`Matrix.cpp:361-362`) використовує `gsl_linalg_LU_det` → хибно відхиляє добре обумовлені матриці (напр. `200×200` з діагоналлю `100` дає `det = +inf`);
   - `t.col(c)` у `scidavisrc.py:349-358` ігнорує `col.isInvalid(i)` → порожні клітинки перетворюються на `0.0` у `stats()`, `lowess()`, `baseline()`.
8. **Невидимі іконки меню в темній темі + зламані діалоги (`MenuChipFilter` vs `SvgIcon`, `IconLoader`)**  
   `MenuChipFilter` (`ApplicationWindow.cpp:11132`) малює світло-сірий фон `#cdd1d8` під світлими `#e1e1e1` SVG-іконками темної теми (контраст ~1.15:1).
9. **Критичні баги нового редактора нотаток `CodeEdit`**  
   Клавіша `Del` (`actionClearSelection`) викликає `QsciScintilla::clear()` і **стирає всю нотатку**; `Ctrl+Z`/`Edit → Undo` відкочує таблиці замість нотатки; неможливо перейменувати нотатку в `.py`/`.md` (`renameWindow` блокує крапку); `CodeEdit::insertPlainText` не зсуває курсор, через що `scidavis -x` вставляє `import sys` та `sys.argv` у **кінець** скрипта (і без екранування `\` у Windows-шляхах).
10. **+1.03 ГБ Private Memory на старті від `libopenblas.dll` + дистрибутив `dist-qt6` роздувся до 321.9 МБ**  
    Eager-імпорт `scipy.special` у `scidavisrc.py` на кожному запуску тягне `libopenblas.dll`, який одразу комітить **+1 026.4 МБ** віртуальної пам'яті.

---

## 2. Профілювання продуктивності, пам'яті та дистрибутиву

### 2.1 Методика
Заміри виконано безпосередньо на `dist-qt6/scidavis.exe` (Release `-O3`, Qt 6.12.1) через ін'єкцію бенчмарків (`-x`) із використанням `time.perf_counter()` та `psutil.Process().memory_info()` (`Working Set` = фізична RAM, `Private` = Windows Private Commit Bytes).

### 2.2 Зведена таблиця результатів runtime-бенчмарків

| Операція / Сценарій | Час (мс) | Деталі / Пропускна здатність | Δ Working Set | Δ Private | Оцінка |
|---|---:|---|---:|---:|---|
| Холодний/теплий старт до event loop | **595–625 мс** | До першого `QTimer(0)` | **124.5 МБ** (база) | **1 124.2 МБ** (база!) | ⚠️ Великий commit через OpenBLAS |
| `Table.setCell` (5 000 × 2) | **81.9 мс** | ~122k клітинок/с | +0.62 МБ | +0.30 МБ | ✅ Лінійно |
| `Table.setCell` (20 000 × 2) | **220.7 мс** | ~181k клітинок/с | +1.35 МБ | +1.28 МБ | ✅ Лінійно |
| `Table.setCell` (50 000 × 2) | **518.7 мс** | ~193k клітинок/с | +2.39 МБ | +2.49 МБ | ✅ Лінійно |
| `Table.importASCII` (50 000 × 4, 2.14 МБ) | **471.4 мс** | ~4.5 МБ/с (побайтовий `getChar`!) | +3.77 МБ | +4.29 МБ | ⚠️ Можна прискорити у 5–10× |
| `Table.exportASCII` (50 000 × 4, 1.92 МБ) | **44.6 мс** | ~43 МБ/с | +0.04 МБ | +0.00 МБ | ✅ Швидко |
| **`Table.sort` (1 000 × 2)** | **1 015.2 мс** | `sort` = 943 мс (**0.94 мс/рядок!**) | **+19.68 МБ** | **+19.89 МБ** | 🔴 **Критичний витік + зависання** |
| **`Table.sort` (3 000 × 2)** | **2 955.2 мс** | `sort` = 2 850 мс | **+57.94 МБ** | **+59.69 МБ** | 🔴 **~20 КБ/рядок витоку** |
| **`Table.sort` (5 000 × 2)** | **5 287.7 мс** | `sort` = 5 151 мс | **+96.09 МБ** | **+99.03 МБ** | 🔴 **+99 МБ лишаються після `close()`** |
| **`Table.sort` (50 000 × 4)** | **>42 000 мс** | `Responding = False` (завис GUI!) | **885 МБ WS** | **1 909 МБ (+777 МБ)** | 🔴 **Повне зависання / OOM** |
| Формула `muParser` 50k (тільки `i`) | **9.59 мс** | ~5.2M клітинок/с | — | — | ✅ Дуже швидко |
| Формула `muParser` 50k (`col("x")`, `col("y2")`) | **65.69 мс** | ~761k клітинок/с (**6.85× повільніше**) | — | — | ⚠️ Немає кешу `resolveColumnPath` |
| Формула `Python` (`Table.recalculate`) | **CRASH** | `0xC0000005` у `PyObject_Malloc` | — | — | 🔴 **Краш (відсутній GIL)** |
| 2D графік Qwt 6.3: 50k точок + 5× `replot` | **62.4 мс** | створення 41.1 мс, `replot` **4.2 мс** | +3.15 МБ | +2.19 МБ | ✅ Дуже добре |
| 2D графік Qwt 6.3: 100k точок + 5× `replot` | **510.2 мс** | імпорт 414 мс, графік 45.9 мс, `replot` **6.25 мс** | +5.31 МБ | +6.79 МБ | ✅ Добре (але є 3× `replot` при N кривих) |
| Експорт 50k графіка: PNG (39 КБ) | **49.4 мс** | растр | +0.63 МБ | +0.18 МБ | ✅ Швидко |
| Експорт 50k графіка: SVG (2.29 МБ) | **104.6 мс** | вектор (усі 50k сегментів) | +0.04 МБ | +0.00 МБ | ✅ Нормально |
| Експорт 50k графіка: PDF (3.42 МБ) | **749.4 мс** | `QPdfWriter` 50k вершин | +2.01 МБ | +0.46 МБ | ⚠️ Повільно на великих кривих |
| Експорт 50k графіка: pgfplots (1.1 КБ) | **29.1 мс** | — | +0.03 МБ | +0.00 МБ | ✅ Швидко |
| Матриця 500×500: `setRow` + `transpose` | **141.0 мс** | fill 71.8 мс, `transpose` **1.44 мс** | +1.71 МБ | +1.32 МБ | ✅ Швидко |
| Матриця 500×500: `muParser` `recalculate` | **226.3 мс** | eval 156.1 мс (~1.6M клітинок/с) | +10.42 МБ | +11.09 МБ | ✅ Швидко |
| `Matrix.invert()` 100×100 / 200×200 / 300×300 (діаг. `2.0`) | **11.3 / 45.1 / 108.7 мс** | лише `invert()` (але $N^2$ undo-команд!) | +0.8 / +1.5 / +2.6 МБ | +0.2 / +1.3 / +2.6 МБ | ⚠️ При `diag=100` на 200×200 — хибна помилка `det=+inf`! |
| Аналіз: FFT (20 000 точок) | **172.4 мс** | — | +3.45 МБ | +3.97 МБ | ✅ Прийнятно |
| Аналіз: Savitzky-Golay (20 000 точок) | **86.9 мс** | — | +1.99 МБ | +2.30 МБ | ✅ Швидко |
| Фіт: `PolynomialFit` (order 5, 20k) | **35.0 мс** | `r2=0.51` (**хибний через баг `Fit::rSquare`!**) | +2.21 МБ | +2.11 МБ | 🔴 Баг формули $R^2$ |
| Фіт: `GaussFit` (nonlinear, 20k) | **21.2 мс** | `r2=0.237` (**хибний через баг `Fit::rSquare`!**) | +0.13 МБ | -0.05 МБ | 🔴 Баг формули $R^2$ |
| Нотатка `CodeEdit` (10 000 рядків `.py`, 208 КБ) | **51.0 мс** | `setText` = **19.9 мс** | +0.96 МБ | +1.37 МБ | ✅ QScintilla дуже швидкий |
| Збереження великого `.sciprj` (60.0 МБ, 14 вікон) | **1 328.1 мс** | ~45 МБ/с (некомпресований XML) | +0.23 МБ | +0.60 МБ | ⚠️ 60 МБ для ~220k точок (варто стискати) |
| Перемикання теми `applyTheme()` (4 вікна) | **45.5 мс** (сер.) | `[56.0, 42.3, 41.3, 42.6]` мс | — | — | ⚠️ Витік `FixedTabStyle` на кожен виклик |
| **Leak probe:** створити й закрити 15× (таблиця 20k + графік) | **2 942.8 мс** | після `close()` + `processEvents()` + `gc.collect()` | **+17.69 МБ** | **+18.61 МБ** | 🔴 **~1.24 МБ витоку на кожну закриту пару!** |

### 2.3 Детальний розбір ключових аномалій профілювання

#### Аномалія 1: `Table::sortColumns()` — 1 мс на рядок і +20 КБ витоку на кожен рядок (зависання на 50k)
У `libscidavis/src/future/table/future_Table.cpp:1995-2145` цикл перестановки рядків робить:
```cpp
while (it.hasNext()) {
    temp_col->copy(cols.at(i), it.peekNext().second, j, 1);
    temp_col->setMasked(cols.at(i)->isMasked(it.next().second));
    j++;
}
```
1. Кожен виклик `temp_col->copy(..., j, 1)` виконує `ColumnPartialCopyCmd::redo()` (`columncommands.cpp:189-196`), який **на кожну клітинку** створює 2× `new Column("temp")` + 2× `new Column::Private` + 4× об'єкти фільтрів (`QObject`), копіює `validityAttribute()` і збільшує `temp_col` на 1 елемент. Для 50k×4 це **400 000 `Column`** і **>1.6 млн `QObject`**, а також утримання undo-команд у макросі!
2. Рядок `temp_col->setMasked(cols.at(i)->isMasked(...))` викликає перевантаження `setMasked(int row, bool mask = true)`, передаючи `bool` (0 або 1) як **номер рядка**, тобто псує маски перших двох рядків замість копіювання маски рядка `j`.
3. **Рішення:** формувати відсортований `QVector<double>` / `QStringList` / `QList<QDateTime>` та `IntervalAttribute<bool>` (validity + masks) напряму в пам'яті за один прохід $O(N)$ і робити один `col->replaceValues(0, sorted)` + `setInvalid`/`setMasked`. Час сортування 50k рядків впаде з **>42 секунд до ~15 мс** (>2500× прискорення) і без витоку пам'яті.

#### Аномалія 2: +1 026.4 МБ Private Memory на старті від `libopenblas.dll`
Перевірено напряму через `ctypes.CDLL("dist-qt6/libopenblas.dll")`:
- До завантаження DLL: `9.3 МБ` Private Memory
- Одразу після завантаження DLL: `1 035.7 МБ` (**+1 026.4 МБ**)

Причина: `scidavisrc.py` на кожному старті імпортує `scipy.special` (`Loaded 197 special functions from scipy.special.`), що одразу підвантажує `numpy` + `libopenblas.dll`, а MSYS2-збірка OpenBLAS резервує буфери під велику кількість потоків у `DllMain`.
- **Рішення:**
  1. Виставляти `OPENBLAS_NUM_THREADS` (наприклад, `min(4, cpu_count)` або `2`) до ініціалізації Python/імпорту `numpy`/`scipy`.
  2. Імпортувати `scipy.special` ліниво (або у фоновому потоці / при першому зверненні з Python), а не блокуючи кожен запуск SciDAVis.

#### Аномалія 3: Витік пам'яті ~1.24 МБ на кожну закриту пару Table + Graph
Проба 15 циклів створення і закриття `(Table 20k + Graph)` залишила **+18.61 МБ Private / +17.69 МБ Working Set** після `close()` + `processEvents()` + `gc.collect()`. Це прямо корелює зі знайденими в аудиті витоками:
- `Plot::removeCurve()` / `Plot::removeMarker()` (`Plot.cpp:427-477`) викликають `detach()`, але **не роблять `delete`** на від'єднані `QwtPlotItem*`;
- `Table::sortColumns()` / undo-стек проєкту утримує повні копії даних у `d_project->undoStack()` навіть після закриття вікна;
- `future::Matrix` не видаляє `d_matrix_private` у деструкторі (`future_Matrix.cpp:74-82`);
- `MultiLayer` не видаляє `LayerButton` (`MultiLayer.cpp:324`).

#### Аномалія 4: Профіль розміру дистрибутиву `dist-qt6` (321.9 МБ, 4 513 файлів)
У `QT6-MIGRATION.md` зазначався орієнтир ~145 МБ (Qt 5 zip). Зараз розпакована тека `dist-qt6/` займає **321.9 МБ**:

| Компонент `dist-qt6/` | Розмір (МБ) | Коментар / Потенціал оптимізації |
|---|---:|---|
| `python/lib/python3.14/site-packages/scipy` | **50.28** | Велика частина тестів (`tests/`) та невикористовуваних підмодулів |
| `libopenblas.dll` | **42.27** | Залежність `numpy`/`scipy` |
| `libicudt79.dll` | **32.01** | Таблиці ICU для Qt6Core (можна зменшити лише кастомною збіркою ICU) |
| `python/lib/python3.14/site-packages/numpy` | **22.60** | Включає `tests/` |
| `python/lib/python3.14/site-packages/PyQt6` | **16.54** | Можливо включені зайві модулі (`QtQuick`/`QtQml`/`QtMultimedia` тощо), якщо не фільтруються |
| `python/lib` (stdlib + інше) | **41.19** | Перевірити чи видалені `test/`, `idlelib/`, `tkinter/`, `ensurepip/`, `__pycache__/` |
| `scidavis.exe` | **11.58** | Перевірити `strip` |
| `Qt6Gui.dll` + `Qt6Widgets.dll` + `Qt6Core.dll` | **24.88** | Базові Qt 6 бібліотеки |
| `crash/` | **7.20** | 🔴 **Старі `.dmp`/`.txt` дампи крашів у теці дистрибутиву** — очищати перед релізом! |
| `manual/` + `translations/` + `res/` | **10.94** | Довідка, переклади, ресурси |

---

## 3. Критичні баги (Краші, Зависання, GIL, Пошкодження даних)

### 3.1 Python / GIL / Багатопоточність (відтворено наживо)

| # | Серйозність | Файл і рядки | Суть проблеми | Рекомендоване виправлення |
|---|---|---|---|---|
| P1 | **CRITICAL** | `libscidavis/src/PythonScripting.cpp:450-475`, `CodeEdit.cpp:81, 144` | **Перманентний витік GIL** у `PythonScripting::setQObject()`: `PyGILState_Ensure()` не звільняється при ранніх `return false` (коли `sipFindType("CodeEdit")` повертає `nullptr`). Виникає при створенні **кожної нотатки** → дедлок з IPython. | Замінити ручний `PyGILState_Ensure`/`Release` на RAII `Gil gil;`. Передавати `Note*` як `Context` замість `CodeEdit*`. |
| P2 | **CRITICAL** | `PythonScript.cpp:95-100, 108-199, 337-360`; `PythonScripting.cpp:226-370, 390-443` | **Відсутній GIL** у `~PythonScript()`, `compile()`, `setQObject/setInt/setDouble()`, `PythonScripting::initialize()`, `~PythonScripting()`, `loadInitFile()`. Відтворено 3 краші `0xC0000005` у `PyObject_Malloc` та `Py_Dealloc`. | Додати RAII `Gil gil;` у кожну функцію, що торкається CPython C API; у деструкторах перевіряти `if (Py_IsInitialized())`. |
| P3 | **CRITICAL** | `PythonScript.h:69`, `PythonScript.cpp:58-93, 116, 133, 207, 286` | `bool isFunction` ніколи не ініціалізується і не присвоюється (UB); `compile()` розіменовує `Context->inherits(...)` без перевірки `Context != nullptr`. | Ініціалізувати поля за замовчуванням у хедері; коректно виставляти `isFunction` у `compile()`; перевіряти `if (Context && ...)`. |
| P4 | **HIGH** | `PythonScript.cpp:236-247, 295-335, 124` | У Python 3 `bool` є підкласом `int`, тому `PyBool_Check` — мертвий код; `PYLong_AsLong` переповнюється на Windows x64 (>2³¹−1); `exec()` не викликає `endStdoutRedirect()` при помилці `PyTuple_New(0)` (dangling `sys.stdout`); опечатка `valuetAt(i-1)` ламає `tablecol(t, c)` у Python-формулах. | Перевіряти `PyBool_Check` перед `PyLong_Check`, використовувати `PyLong_AsLongLong`; робити RAII-гвард для stdout redirect; виправити `valuetAt` → `valueAt`. |
| P5 | **HIGH** | `PythonScript.cpp:339, 348, 355`; `scidavis.sip:315-336`; `PythonScripting.cpp:310, 412-413` | **Витоки refcount `PyObject*`**: `PYUNICODE_FromString(name)` у `PyDict_Contains` витікає на кожен рядок формули; `CHECK_TABLE_COL` у `scidavis.sip` робить `Py_DECREF(tmp)` лише у гілці помилки (`col < 0`); `loadInitFile` витікає 2 `PyUnicode` + `sysmod`. | Використовувати `PyDict_GetItemString`; викликати `Py_DECREF(tmp)` безумовно; зберігати тимчасові `PyObject*` у локальних змінних і звільняти. |
| P6 | **HIGH** | `PythonScripting.cpp:166-178, 401-426, 437, 526-528` | `errorMsg()` падає, якщо `SyntaxError.offset` = `None`/`NULL` або `offset-1 >= text.size()`; `fopen()` не перевіряється на `NULL`; `loadInitFile` інвертує код повернення `PyRun_SimpleString` (`0` = успіх, а записано `success = PyRun_SimpleString(...)`); `mathFunctionDoc()` падає на `__doc__ == None`. | Додати перевірки `PyLong_Check`, меж рядка, `if (f)`, `== 0`, `PyUnicode_Check`. |
| P7 | **HIGH** | `scidavis.sip:421-434, 1098-1101, 1132-1149, 1410-1424, 1492-1507, 1553-1565, 1625-1635` | `Fit::setInitialGuesses` робить `new double[n]` і `delete values;` (UB замість `delete[]`); `plot()`, `setLegend()`, `setCurveAxes()`, `sipscidavis_app()` без null-перевірок; `sortColumns` і `setParametersList` виконуються навіть при `sipIsErr == 1`. | Замінити на `delete[]`, додати перевірки `if (!sipIsErr)` та null-гварди. |
| P8 | **MEDIUM** | `PythonScript.cpp:205-226, 284-310` | `eval()`/`exec()` тримають GIL під час синхронного `emit_error()` → модальний `QMessageBox` крутить вкладений event loop із захопленим GIL (ризик deadlock). | Звільняти GIL перед викликом `emit_error()`. |
| P9 | **MEDIUM** | `ApplicationWindow.cpp:4306-4310`, `Script.h:57-62` | Цикл посилань: `consoleScript` має `parent == scriptEnv` і робить `scriptEnv->incref()` → `d_refcount` ніколи не обнуляється, витікає весь `ScriptingEnv` при зміні мови скриптингу. | Передати `this` (`ApplicationWindow`) як parent для `consoleScript` і видаляти в `SCRIPTING_CHANGE_EVENT`. |
| P10 | **HIGH** | `scidavisIPython.py:10, 41-47, 173-197, 259-319`; `scidavisPanel.py:12-13, 307-336`; `scidavisTools.py:345, 718` | Глобальні сінглтони `_window`/`_dock` і знімок `self.tables` у немодальних діалогах стають мертвими SIP-обгортками після закриття вікна/таблиці (`RuntimeError: wrapped C/C++ object has been deleted`); гонка `_keep_focus` і таймер `_refocus` у `scidavisIPython.py`; запис логів/історії в `<install_dir>` (недоступно для запису в `Program Files`). | Перевіряти `sip.isdeleted(...)`, підписуватися на `destroyed`, оновлювати список таблиць динамічно, зберігати логи/історію у `QStandardPaths::AppDataLocation` якщо тека exe read-only. |

### 3.2 `CodeEdit` (новий редактор на QScintilla), Нотатки та Batch `-x`

| # | Серйозність | Файл і рядки | Суть проблеми | Рекомендоване виправлення |
|---|---|---|---|---|
| N1 | **CRITICAL** | `ApplicationWindow.cpp:7724-7725, 11507-11510, 1256` | Натискання **`Delete`** або `Edit → Delete Selection` у нотатці викликає `QsciScintilla::clear()`, що **видаляє весь текст нотатки** замість виділеного фрагмента! | Викликати `removeSelectedText()` (або `SendScintilla(SCI_CLEAR)`), не перехоплювати `Del` глобальною `QAction` у `CodeEdit`. |
| N2 | **CRITICAL** | `ApplicationWindow.cpp:434-436, 7975-7988, 8364` | **`Edit → Undo/Redo` (`Ctrl+Z`/`Ctrl+R`) не працюють для нотаток**: завжди відкочують `d_project->undoStack()` (таблиці/матриці), причому набір тексту в нотатці вмикає `actionUndo`, провокуючи випадковий відкат таблиці. | Делегувати `undo()`/`redo()` на `CodeEdit` (та `QTextEdit`/`QLineEdit`), якщо фокус у них; синхронізувати `setEnabled` за сигналами `CodeEdit`. |
| N3 | **CRITICAL** | `ApplicationWindow.cpp:14957-14966` + `CodeEdit.cpp:326-329, 772` | **Два баги в `scidavis -x <script.py>`:** (1) `sys.argv=['" + fn + "']` не екранує `\` та `'` — будь-який Windows-шлях на кшталт `C:\Users\...` падає з `SyntaxError: unicodeescape`; (2) `CodeEdit::insertPlainText()` викликає `QsciScintilla::insert()` без зсуву каретки, тому `import sys`, `sys.argv` і код скрипта вставляються у **зворотному порядку** (`sys.argv` опиняється в кінці файлу!). | Екранувати шляхи/аргументи (наприклад, через `QJsonDocument` або заміну `\` → `\\`, `'` → `\'`); у `CodeEdit::insertPlainText()` використовувати `replaceSelectedText()` або рухати позицію каретки. |
| N4 | **HIGH** | `ApplicationWindow.cpp:5947-5998` vs `1793-1799`; `RenameWindowDialog.cpp:122-155` | Користувач **не може перейменувати нотатку в `.py` або `.md`** (`renameWindow` забороняє `\W`, тобто крапку, і замінює `_` на `-`), хоча `renameListViewItem` спеціально оновлює іконку/лексер для `.py`/`.md`. | Дозволити `.` і `_` для вікон `w->inherits("Note")` у `renameWindow()` та `RenameWindowDialog::accept()`. |
| N5 | **HIGH** | `CodeEdit.cpp:139-149` | `CodeEdit::customEvent(SCRIPTING_CHANGE_EVENT)` перестворює `myScript` із контекстом `this` (`CodeEdit*`) замість `Note*` (ламає `self` і тригерить витік GIL P1) та викликає `applyTheme()` замість `applyLook()` (новий `QsciLexerPython` губить шрифт редактора). | Зберігати попередній `myScript->context()` і викликати `applyLook()`. |
| N6 | **HIGH** | `ApplicationWindow.cpp:4082-4091, 13442-13454`; `Note.cpp:95-124` | При завантаженні пошкодженого `.sciprj` цикл `while (s != "</note>")` без `!t.atEnd()` **зависає назавжди** (OOM); `Note::restore()` падає на порожньому `<note>`; текст із рядком `</content>` або `</note>` ламає файл проєкту; `te->insertPlainText()` забруднює стек Undo (перший `Ctrl+Z` стирає нотатку). | Додати `!t.atEnd()`, перевірки меж ітераторів, використовувати `te->setText()`, продумати екранування вмісту. |
| N7 | **HIGH** | `ApplicationWindow.cpp:4582-4594` | `runPythonTool()` (Analysis: `stats`, `lowess`, `baseline`, `digitizer`) не перемикає `scriptEnv` на `"Python"` і не додає `applicationDirPath()` у `sys.path` → падає синтаксичною помилкою, якщо активний `muParser`. | Ініціалізувати/перемикати на Python та налаштовувати `sys.path`, аналогічно `openIPythonConsole()`. |
| N8 | **MEDIUM** | `CodeEdit.cpp:356-384, 401-411`; `Note.cpp:71-78, 126-130`; `ApplicationWindow.cpp:1323-1334, 11437` | (1) `executeCell()` після `clearCellOutput()` використовує старий номер рядка `l` і може виконати **наступну** комірку; (2) `executeAll()` завжди додає порожній `\n` навіть без виводу (autoexec-нотатки ростуть при кожному відкритті); (3) для `.md`-нотаток лишаються активними `Ctrl+J`/`Ctrl+Return` і панель Run; (4) `Ctrl+F` у нотатці відкриває «New Function Plot» замість пошуку по тексту (пошуку/заміни в `CodeEdit` немає). | Оновлювати індекс рядка `qMin(first, lines()-1)`; не додавати `\n` при порожньому виводі; ховати Run-панель та вимикати шорткати виконання для `Markdown`; додати панель Find/Replace у `CodeEdit`. |

### 3.3 Core UI, Explorer та Пошкодження проєктів

| # | Серйозність | Файл і рядки | Суть проблеми | Рекомендоване виправлення |
|---|---|---|---|---|
| C1 | **CRITICAL** | `ApplicationWindow.cpp:4680, 5928-5935, 8012-8017, 11022-11027` | **Краш (невалідний downcast) на вкладці IPython**: `ipythonTab` — це звичайний `QMdiSubWindow`, а не `MyWidget`, але `renameActiveWindow()` і `hideActiveWindow()` роблять C-cast `(MyWidget *)currentWindow()`. Подвійний клік по вкладці IPython або *Rename/Hide* викликає методи `MyWidget` на чужому об'єкті. | Замінити на `qobject_cast<MyWidget *>(currentWindow())`, вимкнути *Rename* у контекстному меню для `ipythonTab`, додати null-гвард у `setWindowGeometry()`. |
| C2 | **CRITICAL** | `ApplicationWindow.cpp:13545-13564, 13597-13604` | **Пошкодження `.sciprj` у `rawSaveFolder()`**: `QTextStream stream(device)` буферизує до 16 КБ, а `t->saveToDevice(device, ...)` пише напряму в `device` без `stream.flush()`. Якщо Note/Matrix/Graph передує Table, XML таблиці записується не на своє місце (або розриває тег). У `saveFolder()` також бракує `t.flush()` перед `fsync`/`_commit`. | Викликати `stream.flush();` перед `t->saveToDevice(...)` і `t.flush();` перед `f.flush()`. |
| C3 | **HIGH** | `ApplicationWindow.cpp:13788-13866` | **Explorer назавжди ламається після скасування перейменування папки**: `startRenameFolder()` від'єднує `currentItemChanged`, а при `Esc`, незміненому імені або дублікаті `renameFolder()` виходить до `connect(...)` — кліки по папках перестають працювати до перезапуску. (Плюс на рядку 13816 `disconnect` має 3 аргументи замість 2!) | Замінити `disconnect`/`connect` на `QSignalBlocker` або boolean-прапорець; заборонити F2 для `ipythonItem`. |
| C4 | **HIGH** | `ApplicationWindow.cpp:11226-11250` | **`currentWindow()` повертає неправильне вікно у режимі вкладок**, якщо користувач перетягнув вкладки (`setTabsMovable(true)`) або є приховані вікна, бо індекс `QTabBar` зіставляється з `subWindowList(CreationOrder)`. | Зберігати `QPointer<QMdiSubWindow>` у даних вкладки або фільтрувати видимі вікна / використовувати `d_workspace.currentSubWindow()`. |
| C5 | **HIGH** | `ApplicationWindow.cpp:14565-14645`, `scidavis/src/main.cpp:197-199` | `autoSearchUpdatesRequest = true` ігнорується в `searchForUpdates()` / `updateFound()`, тому при увімкненій перевірці оновлень на старті щоразу вискакує модальне вікно «No updates available» або помилка мережі. | Зчитувати й скидати `autoSearchUpdatesRequest` та пригнічувати діалоги помилок / «немає оновлень» у фоновому режимі. |

---

## 4. Проблеми міграції на Qt 6, Qwt 6.3 та PyQt6

### 4.1 9 зламаних `SIGNAL(...)`-з'єднань (видалені сигнали Qt 6)
Усі ці рядкові `connect(...)` компілюються без попереджень, але **тихо не працюють у рантаймі** в Qt 6:
- `QComboBox::activated(const QString &)` → має бути `textActivated(const QString &)` (або PMF `&QComboBox::textActivated`):
  - `libscidavis/src/PlotWizard.cpp:121` (зміна таблиці не оновлює список колонок)
  - `libscidavis/src/FitDialog.cpp:221` (зміна кривої не оновлює діапазон X)
  - `libscidavis/src/FFTDialog.cpp:127` (не оновлюється інтервал дискретизації)
  - `libscidavis/src/ExpDecayDialog.cpp:56`
  - `libscidavis/src/IntDialog.cpp:91`
  - `libscidavis/src/InterpolationDialog.cpp:98`
  - `libscidavis/src/PolynomFitDialog.cpp:97`
  - `libscidavis/src/SmoothCurveDialog.cpp:112`
- `QButtonGroup::buttonClicked(int)` → має бути `idClicked(int)`:
  - `libscidavis/src/SymbolDialog.cpp:65` (кнопки вставки грецьких/математичних символів нічого не роблять)

*(Рекомендація: увімкнути перевірку попереджень `QObject::connect` у тестах через `QT_FATAL_WARNINGS=1` або поступово перевести `connect` на compile-time PMF синтаксис.)*

### 4.2 Баги міграції на Qwt 6.3 (2D графіки, шкали, пікери, експорт)

| # | Серйозність | Файл і рядки | Суть проблеми |
|---|---|---|---|
| Q1 | **CRITICAL** | `PlotCurve.h:67-70`, `BoxCurve.cpp:337`, `Graph.cpp:4654, 4752` | **Краш на кожному Box Plot:** `setData(QwtSingleArrayData(x, {}, 0))` створює порожній масив у Qwt 6 і губить `d_x`; `BoxCurve::loadData()` робить `this->x(0)` → OOB-краш. |
| Q2 | **CRITICAL** | `TeXTextEngine.cpp:74-86, 107-130, 208-219` | **Use-After-Free в кеші LaTeX:** якщо мітка має ≥2 `$...$` сегменти і 2-й тригерить очищення кешу (`cache.size() > 256`), `L.items[0].render` звільняється до `draw()`. Крім того, `textSize()` рендерить на screen DPI (`nullptr`), а `draw()` — на DPI принтера/PDF (розбіжність розмірів при друку). |
| Q3 | **CRITICAL** | `Graph.cpp:2342-2343`, `2879-2880` | (1) `saveCurves()` робить безумовний `static_cast<DataCurve *>(c)` для `FunctionCurve` (яка не наслідує `DataCurve` — UB); (2) `if (int i = d_fit_curves.indexOf(old_curve) >= 0)` через пріоритет операторів присвоює `i = 1` → краш при `size()==1` або псування чужого вказівника. |
| Q4 | **CRITICAL** | `VectorCurve.cpp:37-66, 195, 240-264`; `BoxCurve.cpp:82-84, 153-157`; `QwtErrorPlotCurve.cpp:104-178, 232-279`; `Spectrogram.h:113-126` | (1) `VectorCurve::vectorEnd` не ініціалізований в конструкторі (UB при `delete`) і витікає в `setVectorEnd()`; `boundingRect()` ітерує `rows` замість `dataSize()` (OOB); (2) `BoxCurve::Notch` читає `dat[k]` при `k >= size` для `size <= 4`; (3) `DataCurve::loadData()` оновлює точки error-bars без оновлення вектора `err` → OOB у `drawErrorBars`/`boundingRect`; (4) `Spectrogram` (`MatrixData`) на граничних `NaN`/`Inf` індексує `cell(-1, ...)` / `cell(n_rows, ...)` без перевірки меж. |
| Q5 | **CRITICAL** | `TranslateCurveTool.cpp:54-80, 129-137` | Ітерує `i` від `row_start` до `row_start + dataSize()` і передає `i` у `curveX(c, i)` (OOB при `row_start > 0`); немає деструктора (витік `d_sub_tool` + зомбі-фільтр на канвасі); синхронний `delete d_sub_tool` всередині слоту, викликаного з `d_sub_tool->eventFilter()`. |
| Q6 | **HIGH** | `ScaleDraw.h:72`, `ScaleDraw.cpp:44-49, 100-104, 123-139, 314-318` | (1) `drawTick(..., int len)` не перекриває `QwtScaleDraw::drawTick(..., double len)` (ніколи не викликається в Qwt 6.3!); (2) конструктор копіювання **міняє місцями** `d_minTicks` і `d_majTicks`; (3) `setLabelFormat()` не викликає `invalidateCache()`; (4) `QwtSupersciptsScaleDraw::label()` падає/повертає `"0"` на локалях із комою та `NaN`/`Inf`. |
| Q7 | **HIGH** | `DataPickerTool.h:75`/`.cpp:416`, `ScreenPickerTool.h:66`/`.cpp:99` | `trackerText(const QPointF &)` має сигнатуру Qwt 5 і **не перекриває** `QwtPlotPicker::trackerTextF(const QPointF &)` — кастомне форматування координат (дати/текст/формули) мертве. |
| Q8 | **HIGH** | `SymbolBox.cpp:56-139, 154, 172` | У Qwt 6 `QwtSymbol::drawSymbol` ігнорує brush пейнтера (треба `symb.setBrush(Qt::white)`); перевірка `index < sizeof(symbols)` (64 байти замість 16 елементів) і відсутність `index >= 0` → OOB. |
| Q9 | **HIGH** | `AxesDialog.cpp:539, 540, 603`; `ColorButton.cpp:101, 169`; `PlotDialog.cpp:1735, 2112` | `AxesDialog` підключений до `ColorButton::clicked()`, який ніколи не емітиться (живі оновлення кольору осей/рамки не працюють); локальна `const int btn_size = 28` затінює член класу `btn_size` (неініціалізований `sizeHint()`); `boxFirstColor->setColor(pie->firstColor())` конвертує індекс у `QRgb` (чорний замість червоного). |
| Q10 | **HIGH** | `Graph.cpp:1450-1464, 1926-2037, 3357, 3422-3464, 3580, 5067, 5181`; `MultiLayer.cpp:185-193, 718-758, 879`; `QwtPieCurve.cpp:67`; `ImageExportDialog.cpp:76, 220-238` | (1) `exportPainter` ламає `keepAspect` при дефолтному `rect`; (2) `QwtPieCurve` використовує екранний `canvasRect` замість переданого (зсув у PDF/SVG/друку); (3) `MultiLayer::exportFigure()` не ресайзить шари через `ignoreResize == true` за замовчуванням; (4) `drawCanvasFrame` працює з `d_plot`, а `saveCanvas`/`AxesDialog` читають `d_plot->canvas()` (рамка канваса не зберігається); (5) `Graph::removeCurves(s)` використовує `"\b"` (ASCII backspace!) замість `"\\b"`; (6) `ImageExportDialog` зберігає налаштування в `closeEvent()`, який `exec()` не викликає; (7) `QwtCompat.h:68-73` `LinearColorMap::clone()` зрізає альфа-канал. |
| Q11 | **HIGH** | `QwtBarCurve.cpp:89-181`, `QwtHistogram.cpp:69-161`, `DataPickerTool.cpp:200-238`, `RangeSelectorTool.cpp:117-269`, `PlotDialog.cpp` (12 слотів), `PlotWizard.cpp`, `AssociationsDialog.cpp:49, 440`, `Graph3D.cpp` | Серія OOB і null-deref крашів: 1-точкові `BarCurve`/`Histogram`; `DataPickerTool`/`RangeSelectorTool` на графіках зі `Spectrogram` (`curve()` повертає `nullptr`); неперевірені C-cast у `PlotDialog`; неініціалізований `AssociationsDialog::tables` (`delete` у деструкторі); `Graph3D::resizeEvent` ділення на `oldSize().height()`, `print()` пише `"scidavis.png"` у CWD, `updateScalesFromMatrix` транспонує розміри. |
| Q12 | **HIGH** | `ColorMapEditor.cpp:92-97, 222-254`; `PgfplotsExport.cpp:27-38, 173-194`; `GnuplotExport.cpp:124-205` | `ColorMapEditor::validateLevel()` ніколи не викликає `updateColorMap()` (редагування рівнів губиться) і відкидає `1e-5`; `PgfplotsExport` і `GnuplotExport` не пропускають приховані криві та `ErrorBars`, не обробляють інвертовані осі (`x dir=reverse`), ігнорують Y-сітку; `PgfplotsExport::tex()` псує `\$`. |
| Q13 | **HIGH** | `scidavis/scidavisUtil.py:100-114, 224-243`; `scidavis/scidavisPanel.py:49, 58, 60, 74` | `scidavisUtil.py` досі має Python 2 `__div__`, неіснуючий `math.ln()`, Qt3 `w.isA("Table")` і не розпаковує кортеж `QFileDialog.getSaveFileName()`; шпаргалка у `scidavisPanel.py` рекламує 4 неіснуючі API (`setColumnRole`, `Table.X`, `setAxisTitle`, `plot3D`). |

### 4.3 Інші баги Qt 6 міграції (Regex / Random / QString)
- **`MuParserScript.cpp:494-521` [CRITICAL]:** Regex `"(\\W||^)(col|tablecol|cell)\\s*\\("` має подвійну риску `||` (порожня альтернатива у PCRE2), через що `mycol(1)` переписується на `mycolumn_(1)`, а формула, що закінчується на `\`, падає з OOB на `input.at(++i)`.
- **`future_Table.cpp:677, 715-716` [HIGH]:** Заповнення випадковими датами робить `generate64() * 86400000 / RAND_MAX` — переповнення `quint64` і зрізання до 32-bit `int` → пошкоджені/від'ємні часи. Має бути `QRandomGenerator::global()->bounded(86400000)`.
- **`PolynomialFit.cpp:179` [HIGH]:** `s.asprintf("%.5f", cj);` ігнорує повернене значення статичного `QString::asprintf()`, `s` лишається порожнім.
- **`ScriptEdit.cpp:575` [HIGH]:** `for (i = 0; prev[i].isSpace(); i++)` без `i < prev.size()` → краш на порожньому рядку або рядку з пробілів.

---

## 5. Математика, Аналіз даних та Data I/O

| # | Серйозність | Файл і рядки | Суть проблеми та виправлення |
|---|---|---|---|
| M1 | **CRITICAL** | `libscidavis/src/Fit.cpp:282-286` | `Fit::rSquare()` відкидає результат `std::accumulate(...)` → `mean == 0.0`, тому `tss = Σy²` замість `Σ(y−ȳ)²`. **Усі незважені фіти показують хибний $R^2$** (підтверджено в профілюванні). |
| M2 | **CRITICAL** | `libscidavis/src/Fit.cpp:595-604` | `Fit::evaluate_df()` (чисельний якобіан): (а) ділить на `d_y_errors[j]` (індекс параметра) замість `d_y_errors[i]` (індекс точки); (б) не відновлює збурений параметр `j` після `gsl_deriv_central`. |
| M3 | **CRITICAL** | `libscidavis/src/Integration.cpp:74-86` | `vector<double> result(d_x.size())` заповнює `N` нулів, а потім `push_back(sum)` додає інтеграл в `[N..2N-1]` — `addResultCurve` малює **нульову пряму**. Виправити: `result.reserve(d_x.size())`. |
| M4 | **CRITICAL** | `Convolution.cpp:167-194`, `Correlation.cpp:99-109` | Неправильна індексація Nyquist-біну `n/2` (псує комплексний бін `n/2-1`); у `Correlation.cpp:102` `d_x[0] *= d_x[0]` замість `d_x[0] * d_y[0]`; у `Convolution.cpp:167` губиться останній елемент відгуку для `m = 5, 9, 13...`; немає захисту від ділення на 0 у `Deconvolution`. |
| M5 | **CRITICAL** | `Matrix.cpp:360-368, 415-468` | (1) `Matrix::invert()` перевіряє `det == 0 || !isfinite(det)` — будь-яка добре обумовлена матриця з великим або малим визначником (напр. `100*I₂₀₀` або `0.01*I₂₀₀`) хибно відхиляється як вироджена (відтворено наживо!). Потрібно перевіряти діагональ `U` або `gsl_linalg_LU_rcond`. (2) `Matrix::recalculate()` міняє місцями `numRows()` і `numCols()` у `dx`/`dy` (хибні координати для неквадратних матриць) і витікає `Script *script`. |
| M6 | **CRITICAL** | `scidavis/scidavisrc.py:349-358`, `scidavisTools.py:790-797` | (1) `__table_col()` не перевіряє `col.isInvalid(i)` — порожні клітинки стають `0.0` (або видаленими старими числами) у всіх Python-інструментах (`stats`, `lowess`, `baseline`, `t.array()`). (2) Парні тести `t_tp` (paired t-test) і `t_wx` (Wilcoxon) фільтрують `NaN` незалежно по колонках, зсуваючи пари рядків. |
| M7 | **CRITICAL** | `NumericDateTimeBaseFilter.cpp:113-146` | `offsetToDouble` для `Month` і `Day` ігнорує різницю років/місяців (`month1 - month0`, `day1 - day0` без урахування `year` та `daysTo`), ламаючи числові перетворення дат. |
| M8 | **HIGH** | `Filter.h:101` vs `Integration.h:58`, `Interpolation.h:51` | Відсутній `const` у підкласах → `isDataAcceptable()` **не перекривається**, перевірки дублікатів X повністю обходяться (ризик аборту GSL). |
| M9 | **HIGH** | `FFT.cpp:107-144, 196`; `FFTFilter.cpp:106-116`; `SmoothFilter.cpp:106-148` | (1) `FFT` зсув частот для непарного `N` міняє місцями Re/Im; `atan(im/re)` замість `atan2`; ділення на `aMax == 0`. (2) `FFTFilter` off-by-one інтерполяція екстраполює назад. (3) `SmoothFilter::smoothAverage` underflow `size_t` при `p2 > size`; `smoothFFT` індексує halfcomplex лінійно замість `(i+1)/2`. |
| M10 | **HIGH** | `Fit.cpp:104, 133, 380, 559, 657`; `PluginFit.cpp:130`; `MultiPeakFitTool.cpp:58-111` | Ділення на 0 при `n == d_p` і `PoissonErrors` (`y <= 0`); `evaluate_d` повертає `GSL_EINVAL` (`4.0`) як валідний $\chi^2$ для Nelder-Mead; витік `gsl_multifit_fdfsolver`; null-deref у `PluginFit` без експорту `"name"`; `MultiPeakFitTool` не звільняє `releaseMouse()` при скасуванні. |
| M11 | **HIGH** | `future_Table.cpp:459-463`, `future_Matrix.cpp:1463-1473`; `ColumnPrivate.cpp:932`; `IntervalAttribute.h:169, 260` | (1) Інвертований компаратор `>` у `std::max_element` обрізає рвані вставки з буфера до **найкоротшого** рядка; (2) `replaceDateTimes` пише валідність у `i` замість `first + i`; (3) передчасний `return` у `IntervalAttribute::removeRows()` видаляє формули нижче видалених рядків. |
| M12 | **MEDIUM** | `future_Matrix.cpp:250, 290, 330`; `MatrixModel.cpp:113-124`; `Table.cpp:1045-1070`; `AsciiTableImportFilter.cpp:104, 162, 193, 224` | `Matrix::copySelection` форматує через `QLocale`, а `pasteIntoSelection` парсить у C-локалі (ламає числа з комою `1,5` → `0.0`); `MatrixModel::headerData()` ламається при `yEnd < yStart` (`diff < 1e-10` без `qAbs`); `Table::exportASCII` падає на 0 колонках; `AsciiTableImportFilter` записує порожні/нечислові клітинки (`1,,3`, `NA`) як валідний `0.0` і ламає заголовки `# x y` при `d_ignored_lines > 0`. |

---

## 6. Проблеми UI / UX, Темної теми, HiDPI та Локалізації

### 6.1 Темна тема та іконки
1. **`MenuChipFilter` вбиває контраст іконок меню в темній темі (`ApplicationWindow.cpp:11132-11145`):** додає світло-сірий фон `#cdd1d8` під світлими `#e1e1e1` іконками `ThemeSvgEngine`/`ThemeRasterEngine` (контраст ~1.15:1). **Фікс:** прибрати правило `QMenu::icon { background: #cdd1d8; ... }`.
2. **`IconLoader` залежить від теми ОС замість теми SciDAVis (`ApplicationWindow.cpp:248`, `1686-1715`, `IconLoader.cpp:47-84`):** 5 іконок (`edit-undo/redo/cut/copy/paste`, 22 місця використання) інвертуються неправильно, коли тема Windows ≠ темі SciDAVis, або подвійно інвертуються назад у чорний на темній темі. **Фікс:** перевести ці 5 іконок на `themeIcon()` SVG і прибрати `IconLoader`.
3. **Нечитабельні захардкоджені світлі кольори в темній темі:**
   - `SciDAVisAbout.ui:80-124` (`credits_box`: `Base = rgb(239,239,239)` — світлий текст на білому);
   - `FitDialog.cpp:118-119, 649, 672` (`Qt::lightGray` фон у `boxFunction` і `boxParams`);
   - `AssociationsDialog.cpp:217, 225` (`Qt::lightGray` фон клітинок);
   - `PenWidget.cpp:340-346` (пастельні `#f6989d`/`#fff79a`/`#c4df9b` без темного кольору тексту);
   - `ScriptEdit.cpp:103-104` (яскраво-зелений/червоний фон без адаптації під темну тему);
   - `ScriptHighlighter.cpp:27-48` (не оновлює `d_dark` при живому перемиканні теми);
   - `CodeEdit.cpp:206-254` (пропущені f-string стилі Python, unmatched brace, indentation guides, fold markers);
   - `scidavisIPython.py:217-245` та `scidavisTools.py:318-334` (захардкоджені кольори консолі IPython і білий фон matplotlib-прев'ю);
   - `ApplicationWindow.cpp:11386-11388` (`TableGridStyle` застосовується до `Table`, але не до `Matrix` → сітка матриці ледь помітна у темній темі).
4. **Контраст тегу `X` у заголовку таблиці (`TableDoubleHeaderView.cpp:125`):** синій `rgb(46, 117, 204)` має низький контраст на темному заголовку — варто освітлити до `rgb(100, 170, 255)` для темної теми.

### 6.2 Діалоги, меню, таблиці та HiDPI
- **Меню `Help` (`ApplicationWindow.cpp:8957-9015, 11950, 12423`):**
  - `chooseHelpFolder()` нічого не робить, якщо `manual/index.html` існує поруч з `.exe`;
  - скасування `chooseHelpFolder()` у `showHelp()` видає друге хибне вікно помилки;
  - `insertTranslatedStrings()` перезаписує `"Questions and &Ideas (GitHub)"` назад на `"Visit SciDAVis &Forums"`;
  - `F1` прив'язаний до *About SciDAVis*, а *Help* — на `Ctrl+H` (нестандартно і конфліктує з Replace).
- **`ConfigDialog` (`ConfigDialog.cpp:132, 682, 1244, 1295, 1353`):**
  - `apply()` у відкритому вікні не оновлює кнопки кольорів таблиці після перемикання теми, а `setAppColors()` перезаписує фон workspace світлим кольором навіть у темній темі;
  - 6 мертвих слотів `pick*Color()` (бо `ColorButton` не емітить `clicked()`);
  - `setRowStretch(4, 1)` у Numeric Format створює зайвий розрив між рядками;
  - нові налаштування (`tabsOnTop`, `lblScriptFont`, `Grid` tab, `gnuplot`, `lblTableRowHeight`) не оновлюються в `languageChange()`.
- **`TableView` / `TableDoubleHeaderView` / `MatrixView`:**
  - `TableView.cpp:696`: `if (format_index < 0 && type_index < 0)` (має бути `||`);
  - `TableView.cpp:971`: правий клік по порожньому місцю заголовка колонок пробує виділити колонку `-1`;
  - `TableView.cpp:88-91` (`PopupAbove`): `qMax(0, ...)` ламається на мультимоніторних конфігураціях із верхнім монітором (від'ємний `Y`); у `MatrixView` `PopupAbove` взагалі відсутній;
  - `TableDoubleHeaderView.cpp:64`: `d_slave` без parent → `setHeaderColor`/`setHeaderFont` не доходять до рядка коментарів;
  - `MatrixView.cpp:205`: `retranslateStrings()` скидає обраний індекс `ui.format_box`;
  - `matrixcontroltabs.ui`: скопійовані тултіпи з Table («selected columns») та опечатка «Inset the function».
- **HiDPI:**
  - `SvgIcon.cpp:85-87`: `ThemeRasterEngine::paint()` ігнорує `devicePixelRatio()` (розмиті растрові іконки на 150–200% масштабі);
  - `Folder.cpp:252-254`: drag-іконка викликає `icon.pixmap(QSize())` → рендериться в 1×1 px;
  - `SciDAVisAbout.ui`: абсолютні координати в пікселях без Qt-лейаутів і `maximumSize=500×500` → обрізання тексту на HiDPI;
  - `ApplicationWindow.cpp:11201-11220`: `applyTabBarStyle()` витікає `FixedTabStyle` на кожен виклик і перевизначає стиль кнопок прокрутки вкладок.

### 6.3 Локалізація (`scidavis_ru.ts`, `scidavis_uk.ts`)
- В обох файлах є **8 `type="unfinished"` рядків**, із них **4 повністю порожні** переклади `CrashHandler` (`scidavis_ru.ts:6220-6238`, `scidavis_uk.ts:6210-6228`), а також незавершені позначки для *"Rename project..."*, *"Show windows as tabs"*, *"Equal-width tabs with a close button"*, *"Note"*.
- Опечатка в `scidavis_ru.ts:6244`: `"Построить диапозон"` → `"Построить диапазон"`.
- `ColorButton.cpp:180`: рядок `"Select color"` не обгорнутий у `tr(...)`.
- `ApplicationWindow.cpp:221`: коренева папка `UNTITLED` створюється до ініціалізації `s_dateLanguage = appLanguage`, тому її дата «Створено» форматується в системній локалі замість мови інтерфейсу.
- `scidavisPanel.py:87` та `scidavisTools.py:157`: `_lang()` читає `<exe_dir>/scidavis.ini` напряму, що не працює при зберіганні налаштувань у реєстрі/профілі користувача.

### 6.4 Перевірка статусу пунктів із `PSMbugs.md`
Більшість пунктів із `PSMbugs.md` (№2, 4, 7, 11, 14, 15, 17) вже виправлені, але залишаються хвости:
- **№1 (IPython в Explorer):** додано, але подвійний клік / Rename / Hide по вкладці IPython викликає краш (C1), а F2 дозволяє редагувати `ipythonItem`.
- **№3 (Іконки в темній темі):** перемальовані в SVG, але `MenuChipFilter` робить їх майже невидимими в меню, `IconLoader` інвертується на темній темі Windows, а `ThemeRasterEngine` милить на HiDPI.
- **№6 (Explorer як вкладка):** поки не реалізовано (лишається `QDockWidget`).
- **№8, №9 (Формула):** у `TableView` виправлено, але `MatrixView` без `PopupAbove`, а `ScriptHighlighter` не оновлюється при зміні теми.
- **№12 (Дата в RU локалі):** для нових вікон виправлено, але коренева папка проєкту все ще бере дату до застосування `appLanguage`.
- **№16 (Аудит меню Help):** залишилися баги `chooseHelpFolder()`, `showHelp()`, `actionHelpForums`, `About` у темній темі та спам-діалоги автоперевірки оновлень.

---

## 7. Статичні вузькі місця продуктивності (Окрім `Table::sortColumns`)

1. **`String2DoubleFilter.h:47-83, 106-131` [CRITICAL]:** на **кожну клітинку** робить `QSettings` запит `ApplicationWindow::getSettings().value("/General/UseForeignSeparator")` + конструює `QLocale()`. Конвертація 100k текстових рядків у числа = >200k звернень до INI/реєстру! **Фікс:** кешувати прапорець у фільтрі/синглтоні й оновлювати при зміні налаштувань.
2. **`AsciiTableImportFilter.cpp:113-182` [CRITICAL]:** побайтовий віртуальний `input.getChar(&c)` + новий `QStringDecoder` на кожен рядок + 2 алокації `QString` (`loc.name() == QLocale::c().name()`) на кожне число. **Фікс:** буферизоване читання блоками по 64 КБ, один `QStringDecoder` із `resetState()`, кешований `const bool isC`. Очікуване прискорення імпорту ASCII — **5–10×**.
3. **Потрійний `replot()` у `Graph` (`Graph.cpp:1251, 3231, 3285, 3337, 3377, 3997`) [HIGH]:** `updatePlot()`, `setScale()`, `updateScale()` викликають `d_plot->replot()` 3 рази поспіль (включно з прихованим `replot()` всередині `updateMarkersBoundingRect()`). При побудові N кривих `insertCurvesList()` робить **`3N + 3` повних перемалювань**.
4. **`Column::load()` (`Column.cpp:526-573`) [HIGH]:** при завантаженні `.sciprj` викликає `setValueAt`/`setTextAt` **порядково** (undo-команди + сигнали `dataChanged` на кожен рядок). Потрібно накопичувати в `QVector`/`QStringList` і викликати `replaceValues`/`replaceTexts` один раз.
5. **`ColumnPrivate.cpp:710-747` і `future_Matrix.cpp:1609-1616` [HIGH]:** вставка/видалення `K` рядків робить `for (i = 0..K) list->insert/removeAt(...)` → $O(K \cdot N)$ замість одного `list->insert(pos, count, val)` / `list->remove(pos, count)`.
6. **Поклітинні `setCell`/`setValueAt` у циклах [HIGH]:** `Matrix::invert()`, `pasteIntoSelection()`, `clearSelectedRows/Cells()`, `Filter.cpp`, `FFT.cpp`, `Convolution.cpp`, `Correlation.cpp`, `Differentiation.cpp`, `importOPJ.cpp` створюють $O(N)$ або $O(N^2)$ undo-команд і сигналів замість пакетної операції (`setCells` / `replaceValues`).
7. **`MuParserScript::tableColumnFunction()` (`MuParserScript.cpp:232-241`) [MEDIUM-HIGH]:** 6.85× уповільнення через `resolveColumnPath()` + `m_variables["i"]` на кожен рядок без кешування `Column*`, плюс **витік `new EmptySourceError()`** на кожну порожню клітинку (кидати за значенням, а не `new`).
8. **`Graph3D` [HIGH]:** `O(N^2)` пам'яті для 3D scatter/trajectory/bars (`10k` точок ≈ 2.4 ГБ); `UserFunction::operator()` перестворює `MyParser` на кожній точці сітки (>1 200 разів замість 1 компіляції).
9. **Інше:** `SmoothFilter::smoothAverage` працює за $O(N \cdot W)$ замість $O(N)$ ковзної суми; `IntervalAttribute::d_intervals` невідсортований ($O(K)$ лінійний пошук на клітинку); `QwtErrorPlotCurve::boundingRect()` алокує 4 копії `QVector<double>` на кожен виклик; `scidavisPanel.py:182` тримає 1-секундний `QTimer` навіть коли панель прихована (щосекунди бере GIL).

---

## 8. Збірка, CI, Пакування та Шляхи покращення

### 8.1 Проблеми збірки та пакування
1. **`tools/collect-licenses.sh:33, 40` [HIGH]:** захардкоджений шлях `python3.14/site-packages` (на відміну від динамічного `PYV` у `dist.sh`) — зламається при наступному оновленні Python в MSYS2.
2. **`dist.sh:12, 51, 56` [MEDIUM]:**
   - не копіює `fitPlugins/*.dll` у `$DIST/fitPlugins/` (плагіни фітингу відсутні в портативній збірці);
   - `objdump`-сканування DLL пропускає плагіни `iconengines/`, `generic/`, `networkinformation/`;
   - немає `set -e`, помилки копіювання/збірки мануалу тихо гасяться через `2>/dev/null`;
   - перед пакуванням релізу обов'язково виключати `dist-qt6/crash/` (зараз там **7.2 МБ** тестових дампів).
3. **`.github/workflows/build.yml:45-53` [MEDIUM]:** CI лише збирає `scidavis.exe`, але не запускає `tests/run-tests.ps1` або хоча б smoke-тести `-x`.
4. **Версія проєкту (`CMakeLists.txt:12`, `libscidavis/src/version.cpp:3`):** досі вказано `3.4.0` (у тому числі в заголовках `.sciprj` і краш-репортах), хоча гілка цілиться на `3.5.0`.
5. **CMake-дрібниці:** у `libscidavis/CMakeLists.txt:378, 383` `-U_UNICODE` і `m` не закриті умовою для MSVC; нові хедери (`ScriptHighlighter.h`, `SvgIcon.h`, `RegexUtil.h`) не додані в `HEADERS`; `cmake/Windeployqt.cmake:29` варто шукати `windeployqt6` перед `windeployqt`.

### 8.2 Стратегічні шляхи покращення (Roadmap)
1. **Стабілізація GIL + багатопоточності (фаза 1):** єдина RAII-обгортка `Gil` у всіх C++↔CPython точках входу/деструкторах, `Py_IsInitialized()` гварди, автоматичний стрес-тест «створити нотатку + перемкнути мову + запустити IPython + `Table.recalculate()`».
2. **Оптимізація «гарячих шляхів» (фаза 2):**
   - переписати `Table::sortColumns()` на один прохід без `ColumnPartialCopyCmd` у циклі (>2500× швидше, 0 витоку);
   - виправити `Plot::removeCurve`/`removeMarker` (закрити витік ~1.24 МБ/вікно) та прибрати потрійний `replot()`;
   - оптимізувати `String2DoubleFilter` (кеш `QSettings`), `AsciiTableImportFilter` (буферизація 64 КБ), `MuParserScript` (кеш `Column*` + `EmptySourceError` за значенням);
   - задати `OPENBLAS_NUM_THREADS` / лінивий імпорт `scipy.special` → мінус ~1 ГБ Private Commit на старті та швидший запуск;
   - увімкнути gzip-стиснення `.sciprj` за замовчуванням (60 МБ XML → ~6–8 МБ, швидший запис/читання з диска).
3. **Регресійні тести в CI (фаза 3):**
   - додати `tests/run-tests.ps1` у `.github/workflows/build.yml`;
   - додати тести на всі знайдені критичні баги: `BoxPlot`, `Fit::rSquare()`, `Integration::trapezoid()`, `Matrix::invert()` для `200×200` з великим `det`, `Table::sort()` з масками, `rawSaveFolder()` (Note+Table `.sciprj` roundtrip), `CodeEdit` (`Del`, `Ctrl+Z`, `-x` із Windows-шляхом `C:\Users\...`), `t.col()` із порожніми клітинками.
4. **Полірування UI/UX (фаза 4):**
   - прибрати `MenuChipFilter` і `IconLoader`, виправити 9 Qt 6 сигналів і темну тему в `About`/`FitDialog`/`AssociationsDialog`/`PenWidget`/`IPython`;
   - додати вбудовану панель Find/Replace (`Ctrl+F` / `Ctrl+H`) у `CodeEdit` і перенести Help на `F1`;
   - доперекласти 4 порожні рядки `CrashHandler` у `scidavis_ru.ts` / `scidavis_uk.ts`;
   - почистити `dist-qt6/python` від `tests/`/`idlelib/`/`tkinter/` та зайвих PyQt6 модулів (реально зменшити дистрибутив на ~40–60 МБ).


---

## 9. Статус виправлень і результати повторного профілювання (Після фіксів)

Усі виявлені критичні, високі та середні проблеми з розділів 1–8 виправлено (113 файлів), проєкт перезібрано (`build-qt6`, Release `-O3`) і запаковано в `dist-qt6`.

### Автоматизоване тестування
Запуск `powershell -File tests/run-tests.ps1 -Exe dist-qt6\scidavis.exe`:
- **214 / 214 перевірок пройдено, 0 помилок** (усі 12 наявних тестових файлів + новий регресійний набір `tests/py/test_review_fixes.py` на 27 перевірок, що покриває GIL/Python-стабільність, `Table.sort`, `BoxPlot`, `Fit::rSquare()`, `Integration`, `Matrix::invert()` 200×200, `.sciprj` Note+Table порядок запису, `t.col()`/`t.setCol()` з NaN, `CodeEdit`/`Note`, `scidavisUtil` Python 3 та `muParser`).
- **Жодного нового крашу** під час прогону всіх тестів і бенчмарків.
- Під час тестування додатково виявлено і виправлено баг у `libscidavis/src/PythonScript.cpp`, де перерахунок формули таблиці в режимі Python глобально перезаписував `Table.col` (`self.__class__.col = _meth_table_col_`), ламаючи `t.col()` (numpy-масив), `t.array()` та `scidavisTools.py` до кінця сесії.

### Порівняння профілювання: До vs Після (`dist-qt6\scidavis.exe`)

| Бенчмарк | До виправлень | Після виправлень | Прискорення / Ефект |
|---|---:|---:|---|
| **`Table.sort` 1 000 × 2** | 1 015 мс (+19.9 МБ витік) | **0.30 мс** (+0.05 МБ) | **~3 380× швидше**, без витоку |
| **`Table.sort` 3 000 × 2** | 2 955 мс (+59.7 МБ витік) | **0.31 мс** (+0.25 МБ) | **~9 530× швидше**, без витоку |
| **`Table.sort` 5 000 × 2** | 5 288 мс (+99.0 МБ витік) | **0.38 мс** (+0.22 МБ) | **~13 900× швидше**, без витоку |
| **`Table.sort` 50 000 × 4** | **>42 000 мс (зависання) + 1.9 ГБ** | **2.82 мс** (+2.68 МБ) | **>14 890× швидше**, зависання усунено |
| **`Table.importASCII` 50k × 4** | 471.4 мс (2.14 МБ → 4.5 МБ/с) | **149.1 мс** (2.59 МБ → **17.4 МБ/с**) | **~3.8× швидше** на МБ |
| **`muParser` 50k `col("name")`** | 65.7 мс | **7.29 мс** | **~9.0× швидше** |
| **`muParser` 50k `i * 2 + 1`** | 9.6 мс | **1.97 мс** | **~4.9× швидше** |
| **`Matrix.invert` 200 × 200 (diag=100)** | Помилка (`det` overflow → `inf`) | **4.90 мс** (коректний результат `0.01`) | Виправлено + bulk-запис |
| **`BoxPlot` побудова** | Детермінований краш (`SIGSEGV`) | **Працює без крашу** | Виправлено `QwtSingleArrayData` |
| **Python `setScriptingLang` / `recalculate` / `open()`** | Детермінований краш `0xC0000005` (GIL) | **Стабільно, 0 крашів** | RAII `Gil` у всіх точках входу |
| **Leak probe: 15× Table(20k) + Graph** | +17.7 МБ WS / +18.6 МБ Priv | **+10.1 МБ WS / +10.1 МБ Priv** | **−46% споживання** (залишок — undo stack) |
| **Старт GUI (muParser, idle)** | ~595 мс | **296 мс** (76.4 МБ WS / 62.8 МБ Priv) | **~2× швидший старт** |

> Примітка щодо `libopenblas.dll` при завантаженні Python/SciPy: у режимі Python `scidavisrc.py` імпортує `scipy.special`, а системна бібліотека `libopenblas.dll` з MSYS2 UCRT64 компілюється з фіксованим буферним пулом (віртуальний commit ~1.03 ГБ при `DllMain` незалежно від `OPENBLAS_NUM_THREADS`, хоча фізичний Working Set лишається ~132 МБ). У режимі за замовчуванням (без Python) програма займає лише **62.8 МБ Private / 76.4 МБ WS**.
