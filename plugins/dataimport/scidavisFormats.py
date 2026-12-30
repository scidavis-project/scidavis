"""Scientific format readers for the SciDAVis dataimport plugin:
  - MATLAB (.mat v4/v5/v6/v7 via scipy.io and v7.3 via h5py)
  - NetCDF (.nc/.cdf NetCDF-3 Classic/64-bit via scipy.io and NetCDF-4 via h5py)
  - NASA FITS 4.0 (.fits/.fit/.fts, including gzip-compressed, Primary/IMAGE, BINTABLE, ASCII TABLE)
  - JSON / NDJSON (.json/.ndjson/.jsonl: records, columnar dicts, 2D grids, 1D arrays)
"""
import gzip
import json
import math
import os
import posixpath
import re
import warnings

import numpy as np

import scidavisPlugins as sp
from scidavisTables import Column

T = sp.translator(__file__)


def _apply_cf_attrs(values, attrs):
    """Apply NetCDF CF attributes (_FillValue, missing_value, scale_factor, add_offset)."""
    a = np.asarray(values)
    if a.dtype.kind not in "biuf":
        return a
    fill_vals = []
    for key in ("_FillValue", "missing_value"):
        if key in attrs:
            v = attrs[key]
            arr = np.atleast_1d(np.asarray(v))
            for item in arr.ravel():
                fill_vals.append(item)
    scale = attrs.get("scale_factor")
    offset = attrs.get("add_offset")
    has_scale = scale is not None and float(np.asarray(scale).ravel()[0]) != 1.0
    has_offset = offset is not None and float(np.asarray(offset).ravel()[0]) != 0.0
    if not fill_vals and not has_scale and not has_offset:
        return a
    out = a.astype(float, copy=True)
    for fv in fill_vals:
        try:
            fval = float(fv)
            if not math.isnan(fval):
                out[a == fv] = math.nan
        except (TypeError, ValueError):
            pass
    if has_scale:
        out *= float(np.asarray(scale).ravel()[0])
    if has_offset:
        out += float(np.asarray(offset).ravel()[0])
    return out


def _unit_from_attrs(attrs):
    if not attrs:
        return ""
    for key in ("units", "unit", "Units", "Unit"):
        if key in attrs:
            u = attrs[key]
            if isinstance(u, np.ndarray) and u.size == 1:
                u = u.item()
            return u.decode("utf-8", "replace").strip() if isinstance(u, (bytes, bytearray)) else str(u).strip()
    return ""


def _decode_char_array(a):
    """Decode NetCDF-3 1D/2D |S1 character arrays into UTF-8 strings."""
    if a.dtype == np.dtype("|S1"):
        if a.ndim == 2:
            return np.array([b"".join(row).decode("utf-8", "replace").rstrip("\x00 ") for row in a])
        if a.ndim == 1:
            return np.array([b"".join(a).decode("utf-8", "replace").rstrip("\x00 ")])
    return a


class _WrappedArray:
    """Thin wrapper giving an in-memory ndarray optional .attrs metadata."""

    def __init__(self, array, attrs=None):
        self._array = np.asarray(array)
        self.attrs = dict(attrs or {})

    @property
    def shape(self):
        return self._array.shape

    @property
    def dtype(self):
        return self._array.dtype

    def __getitem__(self, item):
        return self._array[item]

    def __array__(self, dtype=None, copy=None):
        return np.asarray(self._array, dtype=dtype)


class _Mat73Dataset:
    """Wrapper around an h5py.Dataset stored by MATLAB v7.3 (column-major + UTF-16 char)."""

    def __init__(self, dataset):
        self._ds = dataset
        self.attrs = dataset.attrs
        mcls = dataset.attrs.get("MATLAB_class", b"")
        if isinstance(mcls, bytes):
            mcls = mcls.decode("ascii", "ignore")
        self._is_char = (mcls == "char")
        self._is_matlab = bool(mcls)
        raw_shape = tuple(dataset.shape)
        if self._is_char:
            self._shape = (raw_shape[0],) if len(raw_shape) == 2 else (1,)
            self._dtype = np.dtype("U1")
        elif self._is_matlab and len(raw_shape) == 2:
            t_shape = (raw_shape[1], raw_shape[0])
            self._shape = (max(t_shape),) if 1 in t_shape else t_shape
            self._dtype = dataset.dtype
        else:
            self._shape = raw_shape
            self._dtype = dataset.dtype

    @property
    def shape(self):
        return self._shape

    @property
    def dtype(self):
        return self._dtype

    def _read_full(self):
        raw = np.asarray(self._ds[()])
        if self._is_char:
            if raw.ndim == 2:
                rows = ["".join(chr(int(c)) for c in row if int(c) != 0) for row in raw.T]
                return np.array(rows)
            return np.array(["".join(chr(int(c)) for c in raw.ravel() if int(c) != 0)])
        if self._is_matlab and raw.ndim == 2:
            raw = raw.T
            if 1 in raw.shape:
                raw = raw.reshape(-1)
        return raw

    def __getitem__(self, item):
        arr = self._read_full()
        return arr[item]

    def __array__(self, dtype=None, copy=None):
        return np.asarray(self._read_full(), dtype=dtype)


def _normalize_mat_object_array(arr):
    """Convert a MATLAB 1D/2D cell array of scalars or strings into a clean NumPy array."""
    flat = [x for x in arr.ravel()]
    nums = []
    all_num = True
    for x in flat:
        if x is None or (isinstance(x, np.ndarray) and x.size == 0):
            nums.append(math.nan)
        elif isinstance(x, (int, float, np.number)) and not isinstance(x, bool):
            nums.append(float(x))
        elif isinstance(x, np.ndarray) and x.size == 1 and x.dtype.kind in "biuf":
            nums.append(float(x.ravel()[0]))
        else:
            all_num = False
            break
    if all_num:
        return np.array(nums, dtype=float).reshape(arr.shape)

    texts = []
    for x in flat:
        if x is None or (isinstance(x, np.ndarray) and x.size == 0):
            texts.append("")
        elif isinstance(x, (bytes, bytearray)):
            texts.append(x.decode("utf-8", "replace"))
        elif isinstance(x, np.ndarray) and x.size == 1:
            v = x.item()
            texts.append(v.decode("utf-8", "replace") if isinstance(v, (bytes, bytearray)) else str(v))
        elif isinstance(x, np.ndarray):
            return None
        else:
            texts.append(str(x))
    return np.array(texts, dtype=object).reshape(arr.shape)


def _collect_mat_entry(prefix, val, sets):
    """Recursively unpack MATLAB arrays, structs, and cell arrays into {name: array}."""
    if not isinstance(val, np.ndarray):
        if isinstance(val, (int, float, complex, str, bytes, np.number)):
            sets[prefix] = np.asarray(val)
        return
    if val.size == 0:
        return
    if val.dtype.names:
        if val.ndim == 0:
            for field in val.dtype.names:
                _collect_mat_entry(f"{prefix}/{field}", val[field].item(), sets)
            return
        # 1D struct array: extract each field across elements
        if val.ndim == 1:
            for field in val.dtype.names:
                col_raw = np.array([el for el in val[field]], dtype=object)
                norm = _normalize_mat_object_array(col_raw)
                if norm is not None:
                    sets[f"{prefix}/{field}"] = norm
            return
        return
    if val.dtype == object:
        norm = _normalize_mat_object_array(val)
        if norm is not None:
            sets[prefix] = norm
        elif val.ndim == 1:
            for idx, item in enumerate(val):
                _collect_mat_entry(f"{prefix}/{idx + 1}", item, sets)
        return
    # Squeeze MATLAB (1, N) / (N, 1) vectors if scipy didn't already
    if val.ndim == 2 and 1 in val.shape:
        val = val.reshape(-1)
    sets[prefix] = val


def _collect_mat73(f, sets, h5py):
    """Datasets of a MATLAB v7.3 file; a cell array holds references to its values in #refs#."""
    def visit(name, obj):
        if name.startswith("#refs#") or name.startswith("#subsystem#"):
            return
        if not isinstance(obj, h5py.Dataset) or obj.shape is None or "MATLAB_empty" in obj.attrs:
            return                      # of an empty array the file has the dimensions, not values
        if h5py.check_ref_dtype(obj.dtype) is None:
            sets[name] = _Mat73Dataset(obj)
            return
        values = np.empty(obj.shape, dtype=object)
        for place, ref in np.ndenumerate(obj[()]):
            target = f[ref] if ref else None
            if isinstance(target, h5py.Dataset) and "MATLAB_empty" not in target.attrs:
                values[place] = np.squeeze(np.asarray(_Mat73Dataset(target)))
        _collect_mat_entry(name, np.squeeze(values.T), sets)
    f.visititems(visit)


def load_matlab_source(path, import_failed_cls):
    """Open a MATLAB .mat file (v4/v5/v6/v7 via scipy.io or v7.3 via h5py).
    Returns (file_handle_or_None, sets_dict).
    """
    is_h5 = False
    try:
        with warnings.catch_warnings():
            warnings.simplefilter("ignore")
            import h5py
        is_h5 = bool(h5py.is_hdf5(path))
    except Exception:
        h5py = None

    if is_h5:
        f = h5py.File(path, "r")
        sets = {}

        _collect_mat73(f, sets, h5py)
        return f, sets

    try:
        from scipy.io import loadmat
    except ImportError:
        raise import_failed_cls(T("The package scipy is not installed in the Python of the program.")) from None

    try:
        raw = loadmat(path, squeeze_me=True, struct_as_record=True)
    except NotImplementedError:
        if h5py is None:
            raise import_failed_cls(T("MATLAB v7.3 files require h5py.")) from None
        f = h5py.File(path, "r")
        sets = {}

        _collect_mat73(f, sets, h5py)
        return f, sets
    except Exception as exc:
        raise import_failed_cls(T("This is not a valid MATLAB file, or the file is damaged: %s", str(exc))) from None

    sets = {}
    for key, val in raw.items():
        if key.startswith("__"):
            continue
        _collect_mat_entry(key, val, sets)
    return None, sets


def load_netcdf_source(path, import_failed_cls):
    """Open a NetCDF-3 (.nc/.cdf) or NetCDF-4 (HDF5) file.
    Returns (file_handle_or_None, sets_dict).
    """
    with open(path, "rb") as fh:
        magic = fh.read(8)

    if magic.startswith(b"\x89HDF\r\n\x1a\n"):
        try:
            with warnings.catch_warnings():
                warnings.simplefilter("ignore")
                import h5py
        except ImportError:
            raise import_failed_cls(T("The package h5py is not installed in the Python of the program.")) from None
        f = h5py.File(path, "r")
        sets = {}

        def visit(name, obj):
            if isinstance(obj, h5py.Dataset) and obj.shape is not None:
                sets[name] = obj
        f.visititems(visit)
        return f, sets

    if magic.startswith((b"CDF\x01", b"CDF\x02")):
        try:
            from scipy.io import netcdf_file
        except ImportError:
            raise import_failed_cls(T("The package scipy is not installed in the Python of the program.")) from None
        sets = {}
        try:
            with netcdf_file(path, "r", mmap=False) as nc:
                for name, var in nc.variables.items():
                    arr = _decode_char_array(np.array(var.data))
                    attrs = dict(getattr(var, "_attributes", {}))
                    sets[name] = _WrappedArray(arr, attrs)
        except Exception as exc:
            raise import_failed_cls(T("This is not a valid NetCDF file, or the file is damaged: %s", str(exc))) from None
        return None, sets

    raise import_failed_cls(T("This is not a valid NetCDF file, or the file is damaged."))


# ---- NASA FITS 4.0 Reader (Pure Python + NumPy) --------------------------------------------------------
_FITS_BITPIX = {8: ">u1", 16: ">i2", 32: ">i4", 64: ">i8", -32: ">f4", -64: ">f8"}
_FITS_TFORM_RE = re.compile(r"^(\d*)([LXBIJKAEDCMPQ])(.*)$")
_FITS_BIN_DTYPE = {
    "B": (">u1", 1),
    "I": (">i2", 2),
    "J": (">i4", 4),
    "K": (">i8", 8),
    "E": (">f4", 4),
    "D": (">f8", 8),
    "C": (">c8", 8),
    "M": (">c16", 16),
}


def _parse_fits_header_block(raw_header):
    """Parse 80-byte FITS header cards into a dict."""
    cards = {}
    for pos in range(0, len(raw_header), 80):
        card = raw_header[pos:pos + 80].decode("ascii", "replace")
        key = card[:8].strip()
        if key == "END":
            return cards, True
        if not key or key in ("COMMENT", "HISTORY", "CONTINUE") or card[8:10] != "= ":
            continue
        rest = card[10:]
        stripped = rest.lstrip()
        if stripped.startswith("'"):
            # FITS string literal: '' escapes a single quote
            i = 1
            chars = []
            while i < len(stripped):
                ch = stripped[i]
                if ch == "'":
                    if i + 1 < len(stripped) and stripped[i + 1] == "'":
                        chars.append("'")
                        i += 2
                    else:
                        break
                else:
                    chars.append(ch)
                    i += 1
            cards[key] = "".join(chars).rstrip()
        else:
            val_str = rest.split("/", 1)[0].strip()
            if val_str == "T":
                cards[key] = True
            elif val_str == "F":
                cards[key] = False
            elif re.fullmatch(r"[+-]?\d+", val_str):
                cards[key] = int(val_str)
            else:
                try:
                    cards[key] = float(val_str.replace("D", "e").replace("d", "e"))
                except ValueError:
                    cards[key] = val_str
    return cards, False


def _read_fits_hdu_header(fh):
    """Read one FITS HDU header (2880-byte blocks up to END). Returns dict or None on EOF."""
    cards = {}
    first = True
    while True:
        block = fh.read(2880)
        if not block:
            return None if first else cards
        first = False
        if len(block) < 2880:
            raise ValueError("Truncated FITS header block")
        part, ended = _parse_fits_header_block(block)
        cards.update(part)
        if ended:
            return cards


def _parse_bintable_schema(cards):
    """Return list of field dicts for a FITS BINTABLE HDU."""
    tfields = int(cards.get("TFIELDS", 0))
    fields = []
    offset = 0
    for k in range(1, tfields + 1):
        tform = str(cards.get(f"TFORM{k}", "")).strip()
        m = _FITS_TFORM_RE.match(tform)
        if not m:
            raise ValueError(f"Unsupported FITS TFORM{k}: {tform!r}")
        repeat = int(m.group(1)) if m.group(1) else 1
        code = m.group(2)
        if code in _FITS_BIN_DTYPE:
            item_dt, item_sz = _FITS_BIN_DTYPE[code]
            byte_len = repeat * item_sz
        elif code == "L":
            item_dt, item_sz = "S1", 1
            byte_len = repeat
        elif code == "A":
            item_dt, item_sz = f"S{max(1, repeat)}", 1
            byte_len = repeat
        elif code == "X":
            byte_len = (repeat + 7) // 8
            item_dt, item_sz = f"u1", 1
        elif code == "P":
            byte_len = 8
            item_dt, item_sz = "V8", 8
        elif code == "Q":
            byte_len = 16
            item_dt, item_sz = "V16", 16
        else:
            raise ValueError(f"Unsupported FITS BINTABLE code {code!r}")

        fields.append({
            "index": k,
            "name": str(cards.get(f"TTYPE{k}", f"col_{k}")).strip() or f"col_{k}",
            "unit": str(cards.get(f"TUNIT{k}", "")).strip(),
            "code": code,
            "repeat": repeat,
            "dtype": item_dt,
            "offset": offset,
            "byte_len": byte_len,
            "tscal": float(cards.get(f"TSCAL{k}", 1.0)),
            "tzero": float(cards.get(f"TZERO{k}", 0.0)),
            "tnull": cards.get(f"TNULL{k}"),
        })
        offset += byte_len
    return fields


class FitsSource:
    """Pure-Python/NumPy NASA FITS 4.0 reader compatible with scidavisImport.ImportDialog."""

    def __init__(self, path, frame_cls, array_columns_fn, import_failed_cls):
        self.path = path
        self._Frame = frame_cls
        self._array_columns = array_columns_fn
        self._ImportFailed = import_failed_cls
        self.sets = {}
        self._gzipped = False
        self._scan()

    def _open(self):
        return gzip.open(self.path, "rb") if self._gzipped else open(self.path, "rb")

    def _scan(self):
        try:
            with open(self.path, "rb") as raw:
                magic = raw.read(2)
            self._gzipped = (magic == b"\x1f\x8b")
            with self._open() as fh:
                hdu_idx = 0
                while True:
                    cards = _read_fits_hdu_header(fh)
                    if cards is None:
                        break
                    if hdu_idx == 0 and cards.get("SIMPLE") is not True:
                        raise self._ImportFailed(T("This is not a valid FITS file, or the file is damaged."))
                    bitpix = int(cards.get("BITPIX", 8))
                    naxis = int(cards.get("NAXIS", 0))
                    dims = [int(cards.get(f"NAXIS{k}", 0)) for k in range(1, naxis + 1)]
                    gcount = int(cards.get("GCOUNT", 1))
                    pcount = int(cards.get("PCOUNT", 0))
                    if naxis == 0:
                        raw_bytes = 0
                    else:
                        prod = 1
                        for d in dims:
                            prod *= d
                        raw_bytes = (abs(bitpix) // 8) * gcount * (pcount + prod)
                    padded_bytes = ((raw_bytes + 2879) // 2880) * 2880
                    data_offset = fh.tell()

                    xt = str(cards.get("XTENSION", "PRIMARY")).strip().upper()
                    if naxis > 0 and raw_bytes > 0 and xt in ("PRIMARY", "IMAGE", "BINTABLE", "TABLE"):
                        ext = str(cards.get("EXTNAME", "")).strip()
                        base = ext or ("PRIMARY" if hdu_idx == 0 else f"{xt}_{hdu_idx}")
                        name = base
                        k = 2
                        while name in self.sets:
                            name = f"{base}_{k}"
                            k += 1
                        entry = {
                            "kind": xt,
                            "cards": cards,
                            "dims": dims,
                            "bitpix": bitpix,
                            "offset": data_offset,
                            "raw_bytes": raw_bytes,
                        }
                        if xt == "BINTABLE":
                            entry["fields"] = _parse_bintable_schema(cards)
                        self.sets[name] = entry

                    if padded_bytes:
                        fh.seek(padded_bytes, os.SEEK_CUR)
                    hdu_idx += 1
                if hdu_idx == 0:
                    raise self._ImportFailed(T("This is not a valid FITS file, or the file is damaged."))
        except self._ImportFailed:
            raise
        except Exception as exc:
            raise self._ImportFailed(T("This is not a valid FITS file, or the file is damaged: %s", str(exc))) from None

    def close(self):
        self.sets = {}

    def shape(self, name):
        e = self.sets[name]
        if e["kind"] in ("PRIMARY", "IMAGE"):
            sh = tuple(reversed(e["dims"]))
            while len(sh) > 2 and sh[0] == 1:       # axes of length one: frequency, polarization ...
                sh = sh[1:]
            return sh
        if e["kind"] == "BINTABLE":
            nrows = e["dims"][1] if len(e["dims"]) >= 2 else 0
            ncols = 0
            for f in e["fields"]:
                if f["code"] in ("P", "Q") or f["repeat"] == 0:
                    continue
                if f["code"] == "A":
                    ncols += 1
                elif f["code"] in ("C", "M"):
                    ncols += 2 * f["repeat"]
                else:
                    ncols += f["repeat"]
            return (nrows, max(1, ncols))
        # ASCII TABLE
        nrows = e["dims"][1] if len(e["dims"]) >= 2 else 0
        ncols = int(e["cards"].get("TFIELDS", 0))
        return (nrows, ncols)

    def is_grid(self, name):
        e = self.sets[name]
        if e["kind"] not in ("PRIMARY", "IMAGE"):
            return False
        sh = self.shape(name)
        return len(sh) == 2 and sh[0] > 0 and sh[1] > 0

    def frame(self, name, limit=None, wide=False):
        e = self.sets[name]
        kind = e["kind"]
        if kind in ("PRIMARY", "IMAGE"):
            return self._read_image(name, e, limit=limit, wide=wide)
        if kind == "BINTABLE":
            return self._read_bintable(e, limit=limit)
        return self._read_ascii_table(e, limit=limit)

    def _whole(self, buf, nbytes):
        if len(buf) < nbytes:
            raise self._ImportFailed(T("This is not a valid FITS file, or the file is damaged."))
        return buf

    def _read_image(self, name, e, limit=None, wide=False):
        sh = self.shape(name)
        if len(sh) > 2:
            raise self._ImportFailed(T("%s has %d dimensions; only one or two can be imported.", name, len(sh)))
        if len(sh) == 2 and sh[1] > 2000 and not wide:
            raise self._ImportFailed(T("%s has %d columns; import it as a matrix.", name, sh[1]))
        dt_str = _FITS_BITPIX.get(e["bitpix"])
        if dt_str is None:
            raise self._ImportFailed(T("Unsupported FITS BITPIX: %s", str(e["bitpix"])))
        item_sz = abs(e["bitpix"]) // 8
        nrows = sh[0] if not limit else min(sh[0], int(limit))
        ncols = sh[1] if len(sh) == 2 else 1
        nbytes = nrows * ncols * item_sz
        with self._open() as fh:
            fh.seek(e["offset"])
            buf = self._whole(fh.read(nbytes), nbytes)
        arr = np.frombuffer(buf, dtype=dt_str)
        arr = arr.reshape((nrows, ncols)) if len(sh) == 2 else arr.reshape((nrows,))
        cards = e["cards"]
        bscale = float(cards.get("BSCALE", 1.0))
        bzero = float(cards.get("BZERO", 0.0))
        blank = cards.get("BLANK") if e["bitpix"] > 0 else None
        if blank is not None or bscale != 1.0 or bzero != 0.0:
            vals = arr.astype(float)
            if blank is not None:
                vals[arr == int(blank)] = math.nan
            if bscale != 1.0 or bzero != 0.0:
                vals = vals * bscale + bzero
        else:
            vals = arr.astype(float)
        if wide:
            return self._Frame([], vals)
        unit = str(cards.get("BUNIT", "")).strip()
        return self._Frame(self._array_columns(name, vals, unit), vals if vals.ndim == 2 else None)

    def _read_bintable(self, e, limit=None):
        row_bytes = e["dims"][0]
        total_rows = e["dims"][1]
        nrows = total_rows if not limit else min(total_rows, int(limit))
        with self._open() as fh:
            fh.seek(e["offset"])
            buf = self._whole(fh.read(nrows * row_bytes), nrows * row_bytes)
        columns = []
        for f in e["fields"]:
            code, rep = f["code"], f["repeat"]
            if code in ("P", "Q") or rep == 0:
                continue
            cname, unit = f["name"], f["unit"]
            if code == "A":
                rec_dt = np.dtype({"names": ["v"], "formats": [f"S{rep}"], "offsets": [f["offset"]], "itemsize": row_bytes})
                raw = np.frombuffer(buf, dtype=rec_dt)["v"]
                texts = [b.decode("ascii", "replace").rstrip("\x00 ") or None for b in raw]
                columns.append(Column(cname, "t", texts, unit))
            elif code == "L":
                fmt = f"({rep},)S1" if rep > 1 else "S1"
                rec_dt = np.dtype({"names": ["v"], "formats": [fmt], "offsets": [f["offset"]], "itemsize": row_bytes})
                raw = np.frombuffer(buf, dtype=rec_dt)["v"]
                vals = np.where(raw == b"T", 1.0, np.where(raw == b"F", 0.0, math.nan))
                columns += self._array_columns(cname, vals, unit)
            elif code == "X":
                nbytes = (rep + 7) // 8
                fmt = f"({nbytes},)u1" if nbytes > 1 else "u1"
                rec_dt = np.dtype({"names": ["v"], "formats": [fmt], "offsets": [f["offset"]], "itemsize": row_bytes})
                raw = np.frombuffer(buf, dtype=rec_dt)["v"].reshape(nrows, nbytes)
                bits = np.unpackbits(raw, axis=1)[:, :rep].astype(float)
                columns += self._array_columns(cname, bits if rep > 1 else bits[:, 0], unit)
            elif code in _FITS_BIN_DTYPE:
                base_dt = _FITS_BIN_DTYPE[code][0]
                fmt = f"({rep},){base_dt}" if rep > 1 else base_dt
                rec_dt = np.dtype({"names": ["v"], "formats": [fmt], "offsets": [f["offset"]], "itemsize": row_bytes})
                raw = np.frombuffer(buf, dtype=rec_dt)["v"]
                if code in ("C", "M"):
                    columns += self._array_columns(cname, raw, unit)
                else:
                    vals = raw.astype(float)
                    if f["tnull"] is not None and code in ("B", "I", "J", "K"):
                        vals[raw == int(f["tnull"])] = math.nan
                    if f["tscal"] != 1.0 or f["tzero"] != 0.0:
                        vals = vals * f["tscal"] + f["tzero"]
                    columns += self._array_columns(cname, vals, unit)
        return self._Frame(columns)

    def _read_ascii_table(self, e, limit=None):
        cards = e["cards"]
        row_bytes = e["dims"][0]
        total_rows = e["dims"][1]
        nrows = total_rows if not limit else min(total_rows, int(limit))
        tfields = int(cards.get("TFIELDS", 0))
        with self._open() as fh:
            fh.seek(e["offset"])
            buf = self._whole(fh.read(nrows * row_bytes), nrows * row_bytes)
        lines = [buf[i * row_bytes:(i + 1) * row_bytes].decode("ascii", "replace") for i in range(nrows)]
        columns = []
        for k in range(1, tfields + 1):
            cname = str(cards.get(f"TTYPE{k}", f"col_{k}")).strip() or f"col_{k}"
            unit = str(cards.get(f"TUNIT{k}", "")).strip()
            tbcol = int(cards.get(f"TBCOL{k}", 1)) - 1
            tform = str(cards.get(f"TFORM{k}", "A1")).strip()
            m = re.match(r"^([AIFED])(\d+)", tform, re.I)
            if not m:
                continue
            code, width = m.group(1).upper(), int(m.group(2))
            tnull = cards.get(f"TNULL{k}")
            tscal = float(cards.get(f"TSCAL{k}", 1.0))
            tzero = float(cards.get(f"TZERO{k}", 0.0))
            raw_cells = [ln[tbcol:tbcol + width].strip() for ln in lines]
            if code == "A":
                texts = [None if (not s or (tnull is not None and s == str(tnull).strip())) else s for s in raw_cells]
                columns.append(Column(cname, "t", texts, unit))
            else:
                vals = []
                for s in raw_cells:
                    if not s or (tnull is not None and s == str(tnull).strip()):
                        vals.append(math.nan)
                    else:
                        try:
                            v = float(s.replace("D", "e").replace("d", "e"))
                            if tscal != 1.0 or tzero != 0.0:
                                v = v * tscal + tzero
                            vals.append(v)
                        except ValueError:
                            vals.append(math.nan)
                columns.append(Column(cname, "n", np.array(vals, dtype=float), unit))
        return self._Frame(columns)


# ---- JSON / NDJSON Reader ------------------------------------------------------------------------------
def _is_scalar(v):
    return v is None or isinstance(v, (bool, int, float, str))


def _number(v):
    try:
        return float(v)
    except OverflowError:       # an integer of more than 308 digits
        return math.inf if v > 0 else -math.inf


def _json_column(name, values, column_fn):
    """Build a scidavisTables.Column from a list of JSON scalar values."""
    cleaned = []
    for v in values:
        if v is None:
            cleaned.append(None)
        elif isinstance(v, bool):
            cleaned.append(float(v))
        elif isinstance(v, (int, float)):
            cleaned.append(_number(v))
        elif isinstance(v, str):
            cleaned.append(v)
        else:
            cleaned.append(json.dumps(v, ensure_ascii=False))
    return column_fn(name, cleaned)


class JsonSource:
    """Reader for JSON (.json) and JSON Lines (.ndjson/.jsonl) files."""

    def __init__(self, path, frame_cls, column_fn, array_columns_fn, import_failed_cls):
        self.path = path
        self._Frame = frame_cls
        self._column = column_fn
        self._array_columns = array_columns_fn
        self._ImportFailed = import_failed_cls
        self.sets = {}
        self._load()

    def _load(self):
        base = os.path.splitext(os.path.basename(self.path))[0] or "data"
        ext = os.path.splitext(self.path)[1].lower()
        try:
            with open(self.path, "rb") as fh:
                raw = fh.read()
            raw_text = raw.decode("utf-8-sig" if raw[:3] == b"\xef\xbb\xbf" else json.detect_encoding(raw))
        except (OSError, UnicodeDecodeError) as exc:
            raise self._ImportFailed(T("The file cannot be read: %s", str(exc))) from None

        data = None
        if ext in (".ndjson", ".jsonl"):
            try:
                data = self._parse_ndjson(raw_text)
            except ValueError as exc:
                raise self._ImportFailed(T("This is not a valid JSON file: %s", str(exc))) from None
        else:
            try:
                data = json.loads(raw_text)
            except ValueError as exc:
                # Fallback: try NDJSON when a .json file has one object per line
                try:
                    data = self._parse_ndjson(raw_text)
                except ValueError:
                    raise self._ImportFailed(T("This is not a valid JSON file: %s", str(exc))) from None

        self._collect(base, data)

    @staticmethod
    def _parse_ndjson(raw_text):
        rows = []
        for ln in raw_text.splitlines():
            s = ln.strip()
            if s:
                rows.append(json.loads(s))
        if not rows:
            raise ValueError("Empty JSON Lines file")
        return rows

    def _collect(self, prefix, obj):
        if isinstance(obj, list):
            if not obj:
                return
            if all(isinstance(x, dict) for x in obj):
                keys = []
                seen = set()
                for row in obj:
                    for k in row.keys():
                        sk = str(k)
                        if sk not in seen:
                            seen.add(sk)
                            keys.append(sk)
                if keys:
                    self.sets[prefix] = ("records", keys, obj)
                return
            if all(isinstance(x, list) for x in obj):
                ncols = max((len(r) for r in obj), default=0)
                if ncols > 0 and all(_is_scalar(v) for r in obj for v in r):
                    all_num = all(v is None or isinstance(v, (bool, int, float)) for r in obj for v in r)
                    self.sets[prefix] = ("grid", ncols, obj, all_num)
                return
            if all(_is_scalar(x) for x in obj):
                self.sets[prefix] = ("1d", obj)
                return
        elif isinstance(obj, dict):
            if not obj:
                return
            # Columnar dict: {"x": [1,2,3], "y": [4,5,6]}
            vals = list(obj.values())
            if all(isinstance(v, list) and len(v) > 0 and all(_is_scalar(x) for x in v) for v in vals):
                lengths = {len(v) for v in vals}
                if len(lengths) == 1:
                    self.sets[prefix] = ("columns", obj, next(iter(lengths)))
                    return
            scalar_items = []
            before = len(self.sets)
            for k, v in obj.items():
                sk = str(k)
                child_name = sk if prefix == os.path.splitext(os.path.basename(self.path))[0] else f"{prefix}/{sk}"
                if _is_scalar(v):
                    scalar_items.append((sk, v))
                else:
                    self._collect(child_name, v)
            if scalar_items and len(self.sets) == before:
                self.sets[prefix] = ("kv", scalar_items)

    def close(self):
        self.sets = {}

    def shape(self, name):
        entry = self.sets[name]
        kind = entry[0]
        if kind == "records":
            return (len(entry[2]), len(entry[1]))
        if kind == "columns":
            return (entry[2], len(entry[1]))
        if kind == "grid":
            return (len(entry[2]), entry[1])
        if kind == "1d":
            return (len(entry[1]),)
        if kind == "kv":
            return (len(entry[1]), 2)
        return (0,)

    def is_grid(self, name):
        entry = self.sets[name]
        return entry[0] == "grid" and entry[3] and len(entry[2]) > 0 and entry[1] > 0

    def frame(self, name, limit=None, wide=False):
        entry = self.sets[name]
        kind = entry[0]
        if kind == "records":
            keys, rows = entry[1], entry[2]
            body = rows[:limit] if limit else rows
            cols = [_json_column(k, [r.get(k) for r in body], self._column) for k in keys]
            return self._Frame(cols)
        if kind == "columns":
            colmap, nrows = entry[1], entry[2]
            n = min(nrows, limit) if limit else nrows
            cols = [_json_column(str(k), v[:n], self._column) for k, v in colmap.items()]
            return self._Frame(cols)
        if kind == "grid":
            ncols, rows, all_num = entry[1], entry[2], entry[3]
            body = rows[:limit] if limit else rows
            if all_num:
                arr = np.full((len(body), ncols), math.nan, dtype=float)
                for i, r in enumerate(body):
                    for j, v in enumerate(r):
                        if v is not None:
                            arr[i, j] = _number(v)
                if wide:
                    return self._Frame([], arr)
                return self._Frame(self._array_columns(posixpath.basename(name) or name, arr), arr)
            cols = [_json_column(f"col_{j + 1}", [r[j] if j < len(r) else None for r in body], self._column)
                    for j in range(ncols)]
            return self._Frame(cols)
        if kind == "1d":
            vals = entry[1][:limit] if limit else entry[1]
            return self._Frame([_json_column(posixpath.basename(name) or name, vals, self._column)])
        if kind == "kv":
            items = entry[1][:limit] if limit else entry[1]
            keys_col = Column("Key", "t", [k for k, _ in items])
            vals_col = _json_column("Value", [v for _, v in items], self._column)
            return self._Frame([keys_col, vals_col])
        return self._Frame([])
