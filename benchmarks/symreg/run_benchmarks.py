"""Reproducible ArXiv Benchmark Suite for SciDAVis-SymReg.

Runs 4 quantitative evaluations:
  1. Hybrid C++/GSL vs Pure Python/SciPy speedup & numerical parity benchmark
  2. Dimensional-analysis pruning ablation on SI physics equations (AI Feynman style)
  3. Correlated Cosmology Mock Recovery ablation (Diagonal vs Full Cov vs Template Lock)
  4. Real-data Flagship Case Study on DESI DR2 BAO + Cosmic Chronometers (+ optional Pantheon+)

Usage:
    python benchmarks/symreg/run_benchmarks.py [--pantheon] [--fast]
"""

from __future__ import annotations

import argparse
import json
from pathlib import Path
import sys
import time
import numpy as np

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "plugins" / "symreg"))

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


def bench_backend_speedup(use_pantheon: bool = False) -> dict:
    print("\n=== [1] Hybrid C++/GSL vs Python/SciPy Speedup Benchmark ===")
    results = {}
    cases = [
        ("CC_only (15x15 cov)", [load_cosmic_chronometers(True)], True, False),
        ("DESI_DR2_BAO (13x13 cov, integral)", [load_desi_bao("dr2", marginalize_scale=True)], False, False),
        (
            "Joint_CC+DESI_DR2 (28 pts, multi-probe)",
            [load_cosmic_chronometers(True), load_desi_bao("dr2", marginalize_scale=False)],
            True,
            True,
        ),
    ]
    if use_pantheon:
        pan = load_pantheon_plus(download=True)
        cases.append((f"Pantheon+ ({pan.n_pts}x{pan.n_pts} cov, integral)", [pan], False, False))
        cases.append((
            f"Joint_CC+DESI_DR2+Pantheon+ ({28 + pan.n_pts} pts)",
            [load_cosmic_chronometers(True), load_desi_bao("dr2", marginalize_scale=False), pan],
            True,
            True,
        ))

    for name, probes, fit_h0, fit_rd in cases:
        # Warmup C++
        b_cpp = evaluate_cosmology_baselines(probes, fit_H0=fit_h0, fit_rd=fit_rd, backend="cpp_gsl")
        t0 = time.perf_counter()
        b_cpp = evaluate_cosmology_baselines(probes, fit_H0=fit_h0, fit_rd=fit_rd, backend="cpp_gsl")
        t_cpp = (time.perf_counter() - t0) * 1000.0

        t0 = time.perf_counter()
        b_py = evaluate_cosmology_baselines(probes, fit_H0=fit_h0, fit_rd=fit_rd, backend="python_scipy")
        t_py = (time.perf_counter() - t0) * 1000.0

        max_dchi2 = max(abs(b_cpp[k].chi2 - b_py[k].chi2) for k in b_cpp)
        speedup = t_py / max(t_cpp, 1e-6)
        results[name] = {
            "cpp_ms": round(t_cpp, 2),
            "py_ms": round(t_py, 2),
            "speedup": round(speedup, 2),
            "max_abs_dchi2": float(max_dchi2),
            "lcdm_chi2": round(b_cpp["Flat LCDM"].chi2, 4),
            "cpl_chi2": round(b_cpp["Flat CPL (w0wa)"].chi2, 4),
        }
        print(
            f"  {name:44s} | C++: {t_cpp:7.2f} ms | Py: {t_py:8.2f} ms | "
            f"Speedup: {speedup:5.1f}x | max|Δχ²|={max_dchi2:.2e}"
        )
    return results


def bench_dimensional_ablation(fast: bool = False) -> dict:
    print("\n=== [2] Dimensional Analysis Pruning Ablation (Physics Laws with SI Units) ===")
    rng = np.random.default_rng(7)
    n = 40
    tasks = [
        (
            "Kinetic Energy: 0.5*m*v^2",
            ("m", "v"), ("kg", "m/s"), "J",
            lambda X: 0.5 * X[0] * X[1] ** 2,
            np.vstack([rng.uniform(0.5, 5.0, n), rng.uniform(1.0, 10.0, n)]),
        ),
        (
            "Coulomb/Gravity: c*q1*q2/r^2",
            ("m1", "m2", "r"), ("kg", "kg", "m"), "kg^2/m^2",
            lambda X: 1.5 * X[0] * X[1] / (X[2] ** 2),
            np.vstack([rng.uniform(1.0, 4.0, n), rng.uniform(1.0, 4.0, n), rng.uniform(0.8, 3.0, n)]),
        ),
        (
            "Harmonic Oscillator: 0.5*k*x^2",
            ("x",), ("m",), "m^2",
            lambda X: 2.3 * X[0] ** 2,
            rng.uniform(0.2, 4.0, (1, n)),
        ),
        (
            "Pendulum Period: c*sqrt(L/g)",
            ("L", "g"), ("m", "m/s^2"), "s",
            lambda X: 6.283185 * np.sqrt(X[0] / X[1]),
            np.vstack([rng.uniform(0.5, 5.0, n), rng.uniform(4.0, 15.0, n)]),
        ),
    ]

    summary = {}
    gens = 10 if fast else 18
    pop = 48 if fast else 72
    for name, vnames, vunits, yunit, fn, X in tasks:
        y_clean = fn(X)
        sigma = 0.01 * np.std(y_clean) * np.ones(n)
        y = y_clean + rng.normal(0.0, sigma)
        probe = symreg.ProbeData(name=name, X=X, y=y, sigma=sigma)
        vdims = tuple(parse_units(u) or DIMENSIONLESS for u in vunits)
        tdim = parse_units(yunit) or DIMENSIONLESS

        row = {}
        for use_dim in (False, True):
            cfg = symreg.SearchConfig(
                model_mode=symreg.MODE_DIRECT,
                var_names=vnames,
                var_dims=vdims,
                target_dim=tdim,
                use_dimensions=use_dim,
                allow_dimful_params=False,  # strict dimensionless constants for SI physics test
                generations=gens,
                population_size=pop,
                max_complexity=12,
                max_params=2,
                seed=42,
                backend="cpp_gsl",
            )
            res = symreg.run_symbolic_regression([probe], cfg)
            best = res.best_model
            r2 = 0.0
            if best is not None:
                yp, _, _ = symreg.predict_probe(best.expr, best.params, probe)
                ss_res = float(np.sum((y - yp) ** 2))
                ss_tot = float(np.sum((y - np.mean(y)) ** 2))
                r2 = 1.0 - ss_res / max(ss_tot, 1e-30)
            prune_pct = 100.0 * res.stats.pruned_by_dimensions / max(1, res.stats.total_generated)
            key = "dim_on" if use_dim else "dim_off"
            row[key] = {
                "formula": best.formula_math(True) if best else "NONE",
                "r2": round(r2, 6),
                "chi2": round(best.chi2, 2) if best else None,
                "pruned_pct": round(prune_pct, 1),
                "evaluated": res.stats.evaluated,
                "elapsed_ms": round(res.stats.elapsed_sec * 1000.0, 1),
            }
        summary[name] = row
        print(
            f"  {name:32s} | NoDim: eval={row['dim_off']['evaluated']:3d}, R²={row['dim_off']['r2']:.5f}, "
            f"{row['dim_off']['elapsed_ms']:5.1f}ms | "
            f"+Dim: pruned={row['dim_on']['pruned_pct']:4.1f}%, eval={row['dim_on']['evaluated']:3d}, "
            f"R²={row['dim_on']['r2']:.5f}, {row['dim_on']['elapsed_ms']:5.1f}ms -> {row['dim_on']['formula']}"
        )
    return summary


def bench_mock_cosmology(fast: bool = False) -> dict:
    print("\n=== [3] Correlated Cosmology Mock Recovery Ablation (Real DESI DR2 + CC Cov) ===")
    models = ["Flat_LCDM", "wCDM", "Log_DE", "Exp_DE"]
    gens = 10 if fast else 16
    pop = 48 if fast else 64
    out = {}

    for mname in models:
        probes_full, true_expr, true_p = generate_mock_cosmology(mname, noise_scale=0.35, seed=101)
        # Diagonal-only probes (ignoring off-diagonal covariance)
        probes_diag = [
            symreg.ProbeData(
                name=p.name + "_diag", X=p.X, y=p.y, sigma=p.sigma,
                obs_types=p.obs_types, marginalize_scale=p.marginalize_scale,
            )
            for p in probes_full
        ]
        modes = [
            ("diag_free", probes_diag, "[SLOT]"),
            ("fullcov_free", probes_full, "[SLOT]"),
            ("fullcov_locked", probes_full, "c0*(1+z)^3 + [SLOT]"),
        ]
        row = {"true_expr": true_expr}
        for tag, prbs, tmpl in modes:
            cfg = symreg.SearchConfig(
                model_mode=symreg.MODE_E2Z,
                constraints=symreg.CONSTR_NORM_E0 | symreg.CONSTR_POSITIVE,
                var_names=("z",),
                template=tmpl,
                fit_H0=True,
                fit_rd=True,
                init_H0=68.5,
                init_rd=147.09,
                generations=gens,
                population_size=pop,
                max_complexity=15,
                max_params=3,
                seed=42,
                backend="cpp_gsl",
                cosmology_basis=True,
            )
            res = symreg.run_symbolic_regression(prbs, cfg)
            best = res.best_model
            # Evaluate true full-covariance chi2 of the discovered model on probes_full!
            true_cov_chi2 = float("inf")
            if best is not None:
                c2_sum = 0.0
                for pf in probes_full:
                    _, c2_p, _ = symreg.predict_probe(
                        best.expr, best.params, pf,
                        model_mode=best.model_mode, constraints=best.constraints,
                        H0=best.nuisance_H0, rd=best.nuisance_rd,
                    )
                    c2_sum += c2_p
                true_cov_chi2 = c2_sum
            row[tag] = {
                "formula": best.formula_math(False) if best else "NONE",
                "full_cov_chi2": round(true_cov_chi2, 3),
                "bic": round(best.bic, 3) if best else None,
                "elapsed_ms": round(res.stats.elapsed_sec * 1000.0, 1),
            }
        out[mname] = row
        print(f"  True: {mname:10s} ({true_expr})")
        for tag in ("diag_free", "fullcov_free", "fullcov_locked"):
            r = row[tag]
            print(f"    {tag:16s}: χ²_full={r['full_cov_chi2']:6.2f} | {r['elapsed_ms']:6.1f} ms | {r['formula']}")
    return out


def bench_real_cosmology(use_pantheon: bool = False, fast: bool = False) -> dict:
    label = "CC + DESI DR2 BAO" + (" + Pantheon+" if use_pantheon else "")
    print(f"\n=== [4] Flagship Real-Data Symbolic Discovery: {label} ===")
    probes, cfg = build_joint_cosmology(
        include_cc=True,
        desi_release="dr2",
        include_pantheon=use_pantheon,
        download_pantheon=use_pantheon,
        template="[SLOT]",
        backend="cpp_gsl",
    )
    cfg.generations = 14 if fast else 24
    cfg.population_size = 56 if fast else 80

    baselines = evaluate_cosmology_baselines(probes, fit_H0=cfg.fit_H0, fit_rd=cfg.fit_rd, backend="cpp_gsl")
    lcdm = baselines["Flat LCDM"]
    print("  Canonical Baselines:")
    for k, b in baselines.items():
        om = b.params[0] / (1.0 + b.params[0])
        print(
            f"    {k:16s}: χ²={b.chi2:7.3f} | BIC={b.bic:7.3f} (ΔBIC={b.bic - lcdm.bic:+6.2f}) "
            f"| Ωm={om:.4f}, H0={b.H0:.2f}, rd={b.rd:.2f}"
        )

    res = symreg.run_symbolic_regression(probes, cfg)
    print(
        f"  Discovered Pareto Front ({res.stats.elapsed_sec:.2f}s, "
        f"{res.stats.evaluated} LM fits via {res.stats.backend_used}):"
    )
    pareto_rows = []
    zg = np.array([0.0, 0.5, 1.0])
    for m in res.pareto_front:
        _, qz, wz, _ = symreg.cosmology_diagnostics(m.expr, m.params, zg, m.model_mode, m.constraints)
        dbic = m.bic - lcdm.bic
        dchi2 = m.chi2 - lcdm.chi2
        row = {
            "complexity": m.complexity,
            "k_eff": m.n_eff_params,
            "formula": m.formula_math(False),
            "formula_fitted": m.formula_math(True),
            "latex": m.formula_latex(False),
            "chi2": round(m.chi2, 3),
            "dchi2_vs_lcdm": round(dchi2, 3),
            "bic": round(m.bic, 3),
            "dbic_vs_lcdm": round(dbic, 3),
            "mdl": round(m.mdl, 3),
            "q0": round(float(qz[0]), 4),
            "weff0": round(float(wz[0]), 4),
        }
        pareto_rows.append(row)
        print(
            f"    C={m.complexity:2d} k={m.n_eff_params} | χ²={m.chi2:7.3f} (Δχ²={dchi2:+6.2f}) "
            f"| ΔBIC={dbic:+6.2f} | q0={qz[0]:+.3f} | {m.formula_math(False)}"
        )

    return {
        "probes": [p.name for p in probes],
        "n_obs": sum(p.n_pts for p in probes),
        "elapsed_sec": round(res.stats.elapsed_sec, 3),
        "evaluated": res.stats.evaluated,
        "baselines": {
            k: {"chi2": round(b.chi2, 4), "bic": round(b.bic, 4), "H0": round(b.H0, 3), "rd": round(b.rd, 3)}
            for k, b in baselines.items()
        },
        "pareto": pareto_rows,
    }


def main():
    ap = argparse.ArgumentParser(description="SciDAVis-SymReg ArXiv Benchmark Suite")
    ap.add_argument("--pantheon", action="store_true", help="Include full 1590-SN Pantheon+ STAT+SYS dataset")
    ap.add_argument("--fast", action="store_true", help="Shorter evolutionary budget for quick verification")
    args = ap.parse_args()

    print(f"SciDAVis-SymReg Benchmark | native C++/GSL DLL: {symreg.native_available()}")
    report = {
        "native_dll": symreg.native_available(),
        "speedup": bench_backend_speedup(use_pantheon=args.pantheon),
        "dimensional_ablation": bench_dimensional_ablation(fast=args.fast),
        "mock_cosmology": bench_mock_cosmology(fast=args.fast),
        "real_cosmology": bench_real_cosmology(use_pantheon=args.pantheon, fast=args.fast),
    }
    out_dir = ROOT / "benchmarks" / "symreg" / "results"
    out_dir.mkdir(parents=True, exist_ok=True)
    out_file = out_dir / ("benchmark_pantheon.json" if args.pantheon else "benchmark_summary.json")
    out_file.write_text(json.dumps(report, indent=2), encoding="utf-8")
    print(f"\nSaved full JSON benchmark report to: {out_file}")


if __name__ == "__main__":
    main()
