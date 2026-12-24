"""Reproducible benchmark suite for SciDAVis-SymReg.

Sections (each one is saved to results/<section>.json as soon as it is ready):
  speed   C++/GSL vs Python/SciPy: both backends warmed up, repeated, median and quartiles
  laws    12 physics laws, many random seeds: seed bank, dimensional pruning and literal accounting
          switched one at a time; exact structural recovery, LM fits, wall time
  mocks   correlated cosmology mocks, many noise realizations: diagonal / full covariance / template
  real    CC + DESI DR2 (+ Pantheon+): multi-seed study with and without the seed bank
  timing  wall times of the searches, one at a time (like "speed", needs an idle machine)

Rules that keep the numbers honest:
  * the seed bank of the engine holds most of the target laws, so discovery is measured with
    seed_bank="none"; the run with the bank is reported only next to it;
  * the native library must be loaded (otherwise "cpp_gsl" would silently run the Python code);
  * nothing is dropped from the Pareto front.

Usage:
    python benchmarks/symreg/run_benchmarks.py [--only speed laws mocks real timing] [--runs 30]
                                               [--real-runs 10] [--workers 4] [--no-pantheon] [--fast]
"""

from __future__ import annotations

import argparse
from concurrent.futures import ProcessPoolExecutor
import json
import os
from pathlib import Path
import platform
import sys
import time

import numpy as np

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "plugins" / "symreg"))
if hasattr(os, "add_dll_directory"):
    for _d in (ROOT / "dist-qt6", ROOT / "build-qt6" / "scidavis"):
        if _d.is_dir():
            os.add_dll_directory(str(_d))  # libgsl, libstdc++

import symreg
from symreg.cosmology import (
    build_joint_cosmology,
    evaluate_cosmology_baselines,
    generate_mock_cosmology,
    load_cosmic_chronometers,
    load_desi_bao,
    load_pantheon_plus,
)
from symreg.dimensions import DIMENSIONLESS, parse_units

DATA_DIR = Path(__file__).resolve().parent / "data"
OUT_DIR = Path(__file__).resolve().parent / "results"
NORM_POS = symreg.CONSTR_NORM_E0 | symreg.CONSTR_POSITIVE


def summary(values) -> dict:
    """Median and quartiles of a list of numbers."""
    a = np.asarray([v for v in values if v is not None and np.isfinite(v)], dtype=float)
    if a.size == 0:
        return {"n": 0, "median": None, "q1": None, "q3": None}
    q1, med, q3 = np.percentile(a, [25, 50, 75])
    return {"n": int(a.size), "median": float(med), "q1": float(q1), "q3": float(q3)}


def wilson(k: int, n: int, z: float = 1.96) -> list:
    """95% Wilson interval of a success rate."""
    if n == 0:
        return [0.0, 1.0]
    p, d = k / n, 1 + z * z / n
    c, h = (p + z * z / (2 * n)) / d, z * np.sqrt(p * (1 - p) / n + z * z / (4 * n * n)) / d
    return [float(max(0.0, c - h)), float(min(1.0, c + h))]


def run_jobs(fn, jobs, workers: int) -> list:
    """Run independent jobs in worker processes, one BLAS thread each. The searches are seeded, so
    the results do not depend on the number of workers; wall times do and are measured separately."""
    old = os.environ.get("OPENBLAS_NUM_THREADS")
    os.environ["OPENBLAS_NUM_THREADS"] = "1"  # read by the child processes when they start
    try:
        with ProcessPoolExecutor(max_workers=workers) as ex:
            return list(ex.map(fn, *zip(*jobs)))
    finally:
        if old is None:
            del os.environ["OPENBLAS_NUM_THREADS"]
        else:
            os.environ["OPENBLAS_NUM_THREADS"] = old


def pantheon():
    return load_pantheon_plus(cache_dir=DATA_DIR, download=not (DATA_DIR / "Pantheon+SH0ES.dat").is_file())


# ---------------------------------------------------------------- 1. speed
def bench_speed(args) -> dict:
    cc, bao = load_cosmic_chronometers(True), load_desi_bao("dr2", marginalize_scale=False)
    cases = [
        ("CC", [cc], True, False),
        ("DESI DR2", [load_desi_bao("dr2", marginalize_scale=True)], False, False),
        ("CC + DESI DR2", [cc, bao], True, True),
    ]
    if args.pantheon:
        pan = pantheon()
        cases += [("Pantheon+", [pan], False, False), ("CC + DESI DR2 + Pantheon+", [cc, bao, pan], True, True)]
    reps = 5 if args.fast else 20

    def timed(probes, h0, rd, backend):
        ts, res = [], None
        for i in range(reps + 2):  # the first two calls only warm up (imports, caches, BLAS threads)
            t = time.perf_counter()
            res = evaluate_cosmology_baselines(probes, fit_H0=h0, fit_rd=rd, backend=backend)
            ts.append((time.perf_counter() - t) * 1e3)
        return summary(ts[2:]), ts[0], res

    try:
        from threadpoolctl import threadpool_limits
    except ImportError:
        threadpool_limits = None
    out = {}
    for name, probes, h0, rd in cases:
        cpp, _, r_cpp = timed(probes, h0, rd, "cpp_gsl")
        py, first, r_py = timed(probes, h0, rd, "python_scipy")
        py1 = None
        if threadpool_limits is not None:
            with threadpool_limits(limits=1):
                py1, _, _ = timed(probes, h0, rd, "python_scipy")
        out[name] = {
            "n_obs": sum(p.n_pts for p in probes), "cpp_ms": cpp, "py_ms": py, "py_1thread_ms": py1,
            "py_first_call_ms": first, "speedup": py["median"] / cpp["median"],
            "speedup_1thread": py1["median"] / cpp["median"] if py1 else None,
            "max_abs_dchi2": max(abs(r_cpp[k].chi2 - r_py[k].chi2) for k in r_cpp),
        }
        print(f"  {name:28s} C++ {cpp['median']:7.2f} ms | Python {py['median']:7.2f} ms "
              f"| {out[name]['speedup']:.2f}x (1 thread {out[name]['speedup_1thread'] or 0:.2f}x)", flush=True)
    return out


# ---------------------------------------------------------------- 2. laws
# name, variables, units, unit of the target, truth, ranges, number of fitted constants in the truth
LAWS = [
    ("Kinetic energy", "0.5*m*v^2", ("m", "v"), ("kg", "m/s"), "J",
     lambda m, v: 0.5 * m * v**2, [(0.5, 5), (1, 10)], 1),
    ("Inverse square", "1.5*m1*m2/r^2", ("m1", "m2", "r"), ("kg", "kg", "m"), "kg^2/m^2",
     lambda a, b, r: 1.5 * a * b / r**2, [(1, 4), (1, 4), (0.8, 3)], 1),
    ("Quadratic", "2.3*x^2", ("x",), ("m",), "m^2", lambda x: 2.3 * x**2, [(0.2, 4)], 1),
    ("Pendulum period", "2*pi*sqrt(L/g)", ("L", "g"), ("m", "m/s^2"), "s",
     lambda L, g: 2 * np.pi * np.sqrt(L / g), [(0.5, 5), (4, 15)], 1),
    ("Centripetal force", "m*v^2/r", ("m", "v", "r"), ("kg", "m/s", "m"), "N",
     lambda m, v, r: m * v**2 / r, [(0.5, 5), (1, 6), (0.5, 4)], 0),
    ("Potential energy", "m*g*h", ("m", "g", "h"), ("kg", "m/s^2", "m"), "J",
     lambda m, g, h: m * g * h, [(0.5, 5), (4, 15), (0.5, 5)], 0),
    ("Bernoulli", "p + 0.5*rho*v^2", ("p", "rho", "v"), ("Pa", "kg/m^3", "m/s"), "Pa",
     lambda p, r, v: p + 0.5 * r * v**2, [(1, 20), (0.5, 3), (1, 6)], 1),
    ("Distance", "sqrt(x^2+y^2)", ("x", "y"), ("m", "m"), "m",
     lambda x, y: np.sqrt(x**2 + y**2), [(0.5, 5), (0.5, 5)], 0),
    ("Parallel resistors", "R1*R2/(R1+R2)", ("R1", "R2"), ("Ohm", "Ohm"), "Ohm",
     lambda a, b: a * b / (a + b), [(1, 10), (1, 10)], 0),
    ("Centre of mass", "(m1*x1+m2*x2)/(m1+m2)", ("m1", "m2", "x1", "x2"), ("kg", "kg", "m", "m"), "m",
     lambda a, b, x, y: (a * x + b * y) / (a + b), [(1, 5), (1, 5), (0.5, 5), (0.5, 5)], 0),
    ("Oscillator energy", "0.5*m*w^2*x^2", ("m", "w", "x"), ("kg", "1/s", "m"), "J",
     lambda m, w, x: 0.5 * m * w**2 * x**2, [(0.5, 5), (1, 4), (0.5, 3)], 1),
    ("Doppler shift", "w*(1+v/c)", ("w", "v", "c"), ("1/s", "m/s", "m/s"), "1/s",
     lambda w, v, c: w * (1 + v / c), [(1, 5), (1, 4), (4, 10)], 0),
]

# label: (seed bank, dimensional pruning, literal accounting, trees generated per free place)
LAW_CONFIGS = {
    "plain": ("none", False, "rank", 4),
    "plain_naive_k": ("none", False, "none", 4),
    "dims": ("none", True, "rank", 4),
    "dims_wide": ("none", True, "rank", 60),
    "dims_wide_naive_k": ("none", True, "none", 60),
    "dims_wide_bank": ("full", True, "rank", 60),
}


def law_recovered(model, law, extrap) -> bool:
    """Exact structure: after a refit to noiseless data the formula reproduces the law also outside
    the training range, and it has no more fitted constants (literals included) than the law."""
    k_true, (probe, y_true) = law[7], extrap
    k, _ = symreg.effective_parameter_count(model.expr, model.params, [probe])
    if k > k_true:
        return False
    out = symreg.fit_expression(model.expr, [probe], init_params=list(model.params), max_iters=200, backend="cpp_gsl")
    if not out.success:
        return False
    pred, _, _ = symreg.predict_probe(model.expr, out.params, probe)
    return bool(np.all(np.abs(pred - y_true) <= 1e-5 * np.abs(y_true)))


def run_law(law_index: int, config: str, run: int, fast: bool) -> dict:
    law = LAWS[law_index]
    bank, use_dim, lit, tries = LAW_CONFIGS[config]
    _, _, vnames, vunits, yunit, fn, ranges, _ = law
    n = 40
    rng = np.random.default_rng(1000 + run)  # new points and new noise in every run
    X = np.vstack([rng.uniform(a, b, n) for a, b in ranges])
    y0 = fn(*X)
    sigma = np.full(n, 0.01 * np.std(y0))
    probe = symreg.ProbeData("law", X=X, y=y0 + rng.normal(0.0, sigma), sigma=sigma)
    Xe = np.vstack([rng.uniform(a, 2 * b, 200) for a, b in ranges])
    ye = fn(*Xe)
    extrap = (symreg.ProbeData("truth", X=Xe, y=ye, sigma=np.full(200, 1e-4 * np.std(ye))), ye)
    cfg = symreg.SearchConfig(
        var_names=vnames, var_dims=tuple(parse_units(u) for u in vunits), target_dim=parse_units(yunit),
        use_dimensions=use_dim, allow_dimful_params=False,
        generations=8 if fast else 30, population_size=72, max_complexity=14, max_params=2,
        seed=run, backend="cpp_gsl", seed_bank=bank, literal_accounting=lit, tries_factor=tries,
    )
    engine = symreg.SymbolicRegressionEngine([probe], cfg)
    first = {"ms": None, "fits": None}
    checked: dict = {}
    spent = [0.0]
    t0 = time.perf_counter()

    def ok(model) -> bool:
        if model.canonical not in checked:
            checked[model.canonical] = law_recovered(model, law, extrap)
        return checked[model.canonical]

    def watch(gen, total, front, stats):
        t = time.perf_counter()
        if first["ms"] is None and engine.all_valid and ok(min(engine.all_valid, key=lambda m: m.score("bic"))):
            first.update(ms=(t - t0 - spent[0]) * 1e3, fits=stats.evaluated)
        spent[0] += time.perf_counter() - t  # the checks are not part of the search time
        return True

    res = engine.run(progress_cb=watch)
    total = (time.perf_counter() - t0 - spent[0]) * 1e3
    s, best = res.stats, res.best_model
    k_rank, n_lits = symreg.effective_parameter_count(best.expr, best.params, [probe]) if best else (0, 0)
    return {
        "recovered": bool(best and ok(best)), "formula": best.formula_math(True) if best else None,
        "k_nominal": best.n_params if best else 0, "k_rank": k_rank, "n_literals": n_lits,
        "fits": s.evaluated, "generated": s.total_generated,
        "pruned_dim_pct": 100.0 * s.pruned_by_dimensions / max(1, s.total_generated),
        "total_ms": total, "first_ms": first["ms"], "first_fits": first["fits"],
    }


def bench_laws(args) -> dict:
    jobs = [(i, c, r, args.fast) for r in range(args.runs) for i in range(len(LAWS)) for c in LAW_CONFIGS]
    runs = {c: {law[0]: [] for law in LAWS} for c in LAW_CONFIGS}
    for (i, c, _, _), res in zip(jobs, run_jobs(run_law, jobs, args.workers)):
        runs[c][LAWS[i][0]].append(res)
    table, totals = {}, {}
    for c, by_law in runs.items():
        table[c] = {}
        for name, rs in by_law.items():
            k = sum(r["recovered"] for r in rs)
            table[c][name] = {
                "recovered": k, "runs": len(rs), "rate_ci95": wilson(k, len(rs)),
                **{q: summary([r.get(q) for r in rs]) for q in
                   ("fits", "generated", "pruned_dim_pct", "first_fits")},
            }
        allr = [r for rs in by_law.values() for r in rs]
        k = sum(r["recovered"] for r in allr)
        under = sum(r["k_rank"] > r["k_nominal"] for r in allr)
        totals[c] = {
            "recovered": k, "runs": len(allr), "rate_ci95": wilson(k, len(allr)),
            "best_model_hides_constants": under, "no_model": sum(r["formula"] is None for r in allr),
            **{q: summary([r.get(q) for r in allr]) for q in ("fits", "generated", "pruned_dim_pct", "first_fits")},
        }
        print(f"  {c:15s} recovered {k}/{len(allr)} | fits {totals[c]['fits']['median']:.0f} "
              f"| hidden constants in {under}", flush=True)
    return {"laws": {l[0]: {"formula": l[1], "k_true": l[7]} for l in LAWS},
            "configs": {k: dict(zip(("seed_bank", "dimensions", "literals", "tries_factor"), v)) for k, v in LAW_CONFIGS.items()},
            "totals": totals, "table": table, "runs": runs}


# ---------------------------------------------------------------- 3. mocks
MOCKS = {"Flat_LCDM": 1, "wCDM": 2, "Log_DE": 2, "Exp_DE": 2}
MOCK_MODES = {"diag_free": (False, "[SLOT]"), "fullcov_free": (True, "[SLOT]"),
              "fullcov_locked": (True, "c0*(1+z)^3 + [SLOT]")}


def run_mock(mname: str, mode: str, run: int, fast: bool) -> dict:
    full, tmpl = MOCK_MODES[mode]
    probes, _, _ = generate_mock_cosmology(mname, noise_scale=1.0, seed=5000 + run)
    truth, _, _ = generate_mock_cosmology(mname, noise_scale=0.0, seed=0)
    used = probes if full else [
        symreg.ProbeData(p.name, X=p.X, y=p.y, sigma=p.sigma, obs_types=p.obs_types) for p in probes]
    cfg = symreg.SearchConfig(
        model_mode=symreg.MODE_E2Z, constraints=NORM_POS, var_names=("z",), template=tmpl,
        fit_H0=True, fit_rd=True, init_H0=68.5, init_rd=147.09, generations=6 if fast else 16,
        population_size=64, max_complexity=15, max_params=3, seed=run, backend="cpp_gsl",
        cosmology_basis=True, seed_bank="none",
    )
    res = symreg.run_symbolic_regression(used, cfg)
    b = res.best_model
    if b is None:
        return {"formula": None, "excess_chi2": None, "recovered": False, "ms": res.stats.elapsed_sec * 1e3}
    # distance of the fitted curve from the true one, in the metric of the full covariance
    excess = sum(symreg.predict_probe(b.expr, b.params, t, b.model_mode, b.constraints,
                                      b.nuisance_H0, b.nuisance_rd)[1] for t in truth)
    k, _ = symreg.effective_parameter_count(b.expr, b.params, truth, b.model_mode, b.constraints,
                                            True, True, b.nuisance_H0, b.nuisance_rd, True)
    refit = symreg.fit_expression(b.expr, truth, b.model_mode, b.constraints, True, True,
                                  b.nuisance_H0, b.nuisance_rd, list(b.params), 200, "cpp_gsl")
    return {"formula": b.formula_math(False), "excess_chi2": float(excess), "k": k,
            "recovered": bool(refit.success and refit.chi2 < 1e-6 and k <= MOCKS[mname] + 2),
            "fits": res.stats.evaluated, "ms": res.stats.elapsed_sec * 1e3}


def bench_mocks(args) -> dict:
    out = {}
    jobs = [(m, mode, r, args.fast) for r in range(args.runs) for m in MOCKS for mode in MOCK_MODES]
    done = dict(zip([j[:3] for j in jobs], run_jobs(run_mock, jobs, args.workers)))
    for m in MOCKS:
        out[m] = {}
        for mode in MOCK_MODES:
            rs = [done[m, mode, r] for r in range(args.runs)]
            out[m][mode] = {
                "recovered": sum(r["recovered"] for r in rs), "runs": len(rs),
                "excess_chi2": summary([r["excess_chi2"] for r in rs]),
                "raw": rs,
            }
            o = out[m][mode]
            print(f"  {m:10s} {mode:15s} exact {o['recovered']:2d}/{o['runs']} | excess chi2 "
                  f"{o['excess_chi2']['median']:.2f}", flush=True)
    return out


# ---------------------------------------------------------------- 4. real data
def run_real(use_pantheon: bool, bank: str, seed: int, fast: bool) -> dict:
    probes, cfg = build_joint_cosmology(include_cc=True, desi_release="dr2", backend="cpp_gsl")
    if use_pantheon:
        probes.append(pantheon())
    cfg.generations, cfg.population_size = (6, 40) if fast else (24, 80)
    cfg.seed, cfg.seed_bank = seed, bank
    base = evaluate_cosmology_baselines(probes, fit_H0=True, fit_rd=True, backend="cpp_gsl")
    lcdm = base["Flat LCDM"]
    res = symreg.run_symbolic_regression(probes, cfg)

    def row(m):
        return {
            "complexity": m.complexity, "k_eff": m.n_eff_params, "n_literals": m.n_literals,
            "formula": m.formula_math(False), "formula_fitted": m.formula_math(True),
            "latex": m.formula_latex(False), "chi2": m.chi2, "dchi2": m.chi2 - lcdm.chi2,
            "bic": m.bic, "dbic": m.bic - lcdm.bic,
        }

    return {
        "seed": seed, "seed_bank": bank, "elapsed_sec": res.stats.elapsed_sec, "fits": res.stats.evaluated,
        "generated": res.stats.total_generated, "n_obs": sum(p.n_pts for p in probes),
        "baselines": {k: {"chi2": b.chi2, "dchi2": b.chi2 - lcdm.chi2, "k_eff": b.k_eff, "bic": b.bic,
                          "dbic": b.bic - lcdm.bic, "H0": b.H0, "rd": b.rd, "params": list(map(float, b.params))}
                      for k, b in base.items()},
        "best_bic": row(res.best_model), "pareto": [row(m) for m in res.pareto_front],
    }


def bench_real(args) -> dict:
    out = {}
    jobs = [(args.pantheon, bank, s, args.fast) for bank in ("none", "full") for s in range(args.real_runs)]
    runs = run_jobs(run_real, jobs, args.workers)
    for bank in ("none", "full"):
        rs = [r for r in runs if r["seed_bank"] == bank]
        out[f"bank_{bank}"] = {
            "runs": rs, "best_dbic": summary([r["best_bic"]["dbic"] for r in rs]),
            "best_formulas": [r["best_bic"]["formula"] for r in rs],
        }
        print(f"  bank={bank}: " + "; ".join(f"{r['best_bic']['formula']} ({r['best_bic']['dbic']:+.2f})" for r in rs), flush=True)
    return out


# ---------------------------------------------------------------- 5. wall times
def bench_timing(args) -> dict:
    """Wall times of the searches, one process, one search at a time: run it on an idle machine."""
    laws = {c: summary([run_law(i, c, r, args.fast)["total_ms"] for i in range(len(LAWS)) for r in range(args.time_runs)])
            for c in LAW_CONFIGS}
    mocks = {mode: summary([run_mock(m, mode, r, args.fast)["ms"] for m in MOCKS for r in range(args.time_runs)])
             for mode in MOCK_MODES}
    real = run_real(args.pantheon, "none", 0, args.fast)
    for k, v in {**laws, **mocks}.items():
        print(f"  {k:18s} {v['median']:7.0f} ms [{v['q1']:.0f}, {v['q3']:.0f}]", flush=True)
    print(f"  real data: {real['fits']} fits in {real['elapsed_sec']:.1f} s", flush=True)
    return {"laws_ms": laws, "mocks_ms": mocks, "real": real}


SECTIONS = {"speed": bench_speed, "laws": bench_laws, "mocks": bench_mocks, "real": bench_real, "timing": bench_timing}


def main():
    ap = argparse.ArgumentParser(description="SciDAVis-SymReg benchmark suite")
    ap.add_argument("--only", nargs="+", choices=list(SECTIONS), default=list(SECTIONS))
    ap.add_argument("--runs", type=int, default=30, help="random seeds per law and per mock")
    ap.add_argument("--real-runs", type=int, default=10, help="random seeds on the real data")
    ap.add_argument("--workers", type=int, default=4, help="processes for the multi-seed parts")
    ap.add_argument("--time-runs", type=int, default=3, help="runs per case in the timing section")
    ap.add_argument("--no-pantheon", dest="pantheon", action="store_false")
    ap.add_argument("--fast", action="store_true", help="small budget, only to check that everything runs")
    args = ap.parse_args()
    if not symreg.native_available():
        sys.exit("scidavis_symreg.dll was not loaded; without it 'cpp_gsl' would silently time the Python code")
    out_dir = OUT_DIR / "fast" if args.fast else OUT_DIR
    out_dir.mkdir(parents=True, exist_ok=True)
    env = {"python": platform.python_version(), "numpy": np.__version__, "scipy": __import__("scipy").__version__,
           "cpu": platform.processor(), "cores": os.cpu_count(), "os": platform.platform()}
    for name in args.only:
        print(f"=== {name} ===", flush=True)
        t = time.perf_counter()
        data = SECTIONS[name](args)
        rep = {"section": name, "env": env, "args": vars(args), "wall_sec": time.perf_counter() - t, "data": data}
        (out_dir / f"{name}.json").write_text(json.dumps(rep, indent=1), encoding="utf-8")
        print(f"  saved {out_dir / (name + '.json')} ({rep['wall_sec']:.0f} s)", flush=True)


if __name__ == "__main__":
    main()
