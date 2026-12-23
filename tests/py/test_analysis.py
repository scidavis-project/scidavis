import os, sys, math
sys.path.insert(0, os.environ["SCIDAVIS_TESTS_DIR"])
from harness import *


def make(name, xs, ys):
    t = M.newTable(name, 2, len(xs))
    for i, (x, y) in enumerate(zip(xs, ys)):
        t.setCell(1, i + 1, x); t.setCell(2, i + 1, y)
    g = M.plot(t, "2", 1)
    g.confirmClose(False); t.confirmClose(False)
    return t, g, g.activeLayer(), name + "_2"


def newest_curve(l):
    names = l.curves()
    c = l.curve(len(names) - 1)
    n = c.dataSize()
    return [c.x(i) for i in range(n)], [c.y(i) for i in range(n)]


def window_names():
    return set(w.name() for w in M.app.windows())


def result_in_new_window(before):
    """Differentiation and FFT write into a new (hidden) table and a new graph window."""
    new = [w for w in M.app.windows() if w.name() not in before]
    for w in new:
        if hasattr(w, "activeLayer"):
            return newest_curve(w.activeLayer())
    return None, None


def tests():
    xs = [0.5 * i for i in range(0, 41)]          # 0 .. 20

    @case
    def integration_of_parabola():
        t, g, l, c = make("integ", xs, [x * x for x in xs])
        it = M.Integration(l, c, 0.0, 20.0)
        it.run()
        near("integral of x^2 on [0,20] = 8000/3", it.result(), 8000.0 / 3.0, 1e-3)

    @case
    def integration_of_constant_subrange():
        t, g, l, c = make("integc", xs, [4.0] * len(xs))
        it = M.Integration(l, c, 2.0, 7.0); it.run()
        near("integral of 4 on [2,7] = 20", it.result(), 20.0, 1e-6)

    @case
    def differentiation_of_line():
        t, g, l, c = make("diff", xs, [3 * x + 1 for x in xs])
        before = window_names()
        M.Differentiation(l, c).run()
        _, ys = result_in_new_window(before)
        check("a result graph was created", ys is not None)
        check("derivative of 3x+1 is 3 everywhere", ys and all(abs(y - 3) < 1e-9 for y in ys), ys and ys[:5])

    @case
    def differentiation_of_parabola():
        t, g, l, c = make("diff2", xs, [x * x for x in xs])
        before = window_names()
        M.Differentiation(l, c).run()
        dx, dy = result_in_new_window(before)
        err = max(abs(y - 2 * x) for x, y in zip(dx, dy)) if dy else 1e9
        check("derivative of x^2 is 2x (central differences)", err < 1e-9, err)

    @case
    def interpolation_of_a_line():
        t, g, l, c = make("interp", xs, [2 * x - 1 for x in xs])
        for method in (0, 1, 2):
            ip = M.Interpolation(l, c, xs[0], xs[-1], method)
            ip.setOutputPoints(100); ip.run()
            ox, oy = newest_curve(l)
            err = max(abs(y - (2 * x - 1)) for x, y in zip(ox, oy))
            check("interpolation method %d keeps a straight line" % method, err < 1e-6 and len(ox) == 100,
                  (err, len(ox)))

    @case
    def smoothing_keeps_a_constant():
        t, g, l, c = make("smooth", xs, [5.0] * len(xs))
        for method in (1, 2, 3):
            s = M.SmoothFilter(l, c)
            s.setMethod(method)
            if method == 1:
                s.setSmoothPoints(2, 2); s.setPolynomOrder(3)
            else:
                s.setSmoothPoints(3)
            s.run()
            _, oy = newest_curve(l)
            # Savitzky-Golay is exact for constants up to the first and last point
            inner = oy if method != 1 else oy
            check("smoothing method %d keeps a constant" % method, all(abs(y - 5) < 1e-9 for y in inner), inner[:4])

    @case
    def savitzky_golay_keeps_a_cubic_to_the_edges():
        cub = [0.01 * x ** 3 - 0.2 * x ** 2 + x + 3 for x in xs]
        t, g, l, c = make("sgcubic", xs, cub)
        s = M.SmoothFilter(l, c); s.setMethod(1); s.setSmoothPoints(3, 3); s.setPolynomOrder(3); s.run()
        _, oy = newest_curve(l)
        err = max(abs(a - b) for a, b in zip(oy, cub))
        check("a cubic passes the order-3 filter unchanged, edges included", err < 1e-8, err)

    @case
    def smoothing_reduces_noise():
        import random
        random.seed(3)
        noisy = [math.sin(x / 3) + random.gauss(0, 0.2) for x in xs]
        t, g, l, c = make("smooth2", xs, noisy)
        s = M.SmoothFilter(l, c); s.setMethod(3); s.setSmoothPoints(5); s.run()
        _, oy = newest_curve(l)
        def rough(v): return sum((v[i + 1] - v[i]) ** 2 for i in range(len(v) - 1))
        check("the moving average is smoother than the data", rough(oy) < rough(noisy), (rough(oy), rough(noisy)))

    @case
    def fft_finds_the_frequency():
        n, fs, f0 = 256, 256.0, 16.0
        tx = [i / fs for i in range(n)]
        t, g, l, c = make("sine16", tx, [math.sin(2 * math.pi * f0 * x) for x in tx])
        before = window_names()
        fft = M.FFT(l, c); fft.setSampling(1.0 / fs)  # the sampling interval, not the rate
        fft.run()
        fx, fy = result_in_new_window(before)
        check("FFT result graph was created", fy is not None, [(w.name(), type(w).__name__) for w in M.app.windows() if w.name() not in before])
        if fy is None:
            return
        peak = max(range(len(fy)), key=lambda i: abs(fy[i]))
        near("frequency of the largest peak", fx[peak], f0, 1e-6)

    @case
    def fft_filter_low_pass_removes_the_high_frequency():
        n, fs = 256, 256.0
        tx = [i / fs for i in range(n)]
        sig = [math.sin(2 * math.pi * 4 * x) + math.sin(2 * math.pi * 60 * x) for x in tx]
        t, g, l, c = make("fftf", tx, sig)
        flt = M.FFTFilter(l, c); flt.setFilterType(M.FFTFilter.FilterType.LowPass); flt.setCutoff(20.0); flt.run()
        _, oy = newest_curve(l)
        want = [math.sin(2 * math.pi * 4 * x) for x in tx]
        err = max(abs(a - b) for a, b in zip(oy[8:-8], want[8:-8]))
        check("low pass keeps the 4 Hz wave, drops the 60 Hz one", err < 0.1, err)


start(tests, lang=None)
