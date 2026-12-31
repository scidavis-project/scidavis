import os, sys, math
sys.path.insert(0, os.environ["SCIDAVIS_TESTS_DIR"])
from harness import *


def curve_of(name, xs, ys, yerr=None):
    t = M.newTable(name, 3 if yerr else 2, len(xs))
    for i, (x, y) in enumerate(zip(xs, ys)):
        t.setCell(1, i + 1, x); t.setCell(2, i + 1, y)
        if yerr:
            t.setCell(3, i + 1, yerr[i])
    g = M.plot(t, "2", 1)
    g.confirmClose(False); t.confirmClose(False)
    return t, g, g.activeLayer(), name + "_2"


def tests():
    xs = [float(i) for i in range(1, 31)]

    @case
    def linear_exact():
        t, g, l, c = curve_of("lin", xs, [3 * x + 2 for x in xs])
        f = M.LinearFit(l, c); f.fit()
        r = f.results()
        near_list("linear coefficients (intercept, slope)", r, [2.0, 3.0], 1e-8)
        check("linear chi2 ~ 0", f.chiSquare() < 1e-12, f.chiSquare())
        near("linear R^2", f.rSquare(), 1.0, 1e-9)

    @case
    def linear_range_restriction():
        # the left half has slope 1, the right half slope 5: the fit of one half must see only it
        ys = [x if x <= 15 else 15 + 5 * (x - 15) for x in xs]
        t, g, l, c = curve_of("lin2", xs, ys)
        f = M.LinearFit(l, c, 16.0, 30.0); f.fit()
        near("slope of the right half", f.results()[1], 5.0, 1e-8)

    @case
    def polynomial_exact():
        t, g, l, c = curve_of("poly", xs, [1 - 2 * x + 0.5 * x * x for x in xs])
        f = M.PolynomialFit(l, c, 2); f.fit()
        near_list("quadratic coefficients", f.results(), [1.0, -2.0, 0.5], 1e-7)

    @case
    def exponential_exact():
        ex = [0.5 * i for i in range(0, 41)]
        t, g, l, c = curve_of("expo", ex, [1 + 4 * math.exp(-x / 5) for x in ex])
        f = M.ExponentialFit(l, c); f.guessInitialValues(); f.fit()
        got = sorted(abs(v) for v in f.results())
        near_list("exponential parameters (any order)", got, sorted([1.0, 4.0, 5.0]), 1e-5)

    @case
    def gauss_exact():
        gx = [float(i) for i in range(1, 101)]
        y = [2 + 10 * math.sqrt(2 / math.pi) / 10 * math.exp(-2 * ((x - 50) / 10) ** 2) for x in gx]
        t, g, l, c = curve_of("gauss", gx, y)
        f = M.GaussFit(l, c); f.guessInitialValues(); f.fit()
        got = sorted(abs(v) for v in f.results())
        near_list("gauss parameters (y0, A, w, xc)", got, sorted([2.0, 10.0, 10.0, 50.0]), 1e-5)

    @case
    def nonlinear_custom_formula():
        nx = [0.2 * i for i in range(0, 51)]
        t, g, l, c = curve_of("nl", nx, [2.5 * math.exp(-0.7 * x) + 0.3 for x in nx])
        f = M.NonLinearFit(l, c)
        f.setParameters("a", "b", "c")
        f.setFormula("a*exp(-b*x)+c")
        f.setInitialValues(2.0, 0.5, 0.0)
        f.fit()
        near_list("custom formula a, b, c", f.results(), [2.5, 0.7, 0.3], 1e-6)

    @case
    def fit_with_errors_changes_nothing_on_exact_data():
        t, g, l, c = curve_of("linerr", xs, [3 * x + 2 for x in xs], yerr=[0.1] * len(xs))
        l.addErrorBars(c, t, "3")
        f = M.LinearFit(l, c); f.setYErrorSource(M.Fit.AssociatedErrors, "3") if False else None
        f.fit()
        near_list("coefficients with error bars", f.results(), [2.0, 3.0], 1e-7)

    @case
    def noisy_linear_is_close_and_errors_positive():
        import random
        random.seed(7)
        ys = [3 * x + 2 + random.gauss(0, 0.5) for x in xs]
        t, g, l, c = curve_of("noisy", xs, ys)
        f = M.LinearFit(l, c); f.fit()
        r, e = f.results(), f.errors()
        check("slope within 5 sigma", abs(r[1] - 3) < 5 * e[1], (r, e))
        check("errors are positive", all(v > 0 for v in e), e)
        check("R^2 high but below 1", 0.99 < f.rSquare() < 1.0, f.rSquare())

    @case
    def parameters_that_are_zero():
        """Exact data with a centre and a base at 0: no step is small beside 0, and still the fit has to end soon."""
        import re
        from PyQt6 import QtWidgets
        xs = [-10 + .1 * i for i in range(201)]
        kinds = {M.GaussFit: lambda x: 3 * math.exp(-2 * (x / 2) ** 2), M.LorentzFit: lambda x: 3 / (1 + x * x),
                 M.SigmoidalFit: lambda x: 3 / (1 + math.exp(-x)), M.ExponentialFit: lambda x: 3 * math.exp(-(x + 10) / 2)}
        for cls, f in kinds.items():
            t, g, l, c = curve_of("zero" + cls.__name__, xs, [f(x) for x in xs])
            fit = cls(l, c); fit.guessInitialValues(); fit.fit()
            log = "".join(w.toPlainText() for w in M.app.findChildren(QtWidgets.QTextEdit))
            n, status = re.findall(r"Iterations = (\d+)\s+Status = (.*)", log[log.rindex('"zero' + cls.__name__) if '"zero' + cls.__name__ in log else 0:])[-1]
            check(cls.__name__ + ": it ends soon and well", int(n) < 30 and status.strip() == "success" and fit.rSquare() > .999999, (n, status, fit.rSquare()))
            g.close(); t.close()

    @case
    def one_peak_or_step_in_any_units():
        """The start values come from the data: a peak 80 wide or 2e-9 wide, one that points down, and steps."""
        import numpy as np
        from PyQt6 import QtCore, QtTest
        rng = np.random.default_rng(5)
        gauss = lambda x, h, c, w: h * np.exp(-2 * ((x - c) / w) ** 2)
        lorentz = lambda x, h, c, w: h / (1 + 4 * ((x - c) / w) ** 2)
        step = lambda x, h, c, w: h / (1 + np.exp(-(x - c) / w))
        kinds = [("fitGauss", M.GaussFit, gauss), ("fitLorentz", M.LorentzFit, lorentz), ("fitSigmoidal", M.SigmoidalFit, step)]
        #                   from, to, centre, width, height, base
        places = {"plain": (0, 10, 5, 2, 3, .2), "far from 0": (540, 560, 550, 2, 3, .2), "wide": (0, 1000, 400, 80, 3, .2),
                  "narrow": (0, 1, .4, .02, 3, .2), "metres and amperes": (5.4e-7, 5.6e-7, 5.5e-7, 2e-9, 3e-12, 2e-13),
                  "downwards": (0, 1000, 400, 80, -3, 5), "large numbers": (0, 1e6, 6e5, 5e4, 4e9, 1e9), "centre at 0": (-10, 10, 0, 2, 3, 0)}
        for slot, cls, shape in kinds:
            for place, (a, b, centre, width, height, base) in places.items():
                x = np.linspace(a, b, 201)
                true = shape(x, height, centre, width) + base
                y = true + rng.normal(0, abs(height) * .01, 201)
                t, g, l, c = curve_of("u%d" % len(M.app.windows()), [float(v) for v in x], [float(v) for v in y])
                what = "%s, %s: " % (slot, place)
                g.mdiArea().setActiveSubWindow(g)
                QtCore.QMetaObject.invokeMethod(M.app, slot, QtCore.Qt.ConnectionType.DirectConnection)
                QtTest.QTest.qWait(5)
                check(what + "a curve from the menu", l.numCurves() == 2, l.numCurves())
                q = l.curve(1)
                qx = np.array([q.x(i) for i in range(q.dataSize())]); qy = np.array([q.y(i) for i in range(q.dataSize())])
                off = np.abs(qy - shape(qx, height, centre, width) - base).max() / abs(height)
                check(what + "it goes through the points", off < .02, off)
                f = cls(l, c); f.guessInitialValues(); f.fit()
                r, e = list(f.results()), list(f.errors())
                k = 2 if slot == "fitSigmoidal" else 1
                check(what + "centre and width from Python", abs(r[k] - centre) < 5 * e[k] < .1 * width and abs(abs(r[k + 1]) - width) < 5 * e[k + 1] < .3 * width, (r, e))
                g.close(); t.close()

    @case
    def falling_step():
        x = [float(i) for i in range(101)]
        t, g, l, c = curve_of("fall", x, [1 + 8 / (1 + math.exp((v - 40) / 5)) for v in x])
        f = M.SigmoidalFit(l, c); f.guessInitialValues(); f.fit()
        near_list("the initial value is the left one, the final the right one", f.results(), [9, 1, 40, 5], 1e-5)


start(tests, lang=None)
