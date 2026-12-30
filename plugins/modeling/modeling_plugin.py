"""2D Surface Fitting & Coupled ODE System Solver / Parameter Fitting plugin for SciDAVis 3.x.

Scriptable API:
    import modeling_plugin as mod
    mod.surface_fit(table_or_matrix, model="gauss2d", x_col="x", y_col="y", z_col="z")
    mod.solve_ode(["x", "v"], ["v", "-2*gamma*v - w0**2*x"], [1.0, 0.0], (0.0, 10.0),
                  params={"gamma": 0.15, "w0": 2.0})
    mod.fit_ode(table, "t", "x", ["x", "v"], ["v", "-2*gamma*v - w0**2*x"], [1.0, 0.0],
                params={"gamma": 0.1, "w0": 1.8}, fit_params=["gamma", "w0"])
"""
import ast
import math

import numpy as np
from PyQt6 import QtCore, QtGui, QtWidgets

import scidavisPluginMath as pm
import scidavisPlugins as sp
import scidavisPluginUi as ui
import scidavisTables as st

try:
    from scipy import integrate as _integrate
    HAS_SCIPY = True
except Exception:
    _integrate = None
    HAS_SCIPY = False

T, N = sp.translator(__file__), sp.mark

# ---- Safe AST Expression Evaluator ----------------------------------------------------------------------
_SAFE_FUNCS = {
    "sin": np.sin, "cos": np.cos, "tan": np.tan,
    "arcsin": np.arcsin, "arccos": np.arccos, "arctan": np.arctan, "arctan2": np.arctan2,
    "sinh": np.sinh, "cosh": np.cosh, "tanh": np.tanh,
    "exp": np.exp, "log": np.log, "log10": np.log10, "log2": np.log2,
    "sqrt": np.sqrt, "abs": np.abs, "power": np.power,
    "minimum": np.minimum, "maximum": np.maximum, "clip": np.clip, "where": np.where,
    "heaviside": np.heaviside,
}
_SAFE_CONSTS = {"pi": math.pi, "e": math.e}
_BIN_OPS = {
    ast.Add: lambda a, b: a + b,
    ast.Sub: lambda a, b: a - b,
    ast.Mult: lambda a, b: a * b,
    ast.Div: lambda a, b: a / b,
    ast.Pow: lambda a, b: a ** b,
    ast.Mod: lambda a, b: a % b,
}
_UNARY_OPS = {
    ast.UAdd: lambda a: +a,
    ast.USub: lambda a: -a,
}


def _compile_safe_expr(expr, allowed_names):
    """Compile a mathematical expression via strict AST validation (no raw eval)."""
    src = (expr or "").strip().replace("^", "**")
    if not src:
        raise ValueError(T("Expression cannot be empty."))
    try:
        tree = ast.parse(src, mode="eval")
    except SyntaxError as exc:
        raise ValueError(T("Invalid expression syntax: %s", str(exc)))

    allowed = set(allowed_names) | set(_SAFE_CONSTS.keys())

    def _validate(node):
        if isinstance(node, ast.Expression):
            _validate(node.body)
        elif isinstance(node, ast.Constant):
            if not isinstance(node.value, (int, float)):
                raise ValueError(T("Only numeric constants are allowed in expressions."))
        elif isinstance(node, ast.Name):
            if node.id not in allowed:
                raise ValueError(T("Unknown symbol '%s' in expression.", node.id))
        elif isinstance(node, ast.BinOp):
            if type(node.op) not in _BIN_OPS:
                raise ValueError(T("Unsupported operator in expression."))
            _validate(node.left)
            _validate(node.right)
        elif isinstance(node, ast.UnaryOp):
            if type(node.op) not in _UNARY_OPS:
                raise ValueError(T("Unsupported unary operator in expression."))
            _validate(node.operand)
        elif isinstance(node, ast.Call):
            if not isinstance(node.func, ast.Name) or node.func.id not in _SAFE_FUNCS:
                raise ValueError(T("Unsupported function call in expression."))
            if node.keywords:
                raise ValueError(T("Keyword arguments are not supported in expressions."))
            for arg in node.args:
                _validate(arg)
        else:
            raise ValueError(T("Unsupported syntax element in expression."))

    _validate(tree)

    def _eval_node(node, env):
        if isinstance(node, ast.Expression):
            return _eval_node(node.body, env)
        if isinstance(node, ast.Constant):
            return float(node.value)
        if isinstance(node, ast.Name):
            return env[node.id] if node.id in env else _SAFE_CONSTS[node.id]
        if isinstance(node, ast.BinOp):
            return _BIN_OPS[type(node.op)](_eval_node(node.left, env), _eval_node(node.right, env))
        if isinstance(node, ast.UnaryOp):
            return _UNARY_OPS[type(node.op)](_eval_node(node.operand, env))
        if isinstance(node, ast.Call):
            fn = _SAFE_FUNCS[node.func.id]
            args = [_eval_node(a, env) for a in node.args]
            return fn(*args)
        raise ValueError(T("Unsupported syntax element in expression."))

    return lambda env: _eval_node(tree, env)


# ---- 2D Surface Fitting ---------------------------------------------------------------------------------
def _read_surface_data(source, x_col=None, y_col=None, z_col=None, err_col=None):
    """Extract (x, y, z, sigma, meta) from a SciDAVis Matrix or XYZ Table."""
    is_matrix = hasattr(source, "numRows") and hasattr(source, "xStart") and hasattr(source, "cell") and not hasattr(source, "names")
    if is_matrix:
        nr, nc = int(source.numRows()), int(source.numCols())
        if nr < 2 or nc < 2:
            raise ValueError(T("Matrix needs at least 2x2 cells for 2D surface fitting."))
        xs = np.linspace(float(source.xStart()), float(source.xEnd()), nc)
        ys = np.linspace(float(source.yStart()), float(source.yEnd()), nr)
        XX, YY = np.meshgrid(xs, ys)
        Z = np.empty((nr, nc), dtype=float)
        for r in range(nr):
            for c in range(nc):
                Z[r, c] = float(source.cell(r + 1, c + 1))
        mask = np.isfinite(Z)
        return (
            XX[mask], YY[mask], Z[mask], None,
            {"is_matrix": True, "name": source.name(), "nr": nr, "nc": nc,
             "x0": float(source.xStart()), "x1": float(source.xEnd()),
             "y0": float(source.yStart()), "y1": float(source.yEnd()),
             "XX": XX, "YY": YY, "Z": Z},
        )

    # Table XYZ
    if not (x_col and y_col and z_col):
        num_cols = [n for n in source.names() if source.column(n).columnMode() == "Numeric"]
        if len(num_cols) < 3:
            raise ValueError(T("Select X, Y, and Z numeric columns for 2D surface fitting."))
        x_col, y_col, z_col = num_cols[0], num_cols[1], num_cols[2]
    out_mask = source.excluded()
    cx = st.read_column(source, x_col)
    cy = st.read_column(source, y_col)
    cz = st.read_column(source, z_col)
    xv = np.where(cx.masked | out_mask, math.nan, cx.values)
    yv = np.where(cy.masked | out_mask, math.nan, cy.values)
    zv = np.where(cz.masked | out_mask, math.nan, cz.values)
    valid = np.isfinite(xv) & np.isfinite(yv) & np.isfinite(zv)
    sig = None
    if err_col:
        ce = st.read_column(source, err_col)
        ev = np.where(ce.masked | out_mask, math.nan, ce.values)
        valid &= np.isfinite(ev) & (ev > 0.0)
        sig = ev[valid]
    if int(np.sum(valid)) < 4:
        raise ValueError(T("Need at least 4 valid XYZ points for 2D surface fitting."))
    return (
        xv[valid], yv[valid], zv[valid], sig,
        {"is_matrix": False, "name": source.name(), "x_col": x_col, "y_col": y_col, "z_col": z_col},
    )


def _surface_model_spec(model, x, y, z, custom_expr="", param_names=None, p0=None):
    """Return (param_names, fn(xy, *p), default_p0)."""
    zmin, zmax = float(np.min(z)), float(np.max(z))
    z0_est = float(np.percentile(z, 10.0))
    peak_idx = int(np.argmax(np.abs(z - z0_est)))
    amp_est = float(z[peak_idx] - z0_est) or (zmax - zmin) or 1.0
    x0_est, y0_est = float(x[peak_idx]), float(y[peak_idx])
    sx_est = float(np.std(x)) * 0.4 or 1.0      # no absolute least value: x may be in metres
    sy_est = float(np.std(y)) * 0.4 or 1.0

    if model == "gauss2d":
        names = ["z0", "A", "x0", "y0", "sx", "sy"]
        def fn(xy, z0, A, x0, y0, sx, sy):
            X, Y = xy
            return z0 + A * np.exp(-0.5 * (((X - x0) / sx) ** 2 + ((Y - y0) / sy) ** 2))
        guess = [z0_est, amp_est, x0_est, y0_est, sx_est, sy_est]
    elif model == "gauss2d_rot":
        names = ["z0", "A", "x0", "y0", "sx", "sy", "theta"]
        def fn(xy, z0, A, x0, y0, sx, sy, theta):
            X, Y = xy
            ct, st_ = np.cos(theta), np.sin(theta)
            xr = (X - x0) * ct + (Y - y0) * st_
            yr = -(X - x0) * st_ + (Y - y0) * ct
            return z0 + A * np.exp(-0.5 * ((xr / sx) ** 2 + (yr / sy) ** 2))
        # the angle of a round peak is not defined, so the start is the ellipse of the data above a third
        angle = 0.0
        w = np.clip(np.abs(z - z0_est) / abs(amp_est) - 0.3, 0.0, None)
        if int(np.sum(w > 0)) >= 3:
            dx, dy = x - np.average(x, weights=w), y - np.average(y, weights=w)
            cxx, cyy, cxy = (float(np.average(q, weights=w)) for q in (dx * dx, dy * dy, dx * dy))
            half, mid = math.hypot(0.5 * (cxx - cyy), cxy), 0.5 * (cxx + cyy)
            if mid - half > 1e-6 * mid:
                sx_est, sy_est = 1.5 * math.sqrt(mid + half), 1.5 * math.sqrt(mid - half)
                angle = 0.5 * math.atan2(2 * cxy, cxx - cyy)
        guess = [z0_est, amp_est, x0_est, y0_est, sx_est, sy_est, angle]
    elif model == "lorentz2d":
        names = ["z0", "A", "x0", "y0", "wx", "wy"]
        def fn(xy, z0, A, x0, y0, wx, wy):
            X, Y = xy
            return z0 + A / (1.0 + ((X - x0) / wx) ** 2 + ((Y - y0) / wy) ** 2)
        guess = [z0_est, amp_est, x0_est, y0_est, sx_est, sy_est]
    elif model == "plane":
        names = ["c0", "cx", "cy"]
        def fn(xy, c0, cx, cy):
            X, Y = xy
            return c0 + cx * X + cy * Y
        A_lin = np.column_stack([np.ones_like(x), x, y])
        guess = [float(v) for v in np.linalg.lstsq(A_lin, z, rcond=None)[0]]
    elif model == "quad2d":
        names = ["c0", "cx", "cy", "cxx", "cxy", "cyy"]
        def fn(xy, c0, cx, cy, cxx, cxy, cyy):
            X, Y = xy
            return c0 + cx * X + cy * Y + cxx * X * X + cxy * X * Y + cyy * Y * Y
        A_lin = np.column_stack([np.ones_like(x), x, y, x * x, x * y, y * y])
        guess = [float(v) for v in np.linalg.lstsq(A_lin, z, rcond=None)[0]]
    elif model == "custom":
        names = [p.strip() for p in (param_names or []) if p.strip()]
        if not names:
            raise ValueError(T("Specify parameter names for custom 2D formula."))
        ev = _compile_safe_expr(custom_expr, ["x", "y"] + names)
        def fn(xy, *params):
            env = {"x": xy[0], "y": xy[1]}
            for nm, val in zip(names, params):
                env[nm] = val
            res = ev(env)
            return np.broadcast_to(np.asarray(res, dtype=float), np.asarray(xy[0]).shape)
        guess = [1.0] * len(names)
    else:
        raise ValueError(T("Unknown 2D surface model: %s", str(model)))

    if p0 is not None and len(p0) == len(names):
        guess = [float(v) for v in p0]
    return names, fn, guess


class _SurfaceModel:
    """fn((x, y), *p) as the model of pm.fit_surface_2d"""

    def __init__(self, names, fn):
        self._names, self._fn = names, fn

    def names(self):
        return list(self._names)

    def __call__(self, x, y, **p):
        with np.errstate(all="ignore"):
            return self._fn((x, y), *[p[n] for n in self._names])


def surface_fit(source, model="gauss2d", x_col=None, y_col=None, z_col=None, err_col=None,
                custom_expr="", param_names=None, p0=None, grid_n=36, make_outputs=True):
    """Fit a 2D surface z = f(x, y) to a Matrix or XYZ Table."""
    if not HAS_SCIPY:
        raise RuntimeError(T("SciPy is required for 2D surface fitting."))
    x, y, z, sig, meta = _read_surface_data(source, x_col, y_col, z_col, err_col)
    names, fn, guess = _surface_model_spec(model, x, y, z, custom_expr, param_names, p0)
    if len(x) < len(names):
        raise ValueError(T("Not enough data points (%d) for %d parameters.", len(x), len(names)))

    fit = pm.fit_surface_2d(_SurfaceModel(names, fn), x, y, z,
                            [{"name": nm, "value": v} for nm, v in zip(names, guess)], err=sig)
    if not fit.converged:
        raise RuntimeError(fit.message)
    popt, perr = fit.values.copy(), np.where(np.isfinite(fit.errors), fit.errors, math.nan)
    for i, nm in enumerate(names if model != "custom" else ()):
        if nm in ("sx", "sy", "wx", "wy"):
            popt[i] = abs(popt[i])      # only the square is in the formula
        elif nm == "theta":
            popt[i] = math.remainder(popt[i], math.pi)
    z_fit = np.asarray(fn((x, y), *popt), dtype=float)
    resid = z - z_fit
    n = len(z)
    p = len(names)
    ss_res = float(np.sum(resid ** 2))
    ss_tot = float(np.sum((z - np.mean(z)) ** 2))
    r2 = 1.0 - ss_res / ss_tot if ss_tot > 0.0 else 1.0
    adj_r2 = 1.0 - (1.0 - r2) * (n - 1) / max(1, n - p)
    rmse = math.sqrt(ss_res / max(1, n))
    dof = max(1, n - p)
    chi2_red = float(np.sum((resid / sig) ** 2)) / dof if sig is not None else ss_res / dof

    out = {
        "model": model, "param_names": names, "params": {nm: float(v) for nm, v in zip(names, popt)},
        "errors": {nm: float(e) for nm, e in zip(names, perr)},
        "r2": r2, "adj_r2": adj_r2, "rmse": rmse, "chi2_red": chi2_red, "n": n,
    }

    if make_outputs:
        import __main__
        base = meta["name"]
        out["params_table"] = st.make_table(f"{base}-SurfParams", [
            st.Column("Parameter", "t", names, role="X"),
            st.Column("Value", "n", np.asarray(popt, float), role="Y"),
            st.Column("StdError", "n", np.asarray(perr, float), role="yErr"),
        ])

        if meta["is_matrix"]:
            nr, nc = meta["nr"], meta["nc"]
            Zf = np.asarray(fn((meta["XX"], meta["YY"]), *popt), dtype=float)
            Zr = meta["Z"] - Zf
            x0, x1, y0, y1 = meta["x0"], meta["x1"], meta["y0"], meta["y1"]
        else:
            nr = nc = max(10, int(grid_n))
            x0, x1 = float(np.min(x)), float(np.max(x))
            y0, y1 = float(np.min(y)), float(np.max(y))
            if x1 <= x0:
                x1 = x0 + 1.0
            if y1 <= y0:
                y1 = y0 + 1.0
            XX, YY = np.meshgrid(np.linspace(x0, x1, nc), np.linspace(y0, y1, nr))
            Zf = np.asarray(fn((XX, YY), *popt), dtype=float)
            Zr = None
            out["xyz_table"] = st.make_table(f"{base}-SurfFitXYZ", [
                st.Column("x", "n", x, role="X"),
                st.Column("y", "n", y, role="Y"),
                st.Column("z_obs", "n", z, role="Y"),
                st.Column("z_fit", "n", z_fit, role="Y"),
                st.Column("residual", "n", resid, role="Y"),
            ])

        fit_mat = __main__.app.newMatrix(f"{base}-SurfFit", nr, nc)
        fit_mat.setCoordinates(x0, x1, y0, y1)
        for r in range(nr):
            for c in range(nc):
                fit_mat.setCell(r + 1, c + 1, float(Zf[r, c]))
        out["fit_matrix"] = fit_mat
        out["plot"] = __main__.app.plotColorMap(fit_mat)

        if Zr is not None:
            res_mat = __main__.app.newMatrix(f"{base}-SurfResid", nr, nc)
            res_mat.setCoordinates(x0, x1, y0, y1)
            for r in range(nr):
                for c in range(nc):
                    v = float(Zr[r, c])
                    res_mat.setCell(r + 1, c + 1, v if math.isfinite(v) else 0.0)
            out["resid_matrix"] = res_mat

    return out


# ---- Coupled ODE System Solver & Parameter Fitting ------------------------------------------------------
ODE_PRESETS = {
    "decay": {
        "label": "Exponential Decay",
        "states": ["y"],
        "rhs": ["-k * y"],
        "y0": [10.0],
        "t_span": (0.0, 5.0),
        "params": {"k": 0.6},
    },
    "oscillator": {
        "label": "Damped Harmonic Oscillator",
        "states": ["x", "v"],
        "rhs": ["v", "-2*gamma*v - omega0**2 * x"],
        "y0": [1.0, 0.0],
        "t_span": (0.0, 15.0),
        "params": {"gamma": 0.15, "omega0": 2.0},
    },
    "lotka_volterra": {
        "label": "Lotka-Volterra (Predator-Prey)",
        "states": ["x", "y"],
        "rhs": ["a*x - b*x*y", "d*x*y - c*y"],
        "y0": [10.0, 5.0],
        "t_span": (0.0, 25.0),
        "params": {"a": 1.1, "b": 0.4, "c": 0.4, "d": 0.1},
    },
    "sir": {
        "label": "SIR Epidemic Model",
        "states": ["S", "I", "R"],
        "rhs": ["-beta*S*I/N", "beta*S*I/N - gamma*I", "gamma*I"],
        "y0": [990.0, 10.0, 0.0],
        "t_span": (0.0, 60.0),
        "params": {"beta": 0.35, "gamma": 0.1, "N": 1000.0},
    },
    "kinetics": {
        "label": "Consecutive Chemical Kinetics (A -> B -> C)",
        "states": ["A", "B", "C"],
        "rhs": ["-k1*A", "k1*A - k2*B", "k2*B"],
        "y0": [1.0, 0.0, 0.0],
        "t_span": (0.0, 10.0),
        "params": {"k1": 0.8, "k2": 0.3},
    },
}


def _parse_kv_params(text):
    """Parse 'k=0.6, gamma=0.15' into dict[str, float]."""
    out = {}
    for chunk in (text or "").replace("\n", ",").split(","):
        chunk = chunk.strip()
        if not chunk:
            continue
        if "=" not in chunk:
            raise ValueError(T("Parameter entry must be 'name = value': %s", chunk))
        k, v = chunk.split("=", 1)
        out[k.strip()] = float(v.strip())
    return out


def _integrate_ode(rhs, t_span, y0, t_eval, method, rtol, peak=None):
    """(solution of solve_ivp, sizes of the states). The absolute error is a part of the size of each state:
    a fixed number would be greater than a concentration of 1e-12 or a length of 1e-9."""
    y0 = np.asarray(y0, dtype=float)
    known = peak is not None
    if not known:
        peak = np.where(y0 != 0.0, np.abs(y0), float(np.max(np.abs(y0))) or 1.0)
    for _ in range(3):
        sol = _integrate.solve_ivp(rhs, t_span, y0, t_eval=t_eval, method=method, rtol=rtol, atol=1e-2 * rtol * peak)
        if known or not sol.success or sol.y.size == 0:
            break
        real = np.max(np.abs(sol.y), axis=1)
        real = np.where(real > 0.0, real, peak)
        if np.all(peak <= 10.0 * real):
            break
        peak = np.minimum(peak, real)
    return sol, peak


def solve_ode(states, rhs_exprs, y0, t_span, params=None, n_points=200, method="RK45",
              make_outputs=True, name="ODESolution"):
    """Numerically integrate a coupled ODE system dy/dt = f(t, y; params)."""
    if not HAS_SCIPY:
        raise RuntimeError(T("SciPy is required for ODE integration."))
    states = [s.strip() for s in states if s.strip()]
    rhs_exprs = [e.strip() for e in rhs_exprs if e.strip()]
    if not states or len(states) != len(rhs_exprs) or len(states) != len(y0):
        raise ValueError(T("States, RHS equations, and initial conditions must have the same length."))
    params = dict(params or {})
    allowed = ["t"] + states + list(params.keys())
    compiled = [_compile_safe_expr(expr, allowed) for expr in rhs_exprs]

    def rhs(t, y):
        env = dict(params)
        env["t"] = float(t)
        for nm, val in zip(states, y):
            env[nm] = float(val)
        return [float(fn(env)) for fn in compiled]

    t0, t1 = float(t_span[0]), float(t_span[1])
    t_eval = np.linspace(t0, t1, max(2, int(n_points)))
    sol, _ = _integrate_ode(rhs, (t0, t1), [float(v) for v in y0], t_eval, method, 1e-7)
    if not sol.success:
        raise RuntimeError(T("ODE solver failed: %s", sol.message))

    out = {"t": sol.t, "y": sol.y, "states": states, "method": method, "nfev": int(sol.nfev)}
    if make_outputs:
        import __main__
        cols = [st.Column("t", "n", sol.t, role="X")]
        for i, nm in enumerate(states):
            cols.append(st.Column(nm, "n", sol.y[i], role="Y"))
        tbl = st.make_table(name, cols)
        out["table"] = tbl
        ml = __main__.app.plot(tbl, tuple(states), 0)
        if ml and ml.activeLayer():
            ml.activeLayer().setTitle(f"ODE ({method}): {', '.join(states)}")
            ml.activeLayer().setXTitle("t")
            ml.activeLayer().replot()
        out["plot"] = ml
    return out


def fit_ode(table, t_col, obs_cols, states, rhs_exprs, y0, params, fit_params,
            method="RK45", bounds=None, make_outputs=True):
    """Fit selected ODE parameters to experimental columns in a SciDAVis Table."""
    if not HAS_SCIPY:
        raise RuntimeError(T("SciPy is required for ODE parameter fitting."))
    states = [s.strip() for s in states if s.strip()]
    rhs_exprs = [e.strip() for e in rhs_exprs if e.strip()]
    fit_params = [p.strip() for p in fit_params if p.strip()]
    if not fit_params:
        raise ValueError(T("Specify at least one parameter to fit."))
    params = dict(params or {})
    for fp in fit_params:
        if fp not in params:
            raise ValueError(T("Fit parameter '%s' is not defined in parameters.", fp))

    if isinstance(obs_cols, str):
        obs_map = {states[0]: obs_cols}
    else:
        obs_map = dict(obs_cols)
    for st_name in obs_map:
        if st_name not in states:
            raise ValueError(T("Observed state '%s' is not in the ODE system.", st_name))

    out_mask = table.excluded()
    ct = st.read_column(table, t_col)
    t_raw = np.where(ct.masked | out_mask, math.nan, ct.values)
    obs_raw = {}
    valid = np.isfinite(t_raw)
    for st_name, cname in obs_map.items():
        c = st.read_column(table, cname)
        arr = np.where(c.masked | out_mask, math.nan, c.values)
        obs_raw[st_name] = arr
        valid &= np.isfinite(arr)

    order = np.argsort(t_raw[valid])
    t_obs = t_raw[valid][order]
    if len(t_obs) < max(4, len(fit_params) + 1):
        raise ValueError(T("Not enough valid observations to fit ODE parameters."))
    y_obs = {st_name: arr[valid][order] for st_name, arr in obs_raw.items()}
    obs_indices = {st_name: states.index(st_name) for st_name in obs_map}

    allowed = ["t"] + states + list(params.keys())
    compiled = [_compile_safe_expr(expr, allowed) for expr in rhs_exprs]
    y0_vec = [float(v) for v in y0]
    t_span = (float(t_obs[0]), float(t_obs[-1]))
    y_all = np.concatenate([y_obs[st_name] for st_name in obs_map])
    ss_tot = float(np.sum((y_all - np.mean(y_all)) ** 2))
    size = math.sqrt(ss_tot) or float(np.linalg.norm(y_all)) or 1.0
    peak = None     # the sizes of the states, the same for all parameters: the error must not jump

    def _simulate(theta, t_grid):
        nonlocal peak
        env_base = dict(params)
        for nm, val in zip(fit_params, theta):
            env_base[nm] = float(val)
        def rhs(t, y):
            env = dict(env_base)
            env["t"] = float(t)
            for nm, val in zip(states, y):
                env[nm] = float(val)
            return [float(fn(env)) for fn in compiled]
        sol, sizes = _integrate_ode(rhs, t_span, y0_vec, t_grid, method, 1e-7, peak)
        if peak is None and sol.success:
            peak = sizes
        if not sol.success or sol.y.shape[1] != len(t_grid):
            return None
        return sol.y

    def residuals(theta):
        sim = _simulate(theta, t_obs)
        if sim is None:
            return np.full(len(t_obs) * len(obs_map), 1e3 * size, dtype=float)
        parts = []
        for st_name in obs_map:
            parts.append(sim[obs_indices[st_name]] - y_obs[st_name])
        return np.concatenate(parts)

    x0 = np.array([float(params[nm]) for nm in fit_params], dtype=float)
    lo, hi = (np.broadcast_to(np.asarray(b, dtype=float), x0.shape)
              for b in (bounds if bounds is not None else (-np.inf, np.inf)))
    res = pm.solve_least_squares(residuals, x0, lo, hi, size, noisy=True)
    popt = res.x
    rvec = res.fun
    n_obs = len(rvec)
    p = len(fit_params)
    ss_res = float(np.sum(rvec ** 2))
    r2 = 1.0 - ss_res / ss_tot if ss_tot > 0.0 else 1.0
    rmse = math.sqrt(ss_res / max(1, n_obs))

    # Parameter standard errors from Jacobian (J^T J)^-1 * s^2
    cov, singular = pm.covariance(res.jac)
    perr = np.full(p, math.nan) if singular else np.sqrt(np.diag(cov) * ss_res / max(1, n_obs - p))

    fitted_params = dict(params)
    for nm, val in zip(fit_params, popt):
        fitted_params[nm] = float(val)

    sim_obs = _simulate(popt, t_obs)
    out = {
        "fit_params": fit_params,
        "params": {nm: float(v) for nm, v in zip(fit_params, popt)},
        "errors": {nm: float(e) for nm, e in zip(fit_params, perr)},
        "all_params": fitted_params,
        "r2": r2, "rmse": rmse, "n": n_obs, "success": bool(res.success),
    }

    if make_outputs:
        import __main__
        base = table.name()
        out["params_table"] = st.make_table(f"{base}-ODEParams", [
            st.Column("Parameter", "t", fit_params, role="X"),
            st.Column("Value", "n", np.asarray(popt, float), role="Y"),
            st.Column("StdError", "n", np.asarray(perr, float), role="yErr"),
        ])

        t_dense = np.linspace(t_span[0], t_span[1], max(150, len(t_obs) * 4))
        sim_dense = _simulate(popt, t_dense)
        fit_cols = [st.Column("t", "n", t_obs, role="X")]
        for st_name in obs_map:
            idx = obs_indices[st_name]
            fit_cols.append(st.Column(f"{st_name}_obs", "n", y_obs[st_name], role="Y"))
            fit_cols.append(st.Column(f"{st_name}_fit", "n", sim_obs[idx], role="Y"))
            fit_cols.append(st.Column(f"{st_name}_resid", "n", y_obs[st_name] - sim_obs[idx], role="Y"))
        out["fit_table"] = st.make_table(f"{base}-ODEFit", fit_cols)

        curve_cols = [st.Column("t", "n", t_dense, role="X")]
        for i, nm in enumerate(states):
            curve_cols.append(st.Column(nm, "n", sim_dense[i], role="Y"))
        curve_tbl = st.make_table(f"{base}-ODECurve", curve_cols)
        out["curve_table"] = curve_tbl

        ml = __main__.app.newGraph(f"{base}-ODEFitPlot")
        layer = ml.activeLayer()
        palette = ["#1f77b4", "#d62728", "#2ca02c", "#9467bd"]
        for k, st_name in enumerate(obs_map):
            col = QtGui.QColor(palette[k % len(palette)])
            layer.insertCurve(out["fit_table"], "t", f"{st_name}_obs", 1)  # Scatter
            c_obs = layer.curve(layer.numCurves() - 1)
            if c_obs is not None:
                c_obs.setSymbolLook(6, col)
            layer.insertCurve(curve_tbl, "t", st_name, 0)  # Smooth ODE Line
            c_fit = layer.curve(layer.numCurves() - 1)
            if c_fit is not None:
                c_fit.setPen(QtGui.QPen(col, 2.0))
        layer.setTitle(f"ODE Fit (R^2 = {r2:.5f})")
        layer.setXTitle(t_col)
        layer.replot()
        out["plot"] = ml

    return out


# ---- Tabbed Dialog --------------------------------------------------------------------------------------
class ModelingDialog(QtWidgets.QDialog):
    def __init__(self, parent=None):
        super().__init__(parent)
        self.setObjectName("ModelingDialog")
        self.setWindowTitle(T("2D Surface Fit & ODE Modeling"))
        self.resize(680, 620)
        lay = QtWidgets.QVBoxLayout(self)

        self.tabs = QtWidgets.QTabWidget()
        lay.addWidget(self.tabs, 1)

        # ---- Tab 1: 2D Surface Fit ----
        s_tab = QtWidgets.QWidget()
        sl = QtWidgets.QVBoxLayout(s_tab)
        sf = QtWidgets.QFormLayout()

        self.surf_src = QtWidgets.QComboBox()
        self.surf_x = QtWidgets.QComboBox()
        self.surf_y = QtWidgets.QComboBox()
        self.surf_z = QtWidgets.QComboBox()
        self.surf_model = QtWidgets.QComboBox()
        self.surf_model.addItem(T("2D Gaussian"), "gauss2d")
        self.surf_model.addItem(T("2D Rotated Elliptical Gaussian"), "gauss2d_rot")
        self.surf_model.addItem(T("2D Lorentzian"), "lorentz2d")
        self.surf_model.addItem(T("2D Plane (Linear)"), "plane")
        self.surf_model.addItem(T("2D Quadratic Surface"), "quad2d")
        self.surf_model.addItem(T("Custom Formula z = f(x, y)"), "custom")
        self.surf_expr = QtWidgets.QLineEdit("a * exp(-((x-x0)**2 + (y-y0)**2)/s**2) + z0")
        self.surf_pnames = QtWidgets.QLineEdit("a, x0, y0, s, z0")
        self.surf_p0 = QtWidgets.QLineEdit("1.0, 0.0, 0.0, 1.0, 0.0")
        self.surf_grid = QtWidgets.QSpinBox()
        self.surf_grid.setRange(10, 150)
        self.surf_grid.setValue(36)

        sf.addRow(T("Data source (Table or Matrix)"), self.surf_src)
        sf.addRow(T("X column (XYZ table)"), self.surf_x)
        sf.addRow(T("Y column (XYZ table)"), self.surf_y)
        sf.addRow(T("Z column (XYZ table)"), self.surf_z)
        sf.addRow(T("Surface model"), self.surf_model)
        sf.addRow(T("Custom expression"), self.surf_expr)
        sf.addRow(T("Custom parameters"), self.surf_pnames)
        sf.addRow(T("Initial guesses (optional)"), self.surf_p0)
        sf.addRow(T("Output grid resolution"), self.surf_grid)
        sl.addLayout(sf)
        sl.addStretch()
        self.tabs.addTab(s_tab, T("2D Surface Fit"))

        # ---- Tab 2: ODE Solver & Fit ----
        o_tab = QtWidgets.QWidget()
        ol = QtWidgets.QVBoxLayout(o_tab)
        of = QtWidgets.QFormLayout()

        self.ode_preset = QtWidgets.QComboBox()
        for key, spec in ODE_PRESETS.items():
            self.ode_preset.addItem(spec["label"], key)
        self.ode_states = QtWidgets.QLineEdit()
        self.ode_rhs = QtWidgets.QPlainTextEdit()
        self.ode_rhs.setMaximumHeight(85)
        self.ode_y0 = QtWidgets.QLineEdit()
        self.ode_params = QtWidgets.QLineEdit()
        self.ode_method = QtWidgets.QComboBox()
        self.ode_method.addItems(["RK45", "DOP853", "Radau", "BDF"])

        trange = QtWidgets.QHBoxLayout()
        self.ode_t0 = ui.NumberBox(0.0)
        self.ode_t1 = ui.NumberBox(10.0)
        self.ode_npts = QtWidgets.QSpinBox()
        self.ode_npts.setRange(10, 5000); self.ode_npts.setValue(200)
        trange.addWidget(QtWidgets.QLabel("t0:")); trange.addWidget(self.ode_t0)
        trange.addWidget(QtWidgets.QLabel("t1:")); trange.addWidget(self.ode_t1)
        trange.addWidget(QtWidgets.QLabel("N:")); trange.addWidget(self.ode_npts)

        self.ode_fit_check = QtWidgets.QCheckBox(T("Fit parameters to experimental table data"))
        self.ode_table = QtWidgets.QComboBox()
        self.ode_tcol = QtWidgets.QComboBox()
        self.ode_ycol = QtWidgets.QComboBox()
        self.ode_fit_params = QtWidgets.QLineEdit()

        of.addRow(T("Preset"), self.ode_preset)
        of.addRow(T("State variables (comma-separated)"), self.ode_states)
        of.addRow(T("RHS equations dy/dt (one per line)"), self.ode_rhs)
        of.addRow(T("Initial values y(t0)"), self.ode_y0)
        of.addRow(T("Parameters (name=val, ...)"), self.ode_params)
        of.addRow(T("Solver method"), self.ode_method)
        of.addRow(T("Time span"), trange)
        of.addRow("", self.ode_fit_check)
        of.addRow(T("Experimental table"), self.ode_table)
        of.addRow(T("Time column"), self.ode_tcol)
        of.addRow(T("Observed column (for 1st state)"), self.ode_ycol)
        of.addRow(T("Parameters to fit"), self.ode_fit_params)
        ol.addLayout(of)
        self.tabs.addTab(o_tab, T("ODE Solver && Fit"))

        self.output = QtWidgets.QPlainTextEdit()
        self.output.setObjectName("modelingOutput")
        self.output.setReadOnly(True)
        self.output.setMinimumHeight(110)
        lay.addWidget(self.output)

        self.note = QtWidgets.QLabel()
        self.note.setObjectName("note")
        self.note.setWordWrap(True)
        lay.addWidget(self.note)

        btns = QtWidgets.QDialogButtonBox(QtWidgets.QDialogButtonBox.StandardButton.Close)
        self.btn_run = btns.addButton(T("&Run"), QtWidgets.QDialogButtonBox.ButtonRole.ActionRole)
        self.btn_run.setObjectName("ok")
        self.btn_run.clicked.connect(self.run_current)
        btns.rejected.connect(self.reject)
        lay.addWidget(btns)

        self._sources = []
        self._tables = []
        self._populate_sources()
        self._load_preset()
        self._update_controls()

        self.surf_src.currentIndexChanged.connect(self._update_surf_cols)
        self.surf_model.currentIndexChanged.connect(self._update_controls)
        self.ode_preset.currentIndexChanged.connect(self._load_preset)
        self.ode_fit_check.toggled.connect(self._update_controls)
        self.ode_table.currentIndexChanged.connect(self._update_ode_cols)

    def _populate_sources(self):
        import __main__
        self.surf_src.clear()
        self.ode_table.clear()
        self._sources = []
        self._tables = []
        for w in __main__.app.windows():
            cls = type(w).__name__
            if cls == "Table":
                self._sources.append(("table", w))
                self.surf_src.addItem(f"[Table] {w.name()}")
                self._tables.append(w)
                self.ode_table.addItem(w.name())
            elif cls == "Matrix":
                self._sources.append(("matrix", w))
                self.surf_src.addItem(f"[Matrix] {w.name()}")
        self._update_surf_cols()
        self._update_ode_cols()

    def _update_surf_cols(self):
        idx = self.surf_src.currentIndex()
        is_tbl = (0 <= idx < len(self._sources) and self._sources[idx][0] == "table")
        for box in (self.surf_x, self.surf_y, self.surf_z):
            box.clear()
            box.setEnabled(is_tbl)
        if is_tbl:
            t = self._sources[idx][1]
            cols = [n for n in t.names() if t.column(n).columnMode() == "Numeric"]
            for i, box in enumerate((self.surf_x, self.surf_y, self.surf_z)):
                box.addItems(cols)
                if i < len(cols):
                    box.setCurrentIndex(i)

    def _update_ode_cols(self):
        idx = self.ode_table.currentIndex()
        for box in (self.ode_tcol, self.ode_ycol):
            box.clear()
        if 0 <= idx < len(self._tables):
            t = self._tables[idx]
            cols = [n for n in t.names() if t.column(n).columnMode() == "Numeric"]
            self.ode_tcol.addItems(cols)
            self.ode_ycol.addItems(cols)
            if len(cols) >= 2:
                self.ode_ycol.setCurrentIndex(1)

    def _load_preset(self):
        spec = ODE_PRESETS[self.ode_preset.currentData()]
        self.ode_states.setText(", ".join(spec["states"]))
        self.ode_rhs.setPlainText("\n".join(spec["rhs"]))
        self.ode_y0.setText(", ".join(str(v) for v in spec["y0"]))
        self.ode_params.setText(", ".join(f"{k}={v}" for k, v in spec["params"].items()))
        self.ode_t0.setValue(spec["t_span"][0])
        self.ode_t1.setValue(spec["t_span"][1])
        self.ode_fit_params.setText(", ".join(spec["params"].keys()))

    def _update_controls(self):
        is_custom = self.surf_model.currentData() == "custom"
        self.surf_expr.setEnabled(is_custom)
        self.surf_pnames.setEnabled(is_custom)
        fit_on = self.ode_fit_check.isChecked()
        for w in (self.ode_table, self.ode_tcol, self.ode_ycol, self.ode_fit_params):
            w.setEnabled(fit_on)

    def run_current(self):
        try:
            if self.tabs.currentIndex() == 0:
                self._run_surface()
            else:
                self._run_ode()
            self.note.setText(T("Done."))
        except Exception as exc:
            self.note.setText(str(exc))

    def _run_surface(self):
        idx = self.surf_src.currentIndex()
        if idx < 0 or idx >= len(self._sources):
            raise ValueError(T("There is no table or matrix."))
        kind, src = self._sources[idx]
        model = self.surf_model.currentData()
        pnames = [p.strip() for p in self.surf_pnames.text().split(",") if p.strip()]
        p0_txt = self.surf_p0.text().strip()
        p0 = [float(v) for v in p0_txt.split(",") if v.strip()] if (model == "custom" and p0_txt) else None
        res = surface_fit(
            src, model=model,
            x_col=self.surf_x.currentText() if kind == "table" else None,
            y_col=self.surf_y.currentText() if kind == "table" else None,
            z_col=self.surf_z.currentText() if kind == "table" else None,
            custom_expr=self.surf_expr.text(),
            param_names=pnames, p0=p0,
            grid_n=self.surf_grid.value(), make_outputs=True,
        )
        lines = [f"2D Surface Fit ({res['model']}, N = {res['n']}):"]
        for nm in res["param_names"]:
            lines.append(f"  {nm} = {res['params'][nm]:.6g} +/- {res['errors'][nm]:.3g}")
        lines.append(f"R^2 = {res['r2']:.6f}, Adj R^2 = {res['adj_r2']:.6f}, RMSE = {res['rmse']:.6g}")
        self.output.setPlainText("\n".join(lines))

    def _run_ode(self):
        states = [s.strip() for s in self.ode_states.text().split(",") if s.strip()]
        rhs = [ln.strip() for ln in self.ode_rhs.toPlainText().splitlines() if ln.strip()]
        y0 = [float(v.strip()) for v in self.ode_y0.text().split(",") if v.strip()]
        params = _parse_kv_params(self.ode_params.text())
        method = self.ode_method.currentText()
        if not self.ode_fit_check.isChecked():
            res = solve_ode(
                states, rhs, y0, (self.ode_t0.value(), self.ode_t1.value()),
                params=params, n_points=self.ode_npts.value(), method=method, make_outputs=True,
            )
            self.output.setPlainText(
                f"ODE Solved ({method}, {res['nfev']} RHS evals): {', '.join(states)}\n"
                f"Table: {res['table'].name()}, points = {len(res['t'])}"
            )
        else:
            idx = self.ode_table.currentIndex()
            if idx < 0 or idx >= len(self._tables):
                raise ValueError(T("There is no table."))
            t = self._tables[idx]
            fparams = [p.strip() for p in self.ode_fit_params.text().split(",") if p.strip()]
            res = fit_ode(
                t, self.ode_tcol.currentText(), self.ode_ycol.currentText(),
                states, rhs, y0, params, fparams, method=method, make_outputs=True,
            )
            lines = [f"ODE Parameter Fit ({method}, N = {res['n']}, R^2 = {res['r2']:.6f}, RMSE = {res['rmse']:.5g}):"]
            for nm in res["fit_params"]:
                lines.append(f"  {nm} = {res['params'][nm]:.6g} +/- {res['errors'][nm]:.3g}")
            self.output.setPlainText("\n".join(lines))


def show():
    return ui.show_once("modeling.dialog", lambda: ModelingDialog(sp.window()))
