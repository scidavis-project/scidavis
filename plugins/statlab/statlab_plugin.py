"""Hypothesis Tests, Correlation Matrix, PCA & Pair Plot plugin for SciDAVis 3.x.

Scriptable API:
    import statlab_plugin as sl
    sl.ttest_1samp(y, popmean=0.0)
    sl.ttest_2samp(y1, y2, equal_var=False)
    sl.ttest_paired(y1, y2)
    sl.anova_oneway([g1, g2, g3], ["A", "B", "C"])
    sl.normality_tests(y)
    sl.correlation_matrix(table, ["a", "b", "c"], method="pearson", make_outputs=True)
    sl.run_pca(table, ["a", "b", "c"], standardize=True, make_outputs=True)
    sl.pair_plot(table, ["a", "b", "c"])
"""
import math

import numpy as np
from PyQt6 import QtCore, QtWidgets

import scidavisPlugins as sp
import scidavisPluginUi as ui
import scidavisTables as st

try:
    from scipy import stats as _stats
    HAS_SCIPY = True
except Exception:
    _stats = None
    HAS_SCIPY = False

Qt = QtCore.Qt
T, N = sp.translator(__file__), sp.mark


def _clean_1d(a):
    arr = np.asarray(a, dtype=float)
    arr = arr[np.isfinite(arr)]
    return arr


def _normal_sf_2sided(z):
    return math.erfc(abs(float(z)) / math.sqrt(2.0))


def _t_crit_95(df):
    if HAS_SCIPY and df > 0:
        return float(_stats.t.ppf(0.975, df))
    return 1.959963984540054


# ---- Hypothesis Tests -----------------------------------------------------------------------------------
def ttest_1samp(y, popmean=0.0):
    """One-sample t-test against popmean."""
    y = _clean_1d(y)
    n = len(y)
    if n < 2:
        raise ValueError(T("Need at least 2 finite values."))
    mean = float(np.mean(y))
    sd = float(np.std(y, ddof=1))
    se = sd / math.sqrt(n)
    df = n - 1
    if HAS_SCIPY:
        res = _stats.ttest_1samp(y, float(popmean))
        t_stat, p_val = float(res.statistic), float(res.pvalue)
    else:
        t_stat = (mean - float(popmean)) / se if se > 0 else math.copysign(math.inf, mean - float(popmean))
        p_val = _normal_sf_2sided(t_stat)
    crit = _t_crit_95(df)
    cohen_d = (mean - float(popmean)) / sd if sd > 0 else math.nan
    return {
        "test": "One-sample t-test",
        "n": n, "df": float(df), "mean": mean, "sd": sd, "se": se,
        "popmean": float(popmean), "t": t_stat, "p": p_val,
        "ci95": (mean - crit * se, mean + crit * se), "cohen_d": cohen_d,
    }


def ttest_2samp(y1, y2, equal_var=False):
    """Two-sample Student/Welch t-test plus Mann-Whitney U test."""
    a, b = _clean_1d(y1), _clean_1d(y2)
    na, nb = len(a), len(b)
    if na < 2 or nb < 2:
        raise ValueError(T("Each sample needs at least 2 finite values."))
    ma, mb = float(np.mean(a)), float(np.mean(b))
    va, vb = float(np.var(a, ddof=1)), float(np.var(b, ddof=1))
    diff = ma - mb
    if equal_var:
        df = float(na + nb - 2)
        sp2 = ((na - 1) * va + (nb - 1) * vb) / df
        se = math.sqrt(sp2 * (1.0 / na + 1.0 / nb))
    else:
        se2 = va / na + vb / nb
        se = math.sqrt(se2)
        num = se2 * se2
        den = ((va / na) ** 2) / (na - 1) + ((vb / nb) ** 2) / (nb - 1)
        df = num / den if den > 0 else float(na + nb - 2)

    if HAS_SCIPY:
        tr = _stats.ttest_ind(a, b, equal_var=equal_var)
        t_stat, p_val = float(tr.statistic), float(tr.pvalue)
        mw = _stats.mannwhitneyu(a, b, alternative="two-sided")
        u_stat, mw_p = float(mw.statistic), float(mw.pvalue)
    else:
        t_stat = diff / se if se > 0 else 0.0
        p_val = _normal_sf_2sided(t_stat)
        u_stat, mw_p = math.nan, math.nan

    pooled_sd = math.sqrt(((na - 1) * va + (nb - 1) * vb) / max(1, na + nb - 2))
    cohen_d = diff / pooled_sd if pooled_sd > 0 else math.nan
    crit = _t_crit_95(df)
    return {
        "test": "Student t-test" if equal_var else "Welch t-test",
        "n1": na, "n2": nb, "mean1": ma, "mean2": mb, "diff": diff,
        "df": df, "t": t_stat, "p": p_val,
        "ci95": (diff - crit * se, diff + crit * se), "cohen_d": cohen_d,
        "mannwhitney_u": u_stat, "mannwhitney_p": mw_p,
    }


def ttest_paired(y1, y2):
    """Paired t-test plus Wilcoxon signed-rank test."""
    x1 = np.asarray(y1, dtype=float)
    x2 = np.asarray(y2, dtype=float)
    n_min = min(len(x1), len(x2))
    x1, x2 = x1[:n_min], x2[:n_min]
    m = np.isfinite(x1) & np.isfinite(x2)
    x1, x2 = x1[m], x2[m]
    n = len(x1)
    if n < 2:
        raise ValueError(T("Need at least 2 finite paired observations."))
    d = x1 - x2
    md = float(np.mean(d))
    sd = float(np.std(d, ddof=1))
    se = sd / math.sqrt(n)
    df = float(n - 1)
    if HAS_SCIPY:
        tr = _stats.ttest_rel(x1, x2)
        t_stat, p_val = float(tr.statistic), float(tr.pvalue)
        nz = d[d != 0]
        if len(nz) >= 1:
            wr = _stats.wilcoxon(nz)
            w_stat, w_p = float(wr.statistic), float(wr.pvalue)
        else:
            w_stat, w_p = 0.0, 1.0
    else:
        t_stat = md / se if se > 0 else 0.0
        p_val = _normal_sf_2sided(t_stat)
        w_stat, w_p = math.nan, math.nan

    crit = _t_crit_95(df)
    cohen_dz = md / sd if sd > 0 else math.nan
    return {
        "test": "Paired t-test",
        "n": n, "df": df, "mean_diff": md, "sd_diff": sd, "se_diff": se,
        "t": t_stat, "p": p_val,
        "ci95": (md - crit * se, md + crit * se), "cohen_dz": cohen_dz,
        "wilcoxon_w": w_stat, "wilcoxon_p": w_p,
    }


def anova_oneway(groups, names=None):
    """One-way ANOVA + Kruskal-Wallis + Tukey HSD pairwise comparisons."""
    cleaned = [_clean_1d(g) for g in groups]
    if len(cleaned) < 2:
        raise ValueError(T("Select at least 2 groups for ANOVA."))
    for idx, g in enumerate(cleaned):
        if len(g) < 2:
            raise ValueError(T("Group %d needs at least 2 finite values.", idx + 1))
    k = len(cleaned)
    names = list(names) if names is not None else [f"G{i + 1}" for i in range(k)]

    all_vals = np.concatenate(cleaned)
    N_tot = len(all_vals)
    grand_mean = float(np.mean(all_vals))
    ss_between = sum(len(g) * (float(np.mean(g)) - grand_mean) ** 2 for g in cleaned)
    ss_within = sum(float(np.sum((g - np.mean(g)) ** 2)) for g in cleaned)
    ss_total = ss_between + ss_within
    df_b = k - 1
    df_w = N_tot - k
    ms_b = ss_between / df_b
    ms_w = ss_within / df_w if df_w > 0 else math.nan
    f_stat = ms_b / ms_w if (ms_w and ms_w > 0) else math.nan
    eta2 = ss_between / ss_total if ss_total > 0 else math.nan

    if HAS_SCIPY:
        ar = _stats.f_oneway(*cleaned)
        f_stat, f_p = float(ar.statistic), float(ar.pvalue)
        kr = _stats.kruskal(*cleaned)
        kw_h, kw_p = float(kr.statistic), float(kr.pvalue)
    else:
        f_p, kw_h, kw_p = math.nan, math.nan, math.nan

    # Tukey HSD post-hoc
    tukey_rows = []
    if HAS_SCIPY and hasattr(_stats, "tukey_hsd"):
        tk = _stats.tukey_hsd(*cleaned)
        for i in range(k):
            for j in range(i + 1, k):
                diff = float(np.mean(cleaned[i]) - np.mean(cleaned[j]))
                padj = float(tk.pvalue[i, j])
                tukey_rows.append({
                    "g1": names[i], "g2": names[j], "diff": diff,
                    "p_adj": padj, "significant": padj < 0.05,
                })
    else:
        # Bonferroni fallback
        m_pairs = k * (k - 1) / 2.0
        for i in range(k):
            for j in range(i + 1, k):
                diff = float(np.mean(cleaned[i]) - np.mean(cleaned[j]))
                se = math.sqrt(ms_w * (1.0 / len(cleaned[i]) + 1.0 / len(cleaned[j]))) if ms_w > 0 else math.nan
                t_ij = diff / se if se > 0 else 0.0
                p_raw = float(2.0 * _stats.t.sf(abs(t_ij), df_w)) if HAS_SCIPY else _normal_sf_2sided(t_ij)
                padj = min(1.0, p_raw * m_pairs)
                tukey_rows.append({
                    "g1": names[i], "g2": names[j], "diff": diff,
                    "p_adj": padj, "significant": padj < 0.05,
                })

    return {
        "k": k, "n_total": N_tot, "df_between": df_b, "df_within": df_w,
        "F": f_stat, "p": f_p, "eta2": eta2,
        "kruskal_h": kw_h, "kruskal_p": kw_p,
        "tukey": tukey_rows,
    }


def normality_tests(y):
    """Shapiro-Wilk and Kolmogorov-Smirnov normality tests + skewness/kurtosis."""
    y = _clean_1d(y)
    n = len(y)
    if n < 3:
        raise ValueError(T("Need at least 3 finite values for normality tests."))
    mean = float(np.mean(y))
    sd = float(np.std(y, ddof=1))
    if HAS_SCIPY:
        sw = _stats.shapiro(y[:5000])
        sw_w, sw_p = float(sw.statistic), float(sw.pvalue)
        ks = _stats.kstest((y - mean) / sd, "norm") if sd > 0 else None
        ks_d, ks_p = (float(ks.statistic), float(ks.pvalue)) if ks is not None else (math.nan, math.nan)
        skew = float(_stats.skew(y, bias=False))
        kurt = float(_stats.kurtosis(y, bias=False))
    else:
        sw_w = sw_p = ks_d = ks_p = math.nan
        z = (y - mean) / sd if sd > 0 else np.zeros_like(y)
        skew = float(np.mean(z ** 3))
        kurt = float(np.mean(z ** 4) - 3.0)
    return {
        "n": n, "mean": mean, "sd": sd, "skewness": skew, "excess_kurtosis": kurt,
        "shapiro_w": sw_w, "shapiro_p": sw_p, "ks_d": ks_d, "ks_p": ks_p,
    }


# ---- Correlation Matrix ---------------------------------------------------------------------------------
def _read_numeric_matrix(table, cols):
    if len(cols) < 2:
        raise ValueError(T("Select at least 2 numeric columns."))
    out_mask = table.excluded()
    raw = []
    for name in cols:
        c = st.read_column(table, name)
        if c.kind != "n":
            raise ValueError(T("Column %s has no numbers.", c.name))
        v = np.where(c.masked | out_mask, math.nan, c.values)
        raw.append(v)
    M = np.column_stack(raw)
    return M


def correlation_matrix(table, cols, method="pearson", make_outputs=True):
    """Compute correlation matrix R and two-sided p-value matrix P."""
    M = _read_numeric_matrix(table, cols)
    k = len(cols)
    R = np.eye(k, dtype=float)
    P = np.zeros((k, k), dtype=float)
    for i in range(k):
        for j in range(i + 1, k):
            valid = np.isfinite(M[:, i]) & np.isfinite(M[:, j])
            x, y = M[valid, i], M[valid, j]
            if len(x) < 3:
                r, p = math.nan, math.nan
            elif method == "spearman" and HAS_SCIPY:
                res = _stats.spearmanr(x, y)
                r, p = float(res.statistic), float(res.pvalue)
            elif method == "kendall" and HAS_SCIPY:
                res = _stats.kendalltau(x, y)
                r, p = float(res.statistic), float(res.pvalue)
            else:
                if HAS_SCIPY:
                    res = _stats.pearsonr(x, y)
                    r, p = float(res.statistic), float(res.pvalue)
                else:
                    r = float(np.corrcoef(x, y)[0, 1])
                    p = math.nan
            R[i, j] = R[j, i] = r
            P[i, j] = P[j, i] = p

    out = {"cols": list(cols), "method": method, "R": R, "P": P}
    if make_outputs:
        import __main__
        tcols = [st.Column("Variable", "t", list(cols), role="X")]
        for j, name in enumerate(cols):
            tcols.append(st.Column(name, "n", R[:, j], role="Y"))
        out["table"] = st.make_table("%s-Corr-%s" % (table.name(), method), tcols)

        pcols = [st.Column("Variable", "t", list(cols), role="X")]
        for j, name in enumerate(cols):
            pcols.append(st.Column("p_" + name, "n", P[:, j], role="Y"))
        out["p_table"] = st.make_table("%s-CorrP-%s" % (table.name(), method), pcols)

        mat = __main__.app.newMatrix("%s-CorrMap" % table.name(), k, k)
        mat.setCoordinates(0.5, k + 0.5, 0.5, k + 0.5)
        for r_i in range(k):
            for c_i in range(k):
                val = R[r_i, c_i]
                mat.setCell(r_i + 1, c_i + 1, float(val) if math.isfinite(val) else 0.0)
        g = __main__.app.plotColorMap(mat)
        if g and g.activeLayer():
            g.activeLayer().setTitle("%s Correlation (%s)" % (method.capitalize(), table.name()))
        out["matrix"] = mat
        out["graph"] = g
    return out


# ---- PCA ------------------------------------------------------------------------------------------------
def run_pca(table, cols, standardize=True, make_outputs=True):
    """Run Principal Component Analysis (SVD) on selected numeric columns."""
    M = _read_numeric_matrix(table, cols)
    valid = np.all(np.isfinite(M), axis=1)
    X = M[valid]
    n, p = X.shape
    if n < 3:
        raise ValueError(T("Need at least 3 complete rows without missing values for PCA."))

    Xc = X - np.mean(X, axis=0)
    if standardize:
        sd = np.std(Xc, axis=0, ddof=1)
        sd = np.where(sd > 0, sd, 1.0)
        Xc = Xc / sd

    U, S, Vt = np.linalg.svd(Xc, full_matrices=False)
    eigenvalues = (S ** 2) / max(1, n - 1)
    total_var = float(np.sum(eigenvalues))
    explained = (eigenvalues / total_var * 100.0) if total_var > 0 else np.zeros_like(eigenvalues)
    cumulative = np.cumsum(explained)
    scores = U * S
    loadings = Vt.T  # shape (p, n_components)

    out = {
        "cols": list(cols), "n_rows": n, "eigenvalues": eigenvalues,
        "explained_pct": explained, "cumulative_pct": cumulative,
        "scores": scores, "loadings": loadings,
    }
    if make_outputs:
        import __main__
        nc = len(eigenvalues)
        pc_idx = np.arange(1, nc + 1, dtype=float)
        var_t = st.make_table(table.name() + "-PCA-Variance", [
            st.Column("PC", "n", pc_idx, role="X"),
            st.Column("Eigenvalue", "n", eigenvalues, role="Y"),
            st.Column("ExplainedPct", "n", explained, "%", role="Y"),
            st.Column("CumulativePct", "n", cumulative, "%", role="Y"),
        ])
        sc_cols = [st.Column("PC%d" % (j + 1), "n", scores[:, j],
                             role="X" if j == 0 else "Y") for j in range(nc)]
        scores_t = st.make_table(table.name() + "-PCA-Scores", sc_cols)

        ld_cols = [st.Column("Variable", "t", list(cols), role="X")] + [
            st.Column("PC%d" % (j + 1), "n", loadings[:, j], role="Y") for j in range(nc)
        ]
        loadings_t = st.make_table(table.name() + "-PCA-Loadings", ld_cols)

        # Scree plot
        g_scree = __main__.app.plot(var_t, "ExplainedPct", 2)
        if g_scree and g_scree.activeLayer():
            g_scree.activeLayer().setTitle(T("PCA Scree Plot (%s)") % table.name())
            g_scree.activeLayer().setXAxisTitle("PC")
            g_scree.activeLayer().setYAxisTitle(T("Explained Variance (%)"))
        # PC1 vs PC2 score scatter plot
        g_scores = None
        if nc >= 2:
            g_scores = __main__.app.plot(scores_t, "PC2", 1)
            if g_scores and g_scores.activeLayer():
                g_scores.activeLayer().setTitle(T("PCA Scores (%s)") % table.name())
                g_scores.activeLayer().setXAxisTitle("PC1 (%.1f%%)" % explained[0])
                g_scores.activeLayer().setYAxisTitle("PC2 (%.1f%%)" % explained[1])
        out.update({"variance_table": var_t, "scores_table": scores_t,
                    "loadings_table": loadings_t, "scree_graph": g_scree, "scores_graph": g_scores})
    return out


# ---- Pair Plot (Scatter Matrix) -------------------------------------------------------------------------
def pair_plot(table, cols):
    """Create a k x k multi-layer scatter matrix with histograms on the diagonal."""
    import __main__
    cols = list(cols)
    k = len(cols)
    if k < 2:
        raise ValueError(T("Select at least 2 numeric columns for a Pair Plot."))
    if k > 6:
        raise ValueError(T("Pair Plot supports up to 6 columns at once for readability."))
    for name in cols:
        c = st.read_column(table, name)
        if c.kind != "n":
            raise ValueError(T("Column %s has no numbers.", c.name))

    # Build a clean helper table with explicit copies so X/Y pairing is unambiguous
    M = _read_numeric_matrix(table, cols)
    valid = np.all(np.isfinite(M), axis=1)
    X = M[valid]
    if X.shape[0] < 2:
        raise ValueError(T("Need at least 2 complete rows for a Pair Plot."))

    ml = __main__.app.newGraph(table.name() + "-PairPlot")
    ml.setCols(k)
    ml.setRows(k)
    while len(ml.layers()) < k * k:
        ml.addLayer()
    ml.arrangeLayers(True)

    tname = table.name()
    for row in range(k):
        for col in range(k):
            layer_idx = row * k + col + 1
            layer = ml.layer(layer_idx)
            if layer is None:
                continue
            if row == col:
                # Diagonal: histogram of cols[row]
                vals = X[:, row]
                counts, edges = np.histogram(vals, bins=max(5, min(20, int(round(math.sqrt(len(vals)))))))
                centers = 0.5 * (edges[:-1] + edges[1:])
                ht = st.make_table("%s_hist_%s" % (tname, cols[row]), [
                    st.Column("bin", "n", centers, role="X"),
                    st.Column("count", "n", counts.astype(float), role="Y"),
                ])
                ht.hide()
                layer.insertCurve(ht, "bin", "count", 3)  # VerticalBars
                layer.setTitle(cols[row])
            else:
                # Off-diagonal: scatter cols[col] (X) vs cols[row] (Y)
                layer.insertCurve(table, cols[col], cols[row], 1)  # Scatter
                layer.setTitle("")
            layer.removeLegend()
            layer.setXAxisTitle(cols[col] if row == k - 1 else "")
            layer.setYAxisTitle(cols[row] if col == 0 else "")
            layer.updatePlot()
    return ml


# ---- Tabbed Dialog --------------------------------------------------------------------------------------
class StatLabDialog(QtWidgets.QDialog):
    def __init__(self, parent=None):
        super().__init__(parent)
        self.setObjectName("StatLabDialog")
        self.setWindowTitle(T("Statistics & Multivariate"))
        self.resize(650, 560)
        lay = QtWidgets.QVBoxLayout(self)

        top = QtWidgets.QFormLayout()
        self.pick = ui.ColumnPicker(top, [], self)
        lay.addLayout(top)

        self.tabs = QtWidgets.QTabWidget()
        lay.addWidget(self.tabs, 1)

        # ---- Tab 1: Hypothesis Tests ----
        t_tab = QtWidgets.QWidget()
        tl = QtWidgets.QVBoxLayout(t_tab)
        tf = QtWidgets.QFormLayout()
        self.test_kind = QtWidgets.QComboBox()
        self.test_kind.addItem(T("One-sample t-test"), "1samp")
        self.test_kind.addItem(T("Two-sample Welch t-test + Mann-Whitney U"), "2welch")
        self.test_kind.addItem(T("Two-sample Student t-test + Mann-Whitney U"), "2student")
        self.test_kind.addItem(T("Paired t-test + Wilcoxon signed-rank"), "paired")
        self.test_kind.addItem(T("One-way ANOVA + Tukey HSD + Kruskal-Wallis"), "anova")
        self.test_kind.addItem(T("Normality (Shapiro-Wilk & Kolmogorov-Smirnov)"), "norm")
        self.col_a = QtWidgets.QComboBox()
        self.col_b = QtWidgets.QComboBox()
        self.popmean = QtWidgets.QDoubleSpinBox()
        self.popmean.setRange(-1e12, 1e12)
        self.popmean.setDecimals(6)
        self.popmean.setValue(0.0)
        tf.addRow(T("Test"), self.test_kind)
        tf.addRow(T("Column 1"), self.col_a)
        tf.addRow(T("Column 2"), self.col_b)
        tf.addRow(T("Reference mean (1-sample)"), self.popmean)
        tl.addLayout(tf)
        self.anova_list = QtWidgets.QListWidget()
        self.anova_list.setMaximumHeight(110)
        tl.addWidget(QtWidgets.QLabel(T("Columns for ANOVA (check 2+):")))
        tl.addWidget(self.anova_list)
        self.tabs.addTab(t_tab, T("Hypothesis Tests"))

        # ---- Tab 2: Correlation / PCA / Pair Plot ----
        m_tab = QtWidgets.QWidget()
        ml = QtWidgets.QVBoxLayout(m_tab)
        ml.addWidget(QtWidgets.QLabel(T("Select numeric columns (2+):")))
        self.multi_list = QtWidgets.QListWidget()
        ml.addWidget(self.multi_list, 1)
        mf = QtWidgets.QFormLayout()
        self.multi_action = QtWidgets.QComboBox()
        self.multi_action.addItem(T("Correlation Matrix + Heatmap"), "corr")
        self.multi_action.addItem(T("Principal Component Analysis (PCA)"), "pca")
        self.multi_action.addItem(T("Pair Plot (Scatter Matrix)"), "pair")
        self.corr_method = QtWidgets.QComboBox()
        self.corr_method.addItem("Pearson", "pearson")
        self.corr_method.addItem("Spearman", "spearman")
        self.corr_method.addItem("Kendall", "kendall")
        self.pca_std = QtWidgets.QCheckBox(T("Standardize variables (z-score) for PCA"))
        self.pca_std.setChecked(True)
        mf.addRow(T("Analysis"), self.multi_action)
        mf.addRow(T("Correlation method"), self.corr_method)
        mf.addRow("", self.pca_std)
        ml.addLayout(mf)
        self.tabs.addTab(m_tab, T("Correlation / PCA / Pair Plot"))

        self.output = QtWidgets.QPlainTextEdit()
        self.output.setObjectName("statOutput")
        self.output.setReadOnly(True)
        self.output.setMinimumHeight(140)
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

        self.pick.changed.connect(self._fill_cols)
        self.test_kind.currentIndexChanged.connect(self._update_test_controls)
        self._fill_cols()
        self._update_test_controls()

    def _num_cols(self, t):
        if t is None:
            return []
        return [n for n in t.names() if t.column(n).columnMode() == "Numeric"]

    def _fill_cols(self):
        t = self.pick.table()
        cols = self._num_cols(t)
        for box in (self.col_a, self.col_b):
            box.clear()
            box.addItems(cols)
        if len(cols) >= 2:
            self.col_b.setCurrentIndex(1)
        for lw in (self.anova_list, self.multi_list):
            lw.clear()
            for i, name in enumerate(cols):
                it = QtWidgets.QListWidgetItem(name)
                it.setFlags(Qt.ItemFlag.ItemIsEnabled | Qt.ItemFlag.ItemIsSelectable | Qt.ItemFlag.ItemIsUserCheckable)
                it.setCheckState(Qt.CheckState.Checked if i < 4 else Qt.CheckState.Unchecked)
                lw.addItem(it)

    def _update_test_controls(self):
        k = self.test_kind.currentData()
        self.col_a.setEnabled(k != "anova")
        self.col_b.setEnabled(k in ("2welch", "2student", "paired"))
        self.popmean.setEnabled(k == "1samp")
        self.anova_list.setEnabled(k == "anova")

    @staticmethod
    def _checked(lw):
        return [lw.item(i).text() for i in range(lw.count())
                if lw.item(i).checkState() == Qt.CheckState.Checked]

    def run_current(self):
        t = self.pick.table()
        if t is None:
            self.note.setText(T("There is no table."))
            return
        try:
            if self.tabs.currentIndex() == 0:
                self._run_hypothesis(t)
            else:
                self._run_multivariate(t)
            self.note.setText(T("Done."))
        except Exception as e:
            self.note.setText(str(e))

    def _col_vals(self, t, name):
        c = st.read_column(t, name)
        out = t.excluded()
        return np.where(c.masked | out, math.nan, c.values)

    def _run_hypothesis(self, t):
        k = self.test_kind.currentData()
        lines = []
        if k == "1samp":
            a = self._col_vals(t, self.col_a.currentText())
            r = ttest_1samp(a, self.popmean.value())
            lines = [
                f"{r['test']} ({self.col_a.currentText()} vs {r['popmean']:.6g})",
                f"n = {r['n']}, mean = {r['mean']:.6g}, SD = {r['sd']:.6g}, SE = {r['se']:.6g}",
                f"t({r['df']:.0f}) = {r['t']:.6g}, p = {r['p']:.6g}, Cohen's d = {r['cohen_d']:.4g}",
                f"95% CI = [{r['ci95'][0]:.6g}, {r['ci95'][1]:.6g}]",
            ]
        elif k in ("2welch", "2student"):
            a = self._col_vals(t, self.col_a.currentText())
            b = self._col_vals(t, self.col_b.currentText())
            r = ttest_2samp(a, b, equal_var=(k == "2student"))
            lines = [
                f"{r['test']} ({self.col_a.currentText()} vs {self.col_b.currentText()})",
                f"n1 = {r['n1']}, mean1 = {r['mean1']:.6g} | n2 = {r['n2']}, mean2 = {r['mean2']:.6g}",
                f"diff = {r['diff']:.6g}, 95% CI = [{r['ci95'][0]:.6g}, {r['ci95'][1]:.6g}]",
                f"t({r['df']:.2f}) = {r['t']:.6g}, p = {r['p']:.6g}, Cohen's d = {r['cohen_d']:.4g}",
                f"Mann-Whitney U = {r['mannwhitney_u']:.6g}, p = {r['mannwhitney_p']:.6g}",
            ]
        elif k == "paired":
            a = self._col_vals(t, self.col_a.currentText())
            b = self._col_vals(t, self.col_b.currentText())
            r = ttest_paired(a, b)
            lines = [
                f"{r['test']} ({self.col_a.currentText()} - {self.col_b.currentText()})",
                f"n = {r['n']}, mean diff = {r['mean_diff']:.6g}, SD = {r['sd_diff']:.6g}",
                f"95% CI = [{r['ci95'][0]:.6g}, {r['ci95'][1]:.6g}]",
                f"t({r['df']:.0f}) = {r['t']:.6g}, p = {r['p']:.6g}, Cohen's dz = {r['cohen_dz']:.4g}",
                f"Wilcoxon W = {r['wilcoxon_w']:.6g}, p = {r['wilcoxon_p']:.6g}",
            ]
        elif k == "anova":
            cols = self._checked(self.anova_list)
            groups = [self._col_vals(t, c) for c in cols]
            r = anova_oneway(groups, cols)
            lines = [
                f"One-way ANOVA ({', '.join(cols)})",
                f"F({r['df_between']}, {r['df_within']}) = {r['F']:.6g}, p = {r['p']:.6g}, eta^2 = {r['eta2']:.4g}",
                f"Kruskal-Wallis H = {r['kruskal_h']:.6g}, p = {r['kruskal_p']:.6g}",
                "Tukey HSD post-hoc:",
            ]
            for row in r["tukey"]:
                star = " *" if row["significant"] else ""
                lines.append(f"  {row['g1']} - {row['g2']}: diff = {row['diff']:.5g}, p_adj = {row['p_adj']:.5g}{star}")
            st.make_table(t.name() + "-TukeyHSD", [
                st.Column("Group1", "t", [x["g1"] for x in r["tukey"]], role="X"),
                st.Column("Group2", "t", [x["g2"] for x in r["tukey"]], role="noDesignation"),
                st.Column("Diff", "n", np.array([x["diff"] for x in r["tukey"]], float), role="Y"),
                st.Column("p_adj", "n", np.array([x["p_adj"] for x in r["tukey"]], float), role="Y"),
            ])
        else:
            a = self._col_vals(t, self.col_a.currentText())
            r = normality_tests(a)
            lines = [
                f"Normality tests ({self.col_a.currentText()}, n = {r['n']})",
                f"mean = {r['mean']:.6g}, SD = {r['sd']:.6g}, skewness = {r['skewness']:.4g}, excess kurtosis = {r['excess_kurtosis']:.4g}",
                f"Shapiro-Wilk W = {r['shapiro_w']:.6g}, p = {r['shapiro_p']:.6g}",
                f"Kolmogorov-Smirnov D = {r['ks_d']:.6g}, p = {r['ks_p']:.6g}",
            ]
        self.output.setPlainText("\n".join(lines))

    def _run_multivariate(self, t):
        cols = self._checked(self.multi_list)
        act = self.multi_action.currentData()
        if act == "corr":
            r = correlation_matrix(t, cols, method=self.corr_method.currentData(), make_outputs=True)
            lines = [f"{r['method'].capitalize()} Correlation Matrix ({', '.join(cols)}):"]
            for i, name in enumerate(cols):
                vals = "  ".join(f"{r['R'][i, j]:+.3f}" for j in range(len(cols)))
                lines.append(f"  {name:>12s}: {vals}")
            self.output.setPlainText("\n".join(lines))
        elif act == "pca":
            r = run_pca(t, cols, standardize=self.pca_std.isChecked(), make_outputs=True)
            lines = [f"PCA ({r['n_rows']} complete rows, {len(cols)} variables, standardize={self.pca_std.isChecked()}):"]
            for i, (ev, pct, cum) in enumerate(zip(r["eigenvalues"], r["explained_pct"], r["cumulative_pct"])):
                lines.append(f"  PC{i + 1}: eigenvalue = {ev:.5g}, explained = {pct:.2f}%, cumulative = {cum:.2f}%")
            self.output.setPlainText("\n".join(lines))
        else:
            ml = pair_plot(t, cols)
            self.output.setPlainText(f"Pair Plot created: {ml.name()} ({len(cols)} x {len(cols)} grid)")


def show():
    return ui.show_once("statlab.dialog", lambda: StatLabDialog(sp.window()))
