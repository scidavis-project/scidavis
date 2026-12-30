"""Comprehensive tests for Wave 3D (Item 1) scientific data formats & Excel export:
  1. MATLAB (.mat v5 via scipy.io + v7.3 HDF5 via h5py)
  2. NetCDF (.nc NetCDF-3 via scipy.io + NetCDF-4 HDF5 via h5py, CF units/_FillValue/scale_factor/add_offset)
  3. NASA FITS 4.0 (.fits: Primary float image + BSCALE/BZERO, IMAGE int16 + BLANK, BINTABLE with
     J/D/E/A/L/vector cols & TUNIT/TNULL/TSCAL, ASCII TABLE with Fortran D exponent, gzipped .fits)
  4. JSON / NDJSON (.json records, columnar dict with units, nested datasets + 2D grid + KV, .ndjson)
  5. Pure-Python Excel (.xlsx) multi-sheet export + OOXML structure + full round-trip import + dialog
"""
import datetime as dt
import gzip
import json
import math
import os
import struct
import sys
import warnings
import zipfile

import numpy as np
from PyQt6 import QtCore, QtWidgets as W

sys.path.insert(0, os.environ["SCIDAVIS_TESTS_DIR"])
from table_case import *
from context_menu import Q
import scidavisImport as si


def _fits_card(key, val=None):
    if key == "END":
        return b"END".ljust(80, b" ")
    k = key.ljust(8)[:8]
    if isinstance(val, bool):
        v = ("T" if val else "F").rjust(20)
    elif isinstance(val, int):
        v = str(val).rjust(20)
    elif isinstance(val, float):
        v = f"{val:.10E}".rjust(20)
    else:
        s = str(val).replace("'", "''")
        v = f"'{s:<8s}'"
    return f"{k}= {v}".encode("ascii").ljust(80, b" ")


def _fits_pad(data, fill=b"\x00"):
    rem = len(data) % 2880
    return data if rem == 0 else data + fill * (2880 - rem)


def _build_test_fits(path, compress=False):
    parts = []

    # HDU 0: Primary 2D float32 image (3 rows x 4 cols) with BSCALE=2.0, BZERO=10.0, BUNIT='MJy/sr'
    img0 = np.arange(12, dtype=">f4").reshape(3, 4)
    hdr0 = b"".join([
        _fits_card("SIMPLE", True),
        _fits_card("BITPIX", -32),
        _fits_card("NAXIS", 2),
        _fits_card("NAXIS1", 4),
        _fits_card("NAXIS2", 3),
        _fits_card("BSCALE", 2.0),
        _fits_card("BZERO", 10.0),
        _fits_card("BUNIT", "MJy/sr"),
        _fits_card("END"),
    ])
    parts.append(_fits_pad(hdr0, b" ") + _fits_pad(img0.tobytes(), b"\x00"))

    # HDU 1: IMAGE int16 (2x3) with BLANK=-32768
    img1 = np.array([[10, -32768, 30], [40, 50, 60]], dtype=">i2")
    hdr1 = b"".join([
        _fits_card("XTENSION", "IMAGE"),
        _fits_card("BITPIX", 16),
        _fits_card("NAXIS", 2),
        _fits_card("NAXIS1", 3),
        _fits_card("NAXIS2", 2),
        _fits_card("PCOUNT", 0),
        _fits_card("GCOUNT", 1),
        _fits_card("EXTNAME", "COUNTS"),
        _fits_card("BLANK", -32768),
        _fits_card("END"),
    ])
    parts.append(_fits_pad(hdr1, b" ") + _fits_pad(img1.tobytes(), b"\x00"))

    # HDU 2: BINTABLE ('CATALOG') with ID(1J, TNULL=-1), Z(1D, TSCAL=0.5, TZERO=0.1),
    # FLUX(1E), NAME(6A), GOOD(1L), VEC(2E)
    row_fmt = ">idf6sc2f"
    row_bytes = struct.calcsize(row_fmt)
    rows_bin = b"".join([
        struct.pack(row_fmt, 101, 1.0, 2.5, b"DESI-1", b"T", 10.0, 20.0),
        struct.pack(row_fmt, -1, 2.0, 3.5, b"DESI-2", b"F", 30.0, 40.0),
        struct.pack(row_fmt, 103, 3.0, math.nan, b"QSO   ", b"T", 50.0, 60.0),
    ])
    hdr2 = b"".join([
        _fits_card("XTENSION", "BINTABLE"),
        _fits_card("BITPIX", 8),
        _fits_card("NAXIS", 2),
        _fits_card("NAXIS1", row_bytes),
        _fits_card("NAXIS2", 3),
        _fits_card("PCOUNT", 0),
        _fits_card("GCOUNT", 1),
        _fits_card("TFIELDS", 6),
        _fits_card("EXTNAME", "CATALOG"),
        _fits_card("TTYPE1", "ID"), _fits_card("TFORM1", "1J"), _fits_card("TNULL1", -1),
        _fits_card("TTYPE2", "Z"), _fits_card("TFORM2", "1D"), _fits_card("TUNIT2", "z"),
        _fits_card("TSCAL2", 0.5), _fits_card("TZERO2", 0.1),
        _fits_card("TTYPE3", "FLUX"), _fits_card("TFORM3", "1E"), _fits_card("TUNIT3", "erg/s"),
        _fits_card("TTYPE4", "NAME"), _fits_card("TFORM4", "6A"),
        _fits_card("TTYPE5", "GOOD"), _fits_card("TFORM5", "1L"),
        _fits_card("TTYPE6", "VEC"), _fits_card("TFORM6", "2E"),
        _fits_card("END"),
    ])
    parts.append(_fits_pad(hdr2, b" ") + _fits_pad(rows_bin, b"\x00"))

    # HDU 3: ASCII TABLE ('ASCIICAT') with OBJ(A6), RA(F8.3), MAG(E10.3 with Fortran D exponent)
    ascii_rows = [
        b"NGC001 123.450  1.50D+01",
        b"NGC002  45.000      NULL",
    ]
    row_w = len(ascii_rows[0])
    hdr3 = b"".join([
        _fits_card("XTENSION", "TABLE"),
        _fits_card("BITPIX", 8),
        _fits_card("NAXIS", 2),
        _fits_card("NAXIS1", row_w),
        _fits_card("NAXIS2", 2),
        _fits_card("PCOUNT", 0),
        _fits_card("GCOUNT", 1),
        _fits_card("TFIELDS", 3),
        _fits_card("EXTNAME", "ASCIICAT"),
        _fits_card("TTYPE1", "OBJ"), _fits_card("TBCOL1", 1), _fits_card("TFORM1", "A6"),
        _fits_card("TTYPE2", "RA"), _fits_card("TBCOL2", 7), _fits_card("TFORM2", "F8.3"), _fits_card("TUNIT2", "deg"),
        _fits_card("TTYPE3", "MAG"), _fits_card("TBCOL3", 15), _fits_card("TFORM3", "E10.3"), _fits_card("TNULL3", "NULL"),
        _fits_card("END"),
    ])
    parts.append(_fits_pad(hdr3, b" ") + _fits_pad(b"".join(ascii_rows), b" "))

    blob = b"".join(parts)
    if compress:
        with gzip.open(path, "wb") as fh:
            fh.write(blob)
    else:
        with open(path, "wb") as fh:
            fh.write(blob)
    return path


def press(d, name="import"):
    d.findChild(W.QPushButton, name).click()


def tests():
    @case
    def matlab_v5_and_v73():
        from scipy.io import savemat

        # 1. MATLAB v5 file with 1D vectors, 2D matrix, complex array, struct, and cell strings
        p5 = tmpfile("sim_v5.mat")
        savemat(p5, {
            "t": np.array([0.0, 1.0, 2.0, 3.0]),
            "y": np.array([10.0, 20.0, 30.0, 40.0]),
            "grid": np.arange(6.0).reshape(2, 3),
            "z": np.array([1.0 + 2.0j, 3.0 - 1.0j]),
            "exp": {"a": np.array([5.0, 6.0]), "b": np.array([7.0, 8.0])},
            "labels": np.array(["alpha", "beta", "gamma"], dtype=object),
        })
        srcs = set(si.sources(p5))
        check("mat v5 lists arrays and unpacked struct fields",
              {"t", "y", "grid", "z", "exp/a", "exp/b", "labels"}.issubset(srcs), srcs)

        t = si.load(p5, "t")
        check("mat v5 1D vector values", list(t.col(1)) == [0.0, 1.0, 2.0, 3.0])

        m = si.load(p5, "grid", matrix=True)
        check("mat v5 2D matrix import", (m.numRows(), m.numCols()) == (2, 3) and values(m) == [[0, 1, 2], [3, 4, 5]])

        tz = si.load(p5, "z")
        check("mat v5 complex splits into re/im", tz.names() == ["z_re", "z_im"] and list(tz.col(2)) == [2.0, -1.0])

        ta = si.load(p5, "exp/a")
        check("mat v5 struct field values", list(ta.col(1)) == [5.0, 6.0])

        tl = si.load(p5, "labels")
        check("mat v5 cell array of strings", [tl.text(1, r) for r in (1, 2, 3)] == ["alpha", "beta", "gamma"])

        # Open via M.app.open() hook (verifies plugin.json "files" registration for .mat)
        got = drive(lambda: (M.app.open(p5), Q.qWait(250)), lambda d: (d.objectName(), d.reject())[0])
        check(".mat opens ImportDataDialog via File open hook", got == ["ImportDataDialog"], got)

        # 2. MATLAB v7.3 (HDF5) with Fortran-transposed 2D matrix, UTF-16 char, and #refs# ignored
        with warnings.catch_warnings():
            warnings.simplefilter("ignore")
            import h5py
        p73 = tmpfile("sim_v73.mat")
        with h5py.File(p73, "w") as hf:
            # MATLAB stores a 2x3 matrix as (3, 2) in HDF5 with MATLAB_class='double'
            ds = hf.create_dataset("M", data=np.array([[1.0, 4.0], [2.0, 5.0], [3.0, 6.0]]))
            ds.attrs["MATLAB_class"] = b"double"
            ch = hf.create_dataset("title", data=np.array([[ord(c)] for c in "SciDAVis"], dtype=np.uint16))
            ch.attrs["MATLAB_class"] = b"char"
            hf.create_dataset("#refs#/internal", data=np.array([99]))
        srcs73 = set(si.sources(p73))
        check("mat v7.3 skips #refs#", "#refs#/internal" not in srcs73 and {"M", "title"} == srcs73, srcs73)
        m73 = si.load(p73, "M", matrix=True)
        check("mat v7.3 transposes column-major matrix to 2x3",
              (m73.numRows(), m73.numCols()) == (2, 3) and values(m73) == [[1, 2, 3], [4, 5, 6]], values(m73))
        tt73 = si.load(p73, "title")
        check("mat v7.3 decodes UTF-16 char array", tt73.text(1, 1) == "SciDAVis", tt73.text(1, 1))

        # Cell arrays: the values are in #refs#; of an empty array the file has only the dimensions
        pc = tmpfile("cells_v73.mat")
        with h5py.File(pc, "w") as hf:
            refs = hf.create_group("#refs#")

            def cell(name, kind, arrays):
                c = hf.create_dataset(name, (len(arrays), 1), dtype=h5py.ref_dtype)
                c.attrs["MATLAB_class"] = b"cell"
                for i, a in enumerate(arrays):
                    d = refs.create_dataset("%s%d" % (name, i), data=a)
                    d.attrs["MATLAB_class"] = kind
                    c[i, 0] = d.ref
            cell("numbers", b"double", [np.array([[v]]) for v in (1.5, 2.5, 3.5)])
            cell("words", b"char", [np.array([[ord(c)] for c in s], dtype=np.uint16) for s in ("abc", "de")])
            e = hf.create_dataset("nothing", data=np.array([0, 0], dtype=np.uint64))
            e.attrs["MATLAB_class"] = b"double"
            e.attrs["MATLAB_empty"] = np.uint8(1)
        check("mat v7.3 cells: what is in the file", set(si.sources(pc)) == {"numbers", "words"}, si.sources(pc))
        check("mat v7.3 cells of numbers", list(si.load(pc, "numbers").col(1)) == [1.5, 2.5, 3.5])
        tw = si.load(pc, "words")
        check("mat v7.3 cells of texts", [tw.text(1, r) for r in (1, 2)] == ["abc", "de"], [tw.text(1, r) for r in (1, 2)])

        # 3. Corrupted .mat raises ImportFailed
        bad = tmpfile("broken.mat")
        open(bad, "wb").write(b"not a matlab file at all")
        failed = False
        try:
            si.load(bad)
        except ValueError:
            failed = True
        check("corrupted .mat raises ValueError", failed)

    @case
    def netcdf3_and_netcdf4():
        from scipy.io import netcdf_file

        # 1. NetCDF-3 Classic with units, _FillValue, scale_factor, add_offset, 2D grid, and char strings
        p3 = tmpfile("climate_v3.nc")
        with netcdf_file(p3, "w") as nc:
            nc.createDimension("time", 4)
            nc.createDimension("x", 3)
            nc.createDimension("y", 2)
            nc.createDimension("slen", 5)

            vt = nc.createVariable("time", "d", ("time",))
            vt[:] = [0.0, 10.0, 20.0, 30.0]
            vt.units = "s"

            vtemp = nc.createVariable("temp", "i", ("time",))
            vtemp[:] = [200, -9999, 250, 300]
            vtemp._FillValue = -9999
            vtemp.scale_factor = 0.1
            vtemp.add_offset = 273.15
            vtemp.units = "K"

            vf = nc.createVariable("field", "f", ("y", "x"))
            vf[:] = np.arange(6.0, dtype="f4").reshape(2, 3)

            vs = nc.createVariable("station", "c", ("time", "slen"))
            for i, s in enumerate([b"KYIV ", b"LVIV ", b"ODESA", b"DNIPR"]):
                vs[i, :] = np.frombuffer(s, dtype="S1")

        check("NetCDF-3 sources listed", set(si.sources(p3)) == {"time", "temp", "field", "station"})
        tt = si.load(p3, "temp")
        check("NetCDF-3 unit preserved", tt.column(0).unit() == "K", tt.column(0).unit())
        near("NetCDF-3 CF unpacked row 0", tt.cell(1, 1), 293.15, 1e-4)
        check("NetCDF-3 _FillValue became NaN/invalid", tt.column(0).isInvalid(1))
        near("NetCDF-3 CF unpacked row 3", tt.cell(1, 4), 303.15, 1e-4)

        mf = si.load(p3, "field", matrix=True)
        check("NetCDF-3 2D field as matrix", values(mf) == [[0, 1, 2], [3, 4, 5]])

        ts = si.load(p3, "station")
        check("NetCDF-3 |S1 char array decoded",
              [ts.text(1, r) for r in (1, 2, 3, 4)] == ["KYIV", "LVIV", "ODESA", "DNIPR"],
              [ts.text(1, r) for r in (1, 2, 3, 4)])

        os.remove(p3)
        check("NetCDF-3 file handle closed cleanly", not os.path.exists(p3))

        # 2. NetCDF-4 (HDF5) with CF attributes
        with warnings.catch_warnings():
            warnings.simplefilter("ignore")
            import h5py
        p4 = tmpfile("climate_v4.nc")
        with h5py.File(p4, "w") as hf:
            ds = hf.create_dataset("pressure", data=np.array([1000, -1, 1020], dtype=np.int32))
            ds.attrs["units"] = "hPa"
            ds.attrs["_FillValue"] = -1
            ds.attrs["scale_factor"] = 0.5
            ds.attrs["add_offset"] = 500.0
        tp = si.load(p4, "pressure")
        check("NetCDF-4 unit preserved", tp.column(0).unit() == "hPa")
        near("NetCDF-4 unpacked val 0", tp.cell(1, 1), 1000.0, 1e-6)
        check("NetCDF-4 _FillValue -> invalid", tp.column(0).isInvalid(1))
        near("NetCDF-4 unpacked val 2", tp.cell(1, 3), 1010.0, 1e-6)

        # 3. Corrupted .nc rejected
        bad = tmpfile("bad.nc")
        open(bad, "wb").write(b"NOT_NETCDF_DATA")
        failed = False
        try:
            si.load(bad)
        except ValueError:
            failed = True
        check("corrupted .nc raises ValueError", failed)

    @case
    def fits_images_bintable_ascii_and_gzip():
        pf = _build_test_fits(tmpfile("survey.fits"), compress=False)
        srcs = si.sources(pf)
        check("FITS lists all 4 HDUs", srcs == ["PRIMARY", "COUNTS", "CATALOG", "ASCIICAT"], srcs)

        # Primary 2D float image with BSCALE=2, BZERO=10
        m0 = si.load(pf, "PRIMARY", matrix=True)
        check("FITS Primary image dimensions 3x4", (m0.numRows(), m0.numCols()) == (3, 4))
        near("FITS Primary BSCALE/BZERO pixel (1,1)", m0.cell(1, 1), 10.0, 1e-5)
        near("FITS Primary BSCALE/BZERO pixel (3,4)", m0.cell(3, 4), 32.0, 1e-5)

        # IMAGE int16 with BLANK=-32768 -> NaN
        m1 = si.load(pf, "COUNTS", matrix=True)
        near("FITS COUNTS valid pixel", m1.cell(1, 1), 10.0, 1e-6)
        check("FITS COUNTS BLANK pixel -> NaN", math.isnan(m1.cell(1, 2)), m1.cell(1, 2))

        # BINTABLE with TNULL, TSCAL/TZERO, units, strings, booleans, 2-element vector column
        tc = si.load(pf, "CATALOG")
        check("FITS BINTABLE column names",
              tc.names() == ["ID", "Z", "FLUX", "NAME", "GOOD", "VEC_1", "VEC_2"], tc.names())
        check("FITS BINTABLE units", tc.column(1).unit() == "z" and tc.column(2).unit() == "erg/s")
        check("FITS BINTABLE TNULL -> invalid", not tc.column(0).isInvalid(0) and tc.column(0).isInvalid(1))
        near("FITS BINTABLE TSCAL/TZERO on Z[0]", tc.cell(2, 1), 0.6, 1e-6)
        near("FITS BINTABLE TSCAL/TZERO on Z[2]", tc.cell(2, 3), 1.6, 1e-6)
        check("FITS BINTABLE NaN float preserved", tc.column(2).isInvalid(2))
        check("FITS BINTABLE ASCII string trimmed", [tc.text(4, r) for r in (1, 2, 3)] == ["DESI-1", "DESI-2", "QSO"])
        check("FITS BINTABLE logical T/F", list(tc.col(5)) == [1.0, 0.0, 1.0])
        check("FITS BINTABLE vector col VEC_1/VEC_2", list(tc.col(6)) == [10.0, 30.0, 50.0] and list(tc.col(7)) == [20.0, 40.0, 60.0])

        # ASCII TABLE with Fortran D exponent and TNULL
        ta = si.load(pf, "ASCIICAT")
        check("FITS ASCII TABLE names & unit", ta.names() == ["OBJ", "RA", "MAG"] and ta.column(1).unit() == "deg")
        check("FITS ASCII TABLE strings", [ta.text(1, 1), ta.text(1, 2)] == ["NGC001", "NGC002"])
        near("FITS ASCII TABLE RA", ta.cell(2, 1), 123.45, 1e-5)
        near("FITS ASCII TABLE Fortran D exponent", ta.cell(3, 1), 15.0, 1e-5)
        check("FITS ASCII TABLE TNULL -> invalid", ta.column(2).isInvalid(1))

        # Gzip-compressed FITS transparently supported
        pgz = _build_test_fits(tmpfile("survey_gz.fits"), compress=True)
        tgz = si.load(pgz, "CATALOG")
        check("gzipped .fits reads BINTABLE identically", tgz.numRows() == 3 and tgz.text(4, 1) == "DESI-1")

        # An image with axes of length one, a column of bits, a file that was not copied to the end
        card = lambda k, v: ("%-8s= %20s" % (k, "T" if v is True else "'%s'" % v if isinstance(v, str) else v)).ljust(80).encode()
        block = lambda b: b.ljust((len(b) + 2879) // 2880 * 2880, b" ")
        hdu = lambda cards, data=b"": block(b"".join(card(k, v) for k, v in cards) + b"END".ljust(80)) + block(data)
        cube = hdu([("SIMPLE", True), ("BITPIX", -32), ("NAXIS", 4), ("NAXIS1", 4), ("NAXIS2", 3), ("NAXIS3", 1), ("NAXIS4", 1)],
                   np.arange(12, dtype=">f4").tobytes())
        p = tmpfile("cube.fits")
        open(p, "wb").write(cube)
        m = si.load(p, matrix=True)
        check("a 4 x 3 x 1 x 1 image is a matrix", (m.numRows(), m.numCols(), m.cell(3, 4)) == (3, 4, 11), (m.numRows(), m.numCols()))
        rows = b"".join(struct.pack(">BH", i, 0b1010000000000000 >> i) for i in range(3))
        bits = hdu([("SIMPLE", True), ("BITPIX", 8), ("NAXIS", 0)]) + hdu(
            [("XTENSION", "BINTABLE"), ("BITPIX", 8), ("NAXIS", 2), ("NAXIS1", 3), ("NAXIS2", 3), ("PCOUNT", 0), ("GCOUNT", 1),
             ("TFIELDS", 2), ("TFORM1", "B"), ("TFORM2", "10X"), ("TTYPE1", "n"), ("TTYPE2", "flags")], rows)
        p2 = tmpfile("bits.fits")
        open(p2, "wb").write(bits)
        t = si.load(p2)
        check("a column for each bit", t.names()[:4] == ["n", "flags_1", "flags_2", "flags_3"] and t.numCols() == 11, t.names())
        check("the bits", [t.cell(c, 1) for c in range(2, 6)] == [1, 0, 1, 0] and [t.cell(c, 2) for c in range(2, 6)] == [0, 1, 0, 1],
              [[t.cell(c, r) for c in range(2, 6)] for r in (1, 2)])
        for name, data, matrix in (("image", cube[:2880 + 20], True), ("table", bits[:2 * 2880 + 4], False)):
            p = tmpfile("cut.fits")
            open(p, "wb").write(data)
            try:
                si.load(p, matrix=matrix)
                check("a cut %s is refused" % name, False, "accepted")
            except si.ImportFailed as e:
                check("a cut %s is refused" % name, "damaged" in str(e), e)

        # Corrupted FITS rejected
        bad = tmpfile("bad.fits")
        open(bad, "wb").write(b"NOT FITS" * 500)
        failed = False
        try:
            si.load(bad)
        except ValueError:
            failed = True
        check("corrupted .fits raises ValueError", failed)

    @case
    def json_and_ndjson():
        # 1. Records array
        p_rec = tmpfile("records.json")
        open(p_rec, "w", encoding="utf-8").write(json.dumps([
            {"t": 0, "y": 1.5, "tag": "a"},
            {"t": 1, "y": None, "tag": "b"},
            {"t": 2, "y": 3.5, "tag": "c"},
        ]))
        tr = si.load(p_rec)
        check("JSON records columns", tr.names() == ["t", "y", "tag"])
        check("JSON records numeric & null", tr.cell(2, 1) == 1.5 and tr.column(1).isInvalid(1) and tr.cell(2, 3) == 3.5)
        check("JSON records text", [tr.text(3, r) for r in (1, 2, 3)] == ["a", "b", "c"])

        # 2. Columnar dict with unit in header
        p_col = tmpfile("columns.json")
        open(p_col, "w", encoding="utf-8").write(json.dumps({
            "time (s)": [0.0, 0.5, 1.0],
            "voltage [mV]": [10.0, 20.0, 30.0],
        }))
        tc = si.load(p_col)
        check("JSON columnar dict names & units",
              tc.names() == ["time", "voltage"] and tc.column(0).unit() == "s" and tc.column(1).unit() == "mV")

        # 3. Nested JSON with records, 2D matrix, and metadata KV
        p_nest = tmpfile("nested.json")
        open(p_nest, "w", encoding="utf-8").write(json.dumps({
            "run1": [{"x": 1, "y": 2}, {"x": 3, "y": 4}],
            "grid": [[1, 2, 3], [4, 5, 6]],
            "meta": {"temp": 300, "lab": "KPI"},
        }))
        check("nested JSON finds all 3 datasets", set(si.sources(p_nest)) == {"run1", "grid", "meta"}, si.sources(p_nest))
        mg = si.load(p_nest, "grid", matrix=True)
        check("nested JSON 2D grid as matrix", values(mg) == [[1, 2, 3], [4, 5, 6]])
        tm = si.load(p_nest, "meta")
        check("nested JSON scalar dict as Key/Value table", tm.names() == ["Key", "Value"] and tm.numRows() == 2)

        # 4. NDJSON / JSON Lines
        p_nd = tmpfile("stream.ndjson")
        open(p_nd, "w", encoding="utf-8").write('{"k": 1, "v": 10.5}\n{"k": 2, "v": 20.5, "flag": true}\n')
        tnd = si.load(p_nd)
        check("NDJSON columns & sparse key", tnd.names() == ["k", "v", "flag"] and tnd.column(2).isInvalid(0) and tnd.cell(3, 2) == 1.0)

        # A number that does not fit, other encodings
        p_big = tmpfile("big.json")
        open(p_big, "w").write('{"a": [1, 1%s, 3], "b": [1, 2, 3]}' % ("0" * 400))
        tb = si.load(p_big)
        check("JSON integer of 400 digits", tb.cell(1, 1) == 1 and tb.cell(1, 3) == 3 and tb.cell(2, 2) == 2, [tb.text(1, r) for r in (1, 2, 3)])
        p_16 = tmpfile("utf16.json")
        open(p_16, "wb").write('{"a": ["тест", "б"]}'.encode("utf-16"))
        t16 = si.load(p_16)
        check("JSON in UTF-16", [t16.text(1, r) for r in (1, 2)] == ["тест", "б"], [t16.text(1, r) for r in (1, 2)])
        for name, data in (("cp1251.json", '{"a": ["тест"]}'.encode("cp1251")), ("cut.ndjson", b'{"a": 1}\n{"a": ')):
            p = tmpfile(name)
            open(p, "wb").write(data)
            try:
                si.load(p)
                check(name + " is refused", False, "accepted")
            except si.ImportFailed as e:
                check(name + " is refused", True, e)

        # 5. Invalid JSON raises ValueError
        bad = tmpfile("bad.json")
        open(bad, "w", encoding="utf-8").write("{broken json")
        failed = False
        try:
            si.load(bad)
        except ValueError:
            failed = True
        check("broken .json raises ValueError", failed)

    @case
    def xlsx_export_roundtrip_and_dialog():
        # Table 1: mixed numeric (with unit, NaN, masked cell), text (XML chars & spaces), datetime
        t1 = M.newTable("ExpData", 4, 4)
        t1.setColName(1, "time"); t1.column(0).setUnit("s")
        t1.setColName(2, "signal"); t1.column(1).setUnit("mV")
        t1.setColName(3, "note"); t1.column(2).setColumnMode("Text")
        t1.setColName(4, "stamp"); t1.column(3).setColumnMode("DateTime"); t1.column(3).setColumnFormat("yyyy-MM-dd hh:mm:ss")

        for r, (tv, sv, txt, dtv) in enumerate([
            (0.0, 1.25, "a & b <c>", QtCore.QDateTime(QtCore.QDate(2025, 6, 15), QtCore.QTime(14, 30, 45))),
            (1.0, 999.0, "  padded  ", QtCore.QDateTime(QtCore.QDate(2025, 6, 16), QtCore.QTime(0, 0, 0))),
            (2.0, None, "ok", None),
            (3.0, -4.5, "", QtCore.QDateTime(QtCore.QDate(2026, 1, 1), QtCore.QTime(8, 15, 0))),
        ]):
            t1.setCell(1, r + 1, tv)
            if sv is not None:
                t1.setCell(2, r + 1, sv)
            if txt:
                t1.setText(3, r + 1, txt)
            if dtv is not None:
                t1.column(3).setDateTimeAt(r, dtv)
        # Mask row 1 (999.0) in signal column to verify skip_masked=True
        t1.column(1).setMasked(1, True)

        # Table 2: 30 columns (>26) to verify AA..AD column letter generation
        t2 = M.newTable("Wide30", 30, 2)
        for c in range(30):
            t2.setColName(c + 1, f"C{c + 1}")
            t2.setCell(c + 1, 1, float(c + 1))
            t2.setCell(c + 1, 2, float((c + 1) * 10))
        Q.qWait(30)

        out_path = tmpfile("roundtrip_export.xlsx")
        saved = si.export_xlsx([t1, t2], out_path, include_units=True, skip_masked=True)
        check("export_xlsx wrote file", os.path.isfile(saved) and saved.endswith(".xlsx"))

        # Validate OOXML archive structure
        with zipfile.ZipFile(saved, "r") as zf:
            znames = set(zf.namelist())
        check("OOXML contains all required parts",
              {"[Content_Types].xml", "_rels/.rels", "xl/workbook.xml", "xl/_rels/workbook.xml.rels",
               "xl/styles.xml", "xl/sharedStrings.xml", "xl/worksheets/sheet1.xml", "xl/worksheets/sheet2.xml"}.issubset(znames),
              znames)

        # Round-trip back via scidavisImport.Workbook!
        sheets = si.sources(saved)
        check("round-trip sees both sheets", sheets == ["ExpData", "Wide30"], sheets)

        rt1 = si.load(saved, "ExpData")
        check("round-trip preserves names & units automatically",
              rt1.names() == ["time", "signal", "note", "stamp"]
              and rt1.column(0).unit() == "s" and rt1.column(1).unit() == "mV",
              (rt1.names(), [rt1.column(i).unit() for i in range(4)]))
        near("round-trip numeric cell (0,0)", rt1.cell(1, 1), 0.0, 1e-9)
        near("round-trip numeric cell (1,0)", rt1.cell(2, 1), 1.25, 1e-9)
        check("round-trip skipped masked cell (row 1)", rt1.column(1).isInvalid(1))
        check("round-trip preserved empty cell (row 2)", rt1.column(1).isInvalid(2))
        near("round-trip numeric cell (1,3)", rt1.cell(2, 4), -4.5, 1e-9)
        check("round-trip XML-escaped text", rt1.text(3, 1) == "a & b <c>", rt1.text(3, 1))
        check("round-trip datetime preserved", rt1.text(4, 1) == "2025-06-15 14:30:45", rt1.text(4, 1))
        check("round-trip date preserved", rt1.text(4, 2).startswith("2025-06-16"), rt1.text(4, 2))

        rt2 = si.load(saved, "Wide30")
        check("round-trip 30 columns (A..AD)", rt2.numCols() == 30 and rt2.names()[-1] == "C30" and rt2.cell(30, 2) == 300.0)

        # What Excel does not have: dates before 1900, some characters, more than 1048576 rows
        import scidavisTables as st
        days = [dt.datetime(1900, 2, 28), dt.datetime(1900, 3, 1), dt.datetime(1850, 5, 6), dt.datetime(2026, 12, 30, 12, 30)]
        t3 = st.make_table("Limits", [st.Column("day", "d", days, role="X"),
                                      st.Column("text", "t", ["a\ufffeb", "x\x01y", "", "ok"], role="Y")])
        saved = si.export_xlsx(t3, tmpfile("limits.xlsx"))
        with zipfile.ZipFile(saved) as zf:
            sheet = zf.read("xl/worksheets/sheet1.xml").decode("utf-8")
            strings = zf.read("xl/sharedStrings.xml").decode("utf-8")
        from xml.etree import ElementTree
        ElementTree.fromstring(strings)
        check("characters that XML does not have are left out", "<t>ab</t>" in strings and "<t>xy</t>" in strings, strings[-300:])
        check("28 February 1900 is day 59, 1 March is 61", "<v>59</v>" in sheet and "<v>61</v>" in sheet, sheet[-600:])
        check("a date of 1850 is a text", "<t>1850-05-06 00:00:00</t>" in strings, strings[-300:])
        big = M.newTable("TooLong", 1, 1048576)
        try:
            si.export_xlsx(big, tmpfile("big.xlsx"))
            check("a table longer than a sheet is refused", False, "written")
        except ValueError as e:
            check("a table longer than a sheet is refused", "1048576" in str(e), e)
        big.confirmClose(False)
        big.close()

        # Dialog & File menu action smoke check
        dlg = si.ExportXlsxDialog([t1, t2], active_table=t1, parent=M.app)
        check("ExportXlsxDialog pre-checks active table", [x.name() for x in dlg.selected_tables()] == ["ExpData"])
        dlg.close()

        file_menu = [a.menu() for a in M.app.menuBar().actions() if a.text().replace("&", "") == "File"][0]
        file_texts = [a.text().replace("&", "") for a in file_menu.actions()]
        check("File menu contains Export Tables to Excel (.xlsx)...",
              any("Export Tables to Excel" in s for s in file_texts), file_texts)


start(tests)
