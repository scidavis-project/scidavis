"""Spectral Analysis plugin for SciDAVis 3.x:
- Welch PSD / Periodogram
- Lomb-Scargle Periodogram (unevenly spaced data + FAP thresholds)
- STFT Time-Frequency Spectrogram (outputs Matrix + Color Map)
- 2D Matrix FFT (outputs Matrix + Color Map)

Scriptable API:
    import spectral_plugin as spc
    res = spc.welch_psd(t, y, window="hann")
    ls  = spc.lomb_scargle(t, y, n_freqs=1024)
    st  = spc.stft_spectrogram(t, y, nperseg=64)
    f2  = spc.fft_2d_array(Z, mode="log_mag")
"""
import math

import numpy as np
from PyQt6 import QtCore, QtGui, QtWidgets

import scidavisPlugins as sp
import scidavisPluginUi as ui
import scidavisTables as st

try:
    from scipy import signal as _scipy_signal
    HAS_SCIPY = True
except Exception:
    _scipy_signal = None
    HAS_SCIPY = False

Qt = QtCore.Qt
T, N = sp.translator(__file__), sp.mark

WINDOWS = ("hann", "hamming", "blackman", "flattop", "boxcar")


def _window_vec(name, n):
    if n <= 1:
        return np.ones(max(1, n), dtype=float)
    if name == "hamming":
        return np.hamming(n)
    if name == "blackman":
        return np.blackman(n)
    if name == "flattop":
        k = np.arange(n, dtype=float)
        a0, a1, a2, a3, a4 = 0.21557895, 0.41663158, 0.277263158, 0.083578947, 0.006947368
        w = 2.0 * math.pi * k / (n - 1)
        return a0 - a1 * np.cos(w) + a2 * np.cos(2 * w) - a3 * np.cos(3 * w) + a4 * np.cos(4 * w)
    if name == "boxcar":
        return np.ones(n, dtype=float)
    return np.hanning(n)


def _clean_xy(x, y):
    x = np.asarray(x, dtype=float)
    y = np.asarray(y, dtype=float)
    m = np.isfinite(x) & np.isfinite(y)
    x, y = x[m], y[m]
    if len(x) < 4:
        raise ValueError(T("Need at least 4 finite (x, y) data points."))
    order = np.argsort(x)
    return x[order], y[order]


# ---- Welch PSD ------------------------------------------------------------------------------------------
def welch_psd(x, y, window="hann", nperseg=None, overlap=0.5, scaling="density", detrend="constant"):
    """Compute Welch Power Spectral Density for (x, y).
    If x is slightly non-uniform, linearly resamples onto a uniform grid matching median dx.
    Returns dict with keys: freq, psd, psd_db, asd, fs, peak_freq, peak_psd.
    """
    x, y = _clean_xy(x, y)
    dx = np.diff(x)
    pos_dx = dx[dx > 0]
    if len(pos_dx) == 0:
        raise ValueError(T("X values must span a positive interval."))
    dt = float(np.median(pos_dx))
    fs = 1.0 / dt

    # Resample onto uniform grid only if irregular (> 1% jitter)
    if np.max(np.abs(dx - dt)) > 0.01 * dt:
        n_uni = max(8, int(round((x[-1] - x[0]) / dt)) + 1)
        x_uni = np.linspace(x[0], x[-1], n_uni)
        y = np.interp(x_uni, x, y)
        dt = float(x_uni[1] - x_uni[0])
        fs = 1.0 / dt

    n = len(y)
    if nperseg is None or nperseg <= 0:
        nperseg = min(256, n)
    nperseg = max(8, min(int(nperseg), n))
    noverlap = max(0, min(int(round(nperseg * float(overlap))), nperseg - 1))

    if HAS_SCIPY:
        freq, psd = _scipy_signal.welch(
            y, fs=fs, window=window, nperseg=nperseg, noverlap=noverlap,
            detrend=detrend, scaling=scaling
        )
    else:
        win = _window_vec(window, nperseg)
        step = max(1, nperseg - noverlap)
        starts = range(0, n - nperseg + 1, step)
        acc = None
        count = 0
        for s in starts:
            seg = y[s:s + nperseg].copy()
            if detrend == "constant":
                seg -= np.mean(seg)
            elif detrend == "linear":
                t_seg = np.arange(nperseg, dtype=float)
                p = np.polyfit(t_seg, seg, 1)
                seg -= np.polyval(p, t_seg)
            sp_seg = np.fft.rfft(seg * win)
            p_seg = np.abs(sp_seg) ** 2
            acc = p_seg if acc is None else (acc + p_seg)
            count += 1
        acc /= max(1, count)
        if scaling == "spectrum":
            scale = 1.0 / (np.sum(win) ** 2)
        else:
            scale = 1.0 / (fs * np.sum(win ** 2))
        psd = acc * scale
        if nperseg % 2:
            psd[1:] *= 2.0
        else:
            psd[1:-1] *= 2.0
        freq = np.fft.rfftfreq(nperseg, d=dt)

    psd = np.maximum(np.asarray(psd, dtype=float), 0.0)
    psd_db = 10.0 * np.log10(np.maximum(psd, 1e-300))
    asd = np.sqrt(psd)
    # Ignore DC when reporting dominant peak if AC bins exist
    idx_slice = slice(1, None) if len(freq) > 1 else slice(None)
    sub = psd[idx_slice]
    pk_rel = int(np.argmax(sub)) if len(sub) else 0
    pk = pk_rel + (1 if len(freq) > 1 else 0)
    return {
        "freq": np.asarray(freq, dtype=float),
        "psd": psd,
        "psd_db": psd_db,
        "asd": asd,
        "fs": fs,
        "peak_freq": float(freq[pk]),
        "peak_psd": float(psd[pk]),
    }


# ---- Lomb-Scargle Periodogram ---------------------------------------------------------------------------
def lomb_scargle(t, y, n_freqs=1024, fmin=None, fmax=None, normalize=True):
    """Compute Lomb-Scargle periodogram for unevenly sampled (t, y).
    Returns dict with keys: freq, period, power, fap_05, fap_01, peak_freq, peak_period, peak_power.
    """
    t, y = _clean_xy(t, y)
    n = len(t)
    baseline = float(t[-1] - t[0])
    if baseline <= 0.0:
        raise ValueError(T("Time/X span must be positive."))

    y0 = y - np.mean(y)
    var = float(np.var(y0))
    if var <= 0.0:
        raise ValueError(T("Y values are constant; periodogram is undefined."))

    dt_med = float(np.median(np.diff(t)[np.diff(t) > 0]))
    f_lo = float(fmin) if (fmin is not None and fmin > 0) else (0.5 / baseline)
    f_hi = float(fmax) if (fmax is not None and fmax > f_lo) else (0.5 / dt_med)
    if f_hi <= f_lo:
        f_hi = f_lo * 10.0

    n_freqs = max(32, min(int(n_freqs), 50000))
    freq = np.linspace(f_lo, f_hi, n_freqs)
    ang = 2.0 * math.pi * freq

    if HAS_SCIPY:
        pgram = _scipy_signal.lombscargle(t, y0, ang, precenter=False, normalize=normalize)
    else:
        # Exact Scargle (1982) formula in vectorized chunks
        pgram = np.empty(n_freqs, dtype=float)
        chunk = 256
        yy = float(np.sum(y0 * y0))
        for k in range(0, n_freqs, chunk):
            w = ang[k:k + chunk, None]
            wt = w * t[None, :]
            tau = 0.5 * np.arctan2(np.sum(np.sin(2.0 * wt), axis=1),
                                   np.sum(np.cos(2.0 * wt), axis=1)) / w[:, 0]
            phase = w * (t[None, :] - tau[:, None])
            c = np.cos(phase)
            s = np.sin(phase)
            yc = np.sum(y0[None, :] * c, axis=1)
            ys = np.sum(y0[None, :] * s, axis=1)
            cc = np.maximum(np.sum(c * c, axis=1), 1e-30)
            ss = np.maximum(np.sum(s * s, axis=1), 1e-30)
            p = 0.5 * (yc * yc / cc + ys * ys / ss)
            pgram[k:k + chunk] = (2.0 * p / yy) if normalize else p

    power = np.asarray(pgram, dtype=float)
    # Effective number of independent frequencies M ~ (f_hi - f_lo) * baseline
    M = max(1.0, (f_hi - f_lo) * baseline)
    # Exact Scargle/Horne-Baliunas normalized FAP thresholds:
    # For normalized power in [0, 1], P(z > z0) ~ 1 - (1 - (1 - z0)^((N-3)/2))^M
    exp_n = max(1.0, 0.5 * (n - 3.0))

    def _fap_level(alpha):
        p_single = 1.0 - (1.0 - alpha) ** (1.0 / M)
        if normalize:
            return float(max(0.0, min(1.0, 1.0 - p_single ** (1.0 / exp_n))))
        return float(-math.log(max(p_single, 1e-300)) * var)

    fap_05 = _fap_level(0.05)
    fap_01 = _fap_level(0.01)

    pk = int(np.argmax(power))
    pk_f = float(freq[pk])
    return {
        "freq": freq,
        "period": 1.0 / np.maximum(freq, 1e-300),
        "power": power,
        "fap_05": fap_05,
        "fap_01": fap_01,
        "peak_freq": pk_f,
        "peak_period": (1.0 / pk_f) if pk_f > 0 else math.inf,
        "peak_power": float(power[pk]),
    }


# ---- STFT Spectrogram -----------------------------------------------------------------------------------
def stft_spectrogram(t, y, window="hann", nperseg=64, overlap=0.75, db=True):
    """Compute Short-Time Fourier Transform spectrogram.
    Returns dict: times, freqs, S (shape [n_freqs, n_times]), fs.
    """
    t, y = _clean_xy(t, y)
    dx = np.diff(t)
    pos_dx = dx[dx > 0]
    if len(pos_dx) == 0:
        raise ValueError(T("X values must span a positive interval."))
    dt = float(np.median(pos_dx))
    fs = 1.0 / dt
    if np.max(np.abs(dx - dt)) > 0.01 * dt:
        n_uni = max(8, int(round((t[-1] - t[0]) / dt)) + 1)
        t_uni = np.linspace(t[0], t[-1], n_uni)
        y = np.interp(t_uni, t, y)
        t = t_uni
        dt = float(t[1] - t[0])
        fs = 1.0 / dt

    n = len(y)
    nperseg = max(8, min(int(nperseg), n))
    noverlap = max(0, min(int(round(nperseg * float(overlap))), nperseg - 1))

    if HAS_SCIPY:
        f, tt, Zxx = _scipy_signal.stft(y, fs=fs, window=window, nperseg=nperseg, noverlap=noverlap)
        times = t[0] + tt
        mag = np.abs(Zxx)
    else:
        win = _window_vec(window, nperseg)
        step = max(1, nperseg - noverlap)
        starts = list(range(0, max(1, n - nperseg + 1), step))
        cols = []
        times = []
        for s in starts:
            seg = y[s:s + nperseg]
            if len(seg) < nperseg:
                seg = np.pad(seg, (0, nperseg - len(seg)))
            cols.append(np.abs(np.fft.rfft((seg - np.mean(seg)) * win)))
            times.append(t[0] + (s + 0.5 * nperseg) * dt)
        f = np.fft.rfftfreq(nperseg, d=dt)
        times = np.asarray(times, dtype=float)
        mag = np.column_stack(cols) if cols else np.zeros((len(f), 1), dtype=float)

    # the floor is a part of the greatest value: a signal of 1e-12 A has a spectrum too
    S = 20.0 * np.log10(np.maximum(mag, 1e-12 * float(np.max(mag)) or 1e-300)) if db else mag
    return {"times": np.asarray(times, dtype=float), "freqs": np.asarray(f, dtype=float),
            "S": np.asarray(S, dtype=float), "fs": fs}


# ---- 2D Matrix FFT --------------------------------------------------------------------------------------
def fft_2d_array(Z, mode="log_mag", shift=True, x_range=(0.0, 1.0), y_range=(0.0, 1.0)):
    """Compute 2D FFT of a 2D array Z.
    mode: 'log_mag' (log10(1 + |F|)), 'mag' (|F|), 'power' (|F|^2), 'phase' (angle in rad).
    Returns dict: out (2D array), kx_range, ky_range.
    """
    Z = np.asarray(Z, dtype=float)
    if Z.ndim != 2 or Z.shape[0] < 2 or Z.shape[1] < 2:
        raise ValueError(T("Matrix must be at least 2x2."))
    Z0 = np.where(np.isfinite(Z), Z, 0.0)
    F = np.fft.fft2(Z0)
    if shift:
        F = np.fft.fftshift(F)

    if mode == "mag":
        out = np.abs(F)
    elif mode == "power":
        out = np.abs(F) ** 2
    elif mode == "phase":
        out = np.angle(F)
    else:
        out = np.log10(1.0 + np.abs(F))

    ny, nx = Z0.shape
    dx = abs(float(x_range[1]) - float(x_range[0])) / max(1, nx - 1) or 1.0
    dy = abs(float(y_range[1]) - float(y_range[0])) / max(1, ny - 1) or 1.0
    kx = np.fft.fftfreq(nx, d=dx)
    ky = np.fft.fftfreq(ny, d=dy)
    if shift:
        kx = np.fft.fftshift(kx)
        ky = np.fft.fftshift(ky)
    return {
        "out": out,
        "kx_range": (float(kx[0]), float(kx[-1])),
        "ky_range": (float(ky[0]), float(ky[-1])),
    }


def _matrix_to_array(mat):
    nr, nc = mat.numRows(), mat.numCols()
    arr = np.empty((nr, nc), dtype=float)
    for r in range(nr):
        for c in range(nc):
            arr[r, c] = mat.cell(r + 1, c + 1)
    return arr


def _make_matrix_and_plot(name, Z, x0, x1, y0, y1, make_plot=True):
    import __main__
    nr, nc = Z.shape
    mat = __main__.app.newMatrix(name, nr, nc)
    mat.setCoordinates(float(x0), float(x1), float(y0), float(y1))
    for r in range(nr):
        for c in range(nc):
            mat.setCell(r + 1, c + 1, float(Z[r, c]))
    g = __main__.app.plotColorMap(mat) if make_plot else None
    return mat, g


def _matrices():
    import __main__
    w = __main__.app
    out = []
    for win in w.windows():
        if win.metaObject().className() == "Matrix":
            out.append(win)
    return out


# ---- Lightweight Qt Preview Canvas ----------------------------------------------------------------------
class _SpectrumPreview(QtWidgets.QWidget):
    def __init__(self, parent=None):
        super().__init__(parent)
        self.setMinimumHeight(180)
        self.xs = None
        self.ys = None
        self.hlines = []
        self.title = ""

    def set_curve(self, xs, ys, hlines=(), title=""):
        self.xs = np.asarray(xs, dtype=float) if xs is not None else None
        self.ys = np.asarray(ys, dtype=float) if ys is not None else None
        self.hlines = list(hlines)
        self.title = title
        self.update()

    def paintEvent(self, ev):
        p = QtGui.QPainter(self)
        p.setRenderHint(QtGui.QPainter.RenderHint.Antialiasing, True)
        r = self.rect()
        p.fillRect(r, self.palette().color(QtGui.QPalette.ColorRole.Base))
        p.setPen(self.palette().color(QtGui.QPalette.ColorRole.Mid))
        p.drawRect(r.adjusted(0, 0, -1, -1))
        if self.xs is None or self.ys is None or len(self.xs) < 2:
            p.setPen(self.palette().color(QtGui.QPalette.ColorRole.PlaceholderText))
            p.drawText(r, Qt.AlignmentFlag.AlignCenter, self.title or T("Click Compute to preview"))
            return
        plot_r = r.adjusted(44, 24, -14, -24)
        if plot_r.width() < 20 or plot_r.height() < 20:
            return
        m = np.isfinite(self.xs) & np.isfinite(self.ys)
        xs, ys = self.xs[m], self.ys[m]
        if len(xs) < 2:
            return
        x0, x1 = float(np.min(xs)), float(np.max(xs))
        y0, y1 = float(np.min(ys)), float(np.max(ys))
        for hl, _ in self.hlines:
            if math.isfinite(hl):
                y0, y1 = min(y0, hl), max(y1, hl)
        if x1 <= x0:
            x1 = x0 + 1.0
        if y1 <= y0:
            y1 = y0 + 1.0
        pad = 0.05 * (y1 - y0)
        y0, y1 = y0 - pad, y1 + pad

        def map_pt(xv, yv):
            px = plot_r.left() + (xv - x0) / (x1 - x0) * plot_r.width()
            py = plot_r.bottom() - (yv - y0) / (y1 - y0) * plot_r.height()
            return QtCore.QPointF(px, py)

        p.setPen(self.palette().color(QtGui.QPalette.ColorRole.Mid))
        p.drawRect(plot_r)
        if self.title:
            p.setPen(self.palette().color(QtGui.QPalette.ColorRole.Text))
            p.drawText(r.adjusted(44, 2, -10, 0), Qt.AlignmentFlag.AlignLeft | Qt.AlignmentFlag.AlignTop, self.title)

        for hl, col in self.hlines:
            if math.isfinite(hl):
                py = map_pt(x0, hl).y()
                pen = QtGui.QPen(QtGui.QColor(col), 1.0, Qt.PenStyle.DashLine)
                p.setPen(pen)
                p.drawLine(QtCore.QPointF(plot_r.left(), py), QtCore.QPointF(plot_r.right(), py))

        stride = max(1, len(xs) // 800)
        path = QtGui.QPainterPath()
        first = True
        for xv, yv in zip(xs[::stride], ys[::stride]):
            pt = map_pt(float(xv), float(yv))
            if first:
                path.moveTo(pt)
                first = False
            else:
                path.lineTo(pt)
        p.setPen(QtGui.QPen(QtGui.QColor("#1f77b4"), 1.5))
        p.drawPath(path)


# ---- Tabbed Dialog --------------------------------------------------------------------------------------
class SpectralDialog(QtWidgets.QDialog):
    def __init__(self, parent=None):
        super().__init__(parent)
        self.setObjectName("SpectralDialog")
        self.setWindowTitle(T("Spectral Analysis"))
        self.resize(620, 560)
        lay = QtWidgets.QVBoxLayout(self)

        self.tabs = QtWidgets.QTabWidget()
        lay.addWidget(self.tabs)

        # ---- Tab 1: Welch PSD ----
        w_tab = QtWidgets.QWidget()
        wf = QtWidgets.QFormLayout(w_tab)
        self.w_pick = ui.ColumnPicker(wf, [("x", T("X (time/position)"), 0),
                                           ("y", T("Y (signal)"), 1)], w_tab)
        self.w_win = QtWidgets.QComboBox()
        self.w_win.addItems(WINDOWS)
        self.w_nperseg = QtWidgets.QSpinBox()
        self.w_nperseg.setRange(0, 65536)
        self.w_nperseg.setSpecialValueText(T("Auto"))
        self.w_overlap = QtWidgets.QDoubleSpinBox()
        self.w_overlap.setRange(0.0, 0.95)
        self.w_overlap.setSingleStep(0.05)
        self.w_overlap.setValue(0.5)
        self.w_detrend = QtWidgets.QComboBox()
        self.w_detrend.addItems(["constant", "linear", "none"])
        self.w_db = QtWidgets.QCheckBox(T("Plot PSD in dB (10 log10)"))
        self.w_db.setChecked(True)
        wf.addRow(T("Window"), self.w_win)
        wf.addRow(T("Segment length (nperseg)"), self.w_nperseg)
        wf.addRow(T("Overlap fraction"), self.w_overlap)
        wf.addRow(T("Detrend"), self.w_detrend)
        wf.addRow("", self.w_db)
        self.tabs.addTab(w_tab, T("Welch PSD"))

        # ---- Tab 2: Lomb-Scargle ----
        ls_tab = QtWidgets.QWidget()
        lsf = QtWidgets.QFormLayout(ls_tab)
        self.ls_pick = ui.ColumnPicker(lsf, [("x", T("Time / X"), 0),
                                             ("y", T("Signal / Y"), 1)], ls_tab)
        self.ls_nfreq = QtWidgets.QSpinBox()
        self.ls_nfreq.setRange(64, 50000)
        self.ls_nfreq.setValue(1024)
        self.ls_fmin = QtWidgets.QLineEdit()
        self.ls_fmin.setPlaceholderText(T("Auto (0.5 / T)"))
        self.ls_fmax = QtWidgets.QLineEdit()
        self.ls_fmax.setPlaceholderText(T("Auto (Nyquist)"))
        self.ls_fap = QtWidgets.QCheckBox(T("Add FAP 5% and 1% reference lines on graph"))
        self.ls_fap.setChecked(True)
        lsf.addRow(T("Frequency points"), self.ls_nfreq)
        lsf.addRow(T("Min frequency"), self.ls_fmin)
        lsf.addRow(T("Max frequency"), self.ls_fmax)
        lsf.addRow("", self.ls_fap)
        self.tabs.addTab(ls_tab, T("Lomb-Scargle"))

        # ---- Tab 3: STFT Spectrogram ----
        st_tab = QtWidgets.QWidget()
        stf = QtWidgets.QFormLayout(st_tab)
        self.st_pick = ui.ColumnPicker(stf, [("x", T("Time / X"), 0),
                                             ("y", T("Signal / Y"), 1)], st_tab)
        self.st_win = QtWidgets.QComboBox()
        self.st_win.addItems(WINDOWS)
        self.st_nperseg = QtWidgets.QSpinBox()
        self.st_nperseg.setRange(8, 8192)
        self.st_nperseg.setValue(64)
        self.st_overlap = QtWidgets.QDoubleSpinBox()
        self.st_overlap.setRange(0.0, 0.95)
        self.st_overlap.setSingleStep(0.05)
        self.st_overlap.setValue(0.75)
        self.st_db = QtWidgets.QCheckBox(T("Log magnitude (dB)"))
        self.st_db.setChecked(True)
        stf.addRow(T("Window"), self.st_win)
        stf.addRow(T("Segment length"), self.st_nperseg)
        stf.addRow(T("Overlap fraction"), self.st_overlap)
        stf.addRow("", self.st_db)
        self.tabs.addTab(st_tab, T("STFT Spectrogram"))

        # ---- Tab 4: 2D Matrix FFT ----
        m_tab = QtWidgets.QWidget()
        mf = QtWidgets.QFormLayout(m_tab)
        self.m_combo = QtWidgets.QComboBox()
        self.m_refresh_btn = QtWidgets.QPushButton(T("Refresh Matrices"))
        self.m_refresh_btn.clicked.connect(self._fill_matrices)
        mrow = QtWidgets.QHBoxLayout()
        mrow.addWidget(self.m_combo, 1)
        mrow.addWidget(self.m_refresh_btn)
        self.m_mode = QtWidgets.QComboBox()
        self.m_mode.addItem(T("Log Magnitude log10(1+|F|)"), "log_mag")
        self.m_mode.addItem(T("Magnitude |F|"), "mag")
        self.m_mode.addItem(T("Power |F|^2"), "power")
        self.m_mode.addItem(T("Phase (rad)"), "phase")
        self.m_shift = QtWidgets.QCheckBox(T("Center zero frequency (fftshift)"))
        self.m_shift.setChecked(True)
        mf.addRow(T("Matrix"), mrow)
        mf.addRow(T("Output"), self.m_mode)
        mf.addRow("", self.m_shift)
        self.tabs.addTab(m_tab, T("2D FFT"))

        self.preview = _SpectrumPreview(self)
        lay.addWidget(self.preview, 1)

        self.note = QtWidgets.QLabel()
        self.note.setObjectName("note")
        self.note.setWordWrap(True)
        lay.addWidget(self.note)

        btns = QtWidgets.QDialogButtonBox(QtWidgets.QDialogButtonBox.StandardButton.Close)
        self.btn_run = btns.addButton(T("&Compute"), QtWidgets.QDialogButtonBox.ButtonRole.ActionRole)
        self.btn_run.setObjectName("ok")
        self.btn_run.clicked.connect(self.run_current)
        btns.rejected.connect(self.reject)
        lay.addWidget(btns)
        self._fill_matrices()

    def _fill_matrices(self):
        self.m_combo.clear()
        for m in _matrices():
            self.m_combo.addItem(m.name(), m)

    def _parse_opt_float(self, text):
        s = text.strip()
        if not s:
            return None
        return float(s)

    def run_current(self):
        idx = self.tabs.currentIndex()
        try:
            if idx == 0:
                self._run_welch()
            elif idx == 1:
                self._run_lomb()
            elif idx == 2:
                self._run_stft()
            else:
                self._run_fft2()
        except Exception as e:
            self.note.setText(str(e))

    def _run_welch(self):
        import __main__
        t = self.w_pick.table()
        if t is None:
            raise ValueError(T("There is no table."))
        x = sp.used_values(t, self.w_pick.name("x"))
        y = sp.used_values(t, self.w_pick.name("y"))
        det = self.w_detrend.currentText()
        res = welch_psd(x, y, window=self.w_win.currentText(),
                        nperseg=self.w_nperseg.value() or None,
                        overlap=self.w_overlap.value(),
                        detrend=False if det == "none" else det)
        cols = [
            st.Column("Frequency", "n", res["freq"], role="X"),
            st.Column("PSD", "n", res["psd"], role="Y"),
            st.Column("PSD_dB", "n", res["psd_db"], "dB", role="Y"),
            st.Column("ASD", "n", res["asd"], role="Y"),
        ]
        out_t = st.make_table(t.name() + "-PSD", cols)
        ycol = "PSD_dB" if self.w_db.isChecked() else "PSD"
        g = __main__.app.plot(out_t, ycol, 0)
        if g and g.activeLayer():
            g.activeLayer().setXAxisTitle(T("Frequency"))
            g.activeLayer().setYAxisTitle("PSD (dB)" if self.w_db.isChecked() else "PSD")
        self.preview.set_curve(res["freq"], res["psd_db"] if self.w_db.isChecked() else res["psd"],
                               title=T("Peak f = %.4g (fs = %.4g)") % (res["peak_freq"], res["fs"]))
        self.note.setText(T("Welch PSD -> %s (peak f = %.5g, fs = %.5g).")
                          % (out_t.name(), res["peak_freq"], res["fs"]))

    def _run_lomb(self):
        import __main__
        t = self.ls_pick.table()
        if t is None:
            raise ValueError(T("There is no table."))
        x = sp.used_values(t, self.ls_pick.name("x"))
        y = sp.used_values(t, self.ls_pick.name("y"))
        res = lomb_scargle(x, y, n_freqs=self.ls_nfreq.value(),
                           fmin=self._parse_opt_float(self.ls_fmin.text()),
                           fmax=self._parse_opt_float(self.ls_fmax.text()))
        cols = [
            st.Column("Frequency", "n", res["freq"], role="X"),
            st.Column("Period", "n", res["period"], role="noDesignation"),
            st.Column("Power", "n", res["power"], role="Y"),
        ]
        out_t = st.make_table(t.name() + "-LombScargle", cols)
        g = __main__.app.plot(out_t, "Power", 0)
        if g and g.activeLayer():
            layer = g.activeLayer()
            layer.setXAxisTitle(T("Frequency"))
            layer.setYAxisTitle(T("Normalized Power"))
            if self.ls_fap.isChecked():
                layer.addReferenceLine(True, res["fap_05"], QtGui.QColor("#ff7f0e"), 1, 2, "FAP 5%")
                layer.addReferenceLine(True, res["fap_01"], QtGui.QColor("#d62728"), 1, 2, "FAP 1%")
        self.preview.set_curve(res["freq"], res["power"],
                               hlines=[(res["fap_05"], "#ff7f0e"), (res["fap_01"], "#d62728")],
                               title=T("Peak f = %.4g, P = %.4g") % (res["peak_freq"], res["peak_period"]))
        self.note.setText(T("Lomb-Scargle -> %s (peak f = %.5g, period = %.5g, FAP 1%% = %.4g).")
                          % (out_t.name(), res["peak_freq"], res["peak_period"], res["fap_01"]))

    def _run_stft(self):
        t = self.st_pick.table()
        if t is None:
            raise ValueError(T("There is no table."))
        x = sp.used_values(t, self.st_pick.name("x"))
        y = sp.used_values(t, self.st_pick.name("y"))
        res = stft_spectrogram(x, y, window=self.st_win.currentText(),
                               nperseg=self.st_nperseg.value(),
                               overlap=self.st_overlap.value(),
                               db=self.st_db.isChecked())
        times, freqs, S = res["times"], res["freqs"], res["S"]
        mat, g = _make_matrix_and_plot(t.name() + "-STFT", S,
                                       float(times[0]), float(times[-1]),
                                       float(freqs[0]), float(freqs[-1]), True)
        if g and g.activeLayer():
            g.activeLayer().setXAxisTitle(T("Time"))
            g.activeLayer().setYAxisTitle(T("Frequency"))
        mean_spec = np.mean(S, axis=1)
        self.preview.set_curve(freqs, mean_spec, title=T("STFT mean spectrum (%dx%d)") % S.shape)
        self.note.setText(T("STFT Spectrogram -> matrix %s (%d x %d).") % (mat.name(), S.shape[0], S.shape[1]))

    def _run_fft2(self):
        mat = self.m_combo.currentData()
        if mat is None:
            self._fill_matrices()
            mat = self.m_combo.currentData()
        if mat is None:
            raise ValueError(T("There is no matrix."))
        Z = _matrix_to_array(mat)
        res = fft_2d_array(Z, mode=self.m_mode.currentData(), shift=self.m_shift.isChecked(),
                           x_range=(mat.xStart(), mat.xEnd()), y_range=(mat.yStart(), mat.yEnd()))
        out, kx, ky = res["out"], res["kx_range"], res["ky_range"]
        out_m, g = _make_matrix_and_plot(mat.name() + "-FFT2D", out, kx[0], kx[1], ky[0], ky[1], True)
        if g and g.activeLayer():
            g.activeLayer().setXAxisTitle("kx")
            g.activeLayer().setYAxisTitle("ky")
        self.note.setText(T("2D FFT -> matrix %s (%d x %d).") % (out_m.name(), out.shape[0], out.shape[1]))


def show():
    return ui.show_once("spectral.dialog", lambda: SpectralDialog(sp.window()))
