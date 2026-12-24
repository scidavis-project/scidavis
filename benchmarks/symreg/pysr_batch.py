"""Runs a list of PySR searches in one process (the Python of an environment with PySR).
Started by run_benchmarks.py --only pysr:  <venv python> -I pysr_batch.py jobs.json out.json"""
import json
import sys
import time


def main(fin, fout):
    import numpy as np
    import pysr
    from pysr import PySRRegressor

    with open(fin, encoding="utf-8") as f:
        d = json.load(f)

    def search(job, seconds):
        kw = {}
        if job["X_units"]:
            kw = dict(dimensional_constraint_penalty=1e5, dimensionless_constants_only=True)
        m = PySRRegressor(
            niterations=10**6, timeout_in_seconds=seconds, maxsize=d["maxsize"],
            binary_operators=d["binary"], unary_operators=d["unary"], random_state=job["seed"],
            parallelism="serial", precision=64, progress=False, verbosity=0, temp_equation_file=True, **kw)
        t = time.perf_counter()
        m.fit(np.array(job["X"]).T, np.array(job["y"]), weights=1.0 / np.array(job["sigma"]) ** 2,
              variable_names=job["names"], X_units=job["X_units"], y_units=job["y_units"])
        return [str(e) for e in m.equations_["equation"]], time.perf_counter() - t

    for with_units in (False, True):  # compilation is not part of the search time
        for job in [j for j in d["jobs"] if bool(j["X_units"]) == with_units][:1]:
            search(job, 2)
    out = []
    for job in d["jobs"]:
        eqs, sec = search(job, d["seconds"])
        out.append({"equations": eqs, "sec": sec})
    with open(fout, "w", encoding="utf-8") as f:
        json.dump({"pysr": pysr.__version__, "results": out}, f)


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
