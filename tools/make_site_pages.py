#!/usr/bin/env python3
"""Generate the guide pages and the Ukrainian home page of the site (docs/), the sitemap,
and patch the guide links + hreflang into docs/index.html. Run from the repo root:
    python tools/make_site_pages.py
Style is taken from the <style> block of docs/index.html, so the pages always match it."""
import re, html, datetime, pathlib

ROOT = pathlib.Path(__file__).resolve().parent.parent / "docs"
U = "https://scidavis-project.github.io/scidavis/"
R = "https://github.com/scidavis-project/scidavis"
TODAY = datetime.date.today().isoformat()
index = (ROOT / "index.html").read_text(encoding="utf-8")
CSS = re.search(r"<style>(.*?)</style>", index, re.S).group(1)
CSS += ".crumbs{font-size:14px;color:var(--muted);margin:22px 0 0}.art{max-width:780px;margin:0 auto;padding:12px 20px 40px}.art h1{font-size:34px;line-height:1.2}.art h2{font-size:24px;margin-top:34px}.art img{max-width:100%;height:auto;border:1px solid var(--line);border-radius:10px}.art table{border-collapse:collapse;width:100%;font-size:15px}.art th,.art td{border:1px solid var(--line);padding:8px 10px;text-align:left;vertical-align:top}.art th{background:var(--card)}.more ul{padding-left:20px}"

PAGES = {
 "en": [
  dict(slug="origin-alternative", nav="Origin alternative", title="Free Origin alternative for data analysis and graphs: SciDAVis",
   desc="SciDAVis is a free, open-source alternative to Origin and QtiPlot for tables, publication-quality graphs, curve fitting and Python scripting. Portable, no installer.",
   h1="SciDAVis as a free alternative to Origin", img=("img/graph-en.png","A damped oscillation plot with a LaTeX title made in SciDAVis"),
   body="""
<p>Many labs use Origin or QtiPlot for the same daily work: put measurements into a table, draw a graph, fit a curve, export a figure for a paper. <b>SciDAVis</b> does this work and is free (GNU GPL), open source and portable: unzip the archive and run <code>scidavis.exe</code>. SciDAVis is in the same family as QtiPlot (it started as a fork), so its tables, plots and fits will look familiar.</p>
<h2>What you can do with it</h2>
<ul>
<li><b>Tables and matrices</b> with formulas, column roles, sorting, statistics, text and CSV import.</li>
<li><b>2D and 3D graphs:</b> lines, symbols, bars, pie, vectors, contour plots, surfaces.</li>
<li><b>Curve fitting:</b> linear, polynomial, exponential, Gaussian and other built-in fits, your own functions, and scipy. See the <a href="nonlinear-fit.html">nonlinear fit guide</a>.</li>
<li><b>Figures for papers:</b> PNG, PDF, SVG, EPS with width presets in millimetres. See <a href="export-figures.html">exporting figures</a>.</li>
<li><b>LaTeX in labels:</b> formulas in titles, axes and legends without a TeX installation. See <a href="latex-labels.html">LaTeX labels</a>.</li>
<li><b>Python and IPython</b> inside the program, with numpy and scipy, working on the live project.</li>
<li><b>Origin projects</b> can be imported, and the SciDAVis project format is unchanged from earlier versions.</li>
</ul>
<h2>Where it is different</h2>
<table><tr><th></th><th>SciDAVis 3</th></tr>
<tr><td>Price and licence</td><td>Free, GNU GPL 2 or later, source on GitHub</td></tr>
<tr><td>Installation</td><td>Portable zip for Windows 10/11 (64 bit); settings in one file next to the program; no registry entries</td></tr>
<tr><td>Scripting</td><td>Python 3 with numpy, scipy and IPython built in; optional (delete the Python folder for a smaller program)</td></tr>
<tr><td>Interface</td><td>Qt 6, light and dark theme, HiDPI</td></tr>
</table>
<h2>An honest note</h2>
<p>SciDAVis is a smaller project than commercial packages. It has no cloud features, no batch report designer and no built-in signal-processing suite comparable to the largest products; for the usual lab workflow of tables, graphs and fits it is enough, and Python covers the rest. The program is not code-signed yet, so Windows SmartScreen may ask for confirmation on the first start.</p>
<p><a class="btn dl" href="%(R)s/releases/latest">Download SciDAVis</a> <a class="btn alt" href="%(U)s#tutorials">Video tutorials</a></p>"""),
  dict(slug="nonlinear-fit", nav="Fitting", title="Nonlinear curve fitting in SciDAVis: wizard and scipy example",
   desc="How to fit a nonlinear function to data in SciDAVis 3: the Fit Wizard, parameters with errors, R squared, and a ready scipy curve_fit script that draws the fitted curve.",
   h1="Nonlinear curve fitting in SciDAVis", img=("img/console-en.png","SciDAVis with a graph and the IPython console"),
   body="""
<p>There are two ways to fit a nonlinear model in SciDAVis 3: the <b>Fit Wizard</b> (choose a function, set start values, read the parameters) and <b>scipy</b> in the built-in IPython console. Both give the parameters with their errors and R&sup2;, and the fitted curve can be shown in the same graph as the data.</p>
<h2>1. The Fit Wizard</h2>
<ol>
<li>Put x and y into a table and draw a graph (symbols, no line).</li>
<li>Open the fit wizard from the <b>Analysis</b> menu, choose a built-in function (exponential, Gaussian, polynomial and others) or write your own formula.</li>
<li>Set the start values. For nonlinear models they matter: a bad start can end in a wrong minimum.</li>
<li>Run the fit. The result shows the parameters, their errors and R&sup2;; the curve is added to the graph.</li>
</ol>
<p>The video tutorial <a href="https://www.youtube.com/watch?v=sE2dufl3vCk">9. Nonlinear fit wizard</a> shows these steps, and <a href="https://www.youtube.com/watch?v=-Dbh948-ZuY">5. Linear regression</a> covers the linear case.</p>
<h2>2. scipy in the IPython console</h2>
<p>For anything unusual (weights, bounds, several models) it is convenient to use <code>scipy.optimize.curve_fit</code> directly. The example fits a damped oscillation, prints the parameters and creates a table and a graph. It is also in the repository as <a href="%(R)s/blob/main/examples/nonlinear_fit.py">examples/nonlinear_fit.py</a>.</p>
<pre>import numpy as np
from scipy.optimize import curve_fit

def model(t, A, tau, w, phi, c):
    return A * np.exp(-t / tau) * np.cos(w * t + phi) + c

# your own data: t = table("Table1"); x = t.col(1); y = t.col(2)
p0 = [1.5, 3.0, 5.5, 0.0, 0.0]                  # start values
popt, pcov = curve_fit(model, t, y, p0=p0)
perr = np.sqrt(np.diag(pcov))                   # standard errors
res = y - model(t, *popt)
r2 = 1 - np.sum(res**2) / np.sum((y - y.mean())**2)

tab = newTable("fit", 4, t.size)
tab.setNames(["t", "y", "fit", "residual"])
tab.setCol(1, t); tab.setCol(2, y)
tab.setCol(3, model(t, *popt)); tab.setCol(4, res)

g = plot(tab, "fit_y", 1)                       # data as symbols
g.activeLayer().insertCurve(tab, "fit_t", "fit_fit", 0)   # fit as a line</pre>
<p>Paste it in <b>Scripts &rarr; IPython Console</b>, or in a note and press <kbd>Ctrl+J</kbd>. See also <a href="latex-labels.html">LaTeX in the graph title</a> and <a href="export-figures.html">exporting the figure</a>.</p>
<p><a class="btn dl" href="%(R)s/releases/latest">Download SciDAVis</a></p>"""),
  dict(slug="export-figures", nav="Export", title="Export publication-quality figures from SciDAVis: PDF, SVG, EPS, pgfplots",
   desc="Export graphs from SciDAVis as PNG, PDF, SVG or EPS with a width in millimetres for a journal column, or as gnuplot and pgfplots (LaTeX) code.",
   h1="Exporting figures for papers from SciDAVis", img=("img/graph-en.png","A graph ready for export in SciDAVis"),
   body="""
<p>A figure for a journal must have the right width, sharp lines and fonts that match the text. SciDAVis exports graphs as <b>PNG, PDF, SVG and EPS</b>, with journal-width presets in <b>millimetres</b>, and can also write the graph as <b>gnuplot</b> or <b>pgfplots / LaTeX</b> code.</p>
<h2>From the menu</h2>
<p>Select the graph window and use <b>File &rarr; Export Graph &rarr; Current</b> (<kbd>Alt+G</kbd>); the <b>Export PDF</b> button is <kbd>Ctrl+Alt+P</kbd>. Choose the format (vector formats PDF, SVG and EPS stay sharp at any size), then the size: pick a width preset or type the width in millimetres. A single journal column is usually 80&ndash;90 mm, a double column 170&ndash;180 mm; check the instructions of your journal.</p>
<h2>From a script</h2>
<pre>g = plot(t, "y", 0)          # line plot of column y of table t
g.exportFigure("fig.pdf", 86)   # PDF, 86 mm wide</pre>
<p>This is handy to regenerate all figures after the data changed. Use the same call with <code>fig.svg</code>, <code>fig.eps</code> or <code>fig.png</code>.</p>
<h2>Into a LaTeX document</h2>
<p>Include the PDF with <code>\\includegraphics[width=\\columnwidth]{fig.pdf}</code>. If you want the graph to use exactly the fonts of the document, export it as <b>pgfplots code</b> and compile it together with your paper. Formulas in titles and labels can be written in LaTeX directly, see <a href="latex-labels.html">LaTeX labels</a>.</p>
<p><a class="btn dl" href="%(R)s/releases/latest">Download SciDAVis</a></p>"""),
  dict(slug="latex-labels", nav="LaTeX labels", title="LaTeX formulas in graph titles and axis labels: SciDAVis",
   desc="Write LaTeX formulas in graph titles, axis labels and legends in SciDAVis 3. Rendered with MicroTeX, no TeX installation needed.",
   h1="LaTeX formulas in graph titles and axis labels", img=("img/graph-en.png","A SciDAVis graph with a LaTeX formula in the title"),
   body="""
<p>Since version 3 SciDAVis renders LaTeX in titles, axis labels and legends. The formulas are drawn by the built-in <b>MicroTeX</b> engine, so you do <b>not</b> need a TeX installation, and the text stays sharp in vector export.</p>
<h2>In the interface</h2>
<p>Edit a title or an axis label and put the formula between dollar signs, for example <code>$e^{-t/4}\\cos 5t$</code>. Text outside the dollar signs stays ordinary text.</p>
<h2>From a script</h2>
<pre>l = g.activeLayer()
l.setTitle(r"$e^{-t/4}\\cos 5t$")
l.setAxisTitle(2, r"$t$, s")
l.setAxisTitle(0, r"$y(t)$")</pre>
<p>Use a raw string (<code>r"..."</code>) so that backslashes are kept. The nonlinear fit example sets the title <code>Nonlinear fit: $y=A\\,e^{-t/\\tau}\\cos(\\omega t+\\varphi)+c$</code>; see the <a href="nonlinear-fit.html">fit guide</a>.</p>
<p>When the figure is ready, <a href="export-figures.html">export it as PDF or SVG</a> with the width of your journal column.</p>
<p><a class="btn dl" href="%(R)s/releases/latest">Download SciDAVis</a></p>"""),
  dict(slug="plugins", nav="Plugins", title="SciDAVis plugins: fit workbench, peak fitting, error propagation, batch fit, symbolic regression",
   desc="SciDAVis 3.6 has plugins: fit workbench, peak fitting, error propagation with units, batch fit of many files, figure style and panel labels, symbolic regression. Write your own in Python.",
   h1="SciDAVis plugins", img=("img/console-en.png","SciDAVis 3 with a graph, the IPython console and the side panel"),
   body="""
<p>Since version 3.6 SciDAVis has <b>plugins</b>: a plugin is a folder with a <code>plugin.json</code> file and Python code. The program does not have to be rebuilt to add, change or remove one. Plugins add entries to the <b>Analysis</b> menu (or to <b>Scripting &rarr; Plugins</b>) and are ordinary Python with numpy, scipy and PyQt6, which are bundled with the program.</p>
<h2>Plugins that come with SciDAVis</h2>
<table>
<tr><th>Plugin</th><th>What it does</th></tr>
<tr><td><b>Fit workbench</b></td><td>Fit on one screen: several data sets with shared parameters, residuals, confidence and prediction bands, a table of the result in LaTeX. See also <a href="nonlinear-fit.html">nonlinear fitting</a>.</td></tr>
<tr><td><b>Peak fitting</b></td><td>Finds peaks and fits them together with the baseline: Gauss, Lorentz, pseudo-Voigt. Peaks are added and removed with the mouse.</td></tr>
<tr><td><b>Error propagation</b></td><td>Calculates a column from a formula together with its error (by derivatives or Monte Carlo) and checks the units, given as <code>[unit]</code> in the column comments.</td></tr>
<tr><td><b>Batch fit of files</b></td><td>Fits the same function to many text files and collects the parameters in one table.</td></tr>
<tr><td><b>Figure style and panel labels</b></td><td>Applies fonts and lines for print to the active graph, writes the units of the columns into the axis titles and labels the panels (a), (b), (c). See <a href="export-figures.html">exporting figures</a>.</td></tr>
<tr><td><b>Symbolic regression</b></td><td>Physics-informed search for an analytical formula for the data, with dimensional analysis, covariance matrices and physical priors. A native C++/GSL accelerator is used when its DLL is present.</td></tr>
</table>
<h2>Managing plugins</h2>
<p>Open <b>Scripting &rarr; Plugins &rarr; Manage plugins</b>. There you can switch plugins on and off, install one from a zip file and remove it. Updating the program keeps the plugins you installed. A plugin is code that runs with your rights, so install only plugins you trust.</p>
<h2>Write your own</h2>
<p>A plugin lives in <code>plugins/&lt;id&gt;/</code> next to the program. The program reads only <code>plugin.json</code> at start; the code is imported when a menu entry of the plugin is chosen.</p>
<pre>{
  "id": "hello",
  "name": {"en": "Hello", "uk": "Привіт"},
  "version": "1.0.0",
  "scidavis": "3.5",
  "module": "hello",
  "description": {"en": "Shows the number of tables."},
  "actions": [
    {"id": "open", "menu": "analysis", "call": "show",
     "text": {"en": "&amp;Hello..."}, "shortcut": "Ctrl+Alt+H"}
  ]
}</pre>
<p>and <code>hello.py</code>:</p>
<pre>import scidavisPlugins as sp

def show():
    sp.message(sp.tr({"en": "Tables: %%d"}, len(sp.tables())))</pre>
<p>The helper module <code>scidavisPlugins</code> offers <code>tables()</code>, <code>table(name)</code>, <code>column_values()</code>, <code>add_column()</code>, <code>main_window()</code> (a parent for dialogs), <code>tr()</code> for translated texts and <code>message()</code>. The full description of the format and of building a plugin with a native DLL is in <a href="%(R)s/blob/main/plugins/README.md">plugins/README.md</a>; the sources of the bundled plugins are in <a href="%(R)s/tree/main/plugins">the plugins folder</a> and are good examples.</p>
<p>Plugins use the same <a href="%(U)s#scripting">Python and IPython</a> that you can use in the console. <a class="btn dl" href="%(R)s/releases/latest">Download SciDAVis</a></p>"""),
 ],
}

def head(lang, title, desc, url, alt=None, extra_ld=""):
    hl = ""
    if alt:
        for l, u in alt: hl += '<link rel="alternate" hreflang="%s" href="%s">\n' % (l, u)
    return f'''<!DOCTYPE html>
<html lang="{lang}">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<link rel="icon" type="image/svg+xml" href="{U}img/logo.svg">
<title>{html.escape(title)}</title>
<meta name="description" content="{html.escape(desc, quote=True)}">
<meta name="robots" content="index,follow,max-image-preview:large">
<link rel="canonical" href="{url}">
{hl}<meta property="og:type" content="article">
<meta property="og:site_name" content="SciDAVis">
<meta property="og:title" content="{html.escape(title, quote=True)}">
<meta property="og:description" content="{html.escape(desc, quote=True)}">
<meta property="og:url" content="{url}">
<meta property="og:image" content="{U}img/console-en.png">
<meta name="twitter:card" content="summary_large_image">
{extra_ld}<style>{CSS}</style>
</head>
'''

def ld(title, desc, url, lang):
    import json
    d = {"@context":"https://schema.org","@type":"TechArticle","headline":title,"description":desc,"inLanguage":lang,
         "mainEntityOfPage":url,"dateModified":TODAY,"image":U+"img/console-en.png",
         "author":{"@type":"Person","name":"Sergiy M. Ponomarenko","url":"https://github.com/sergiokapone"},
         "about":{"@type":"SoftwareApplication","name":"SciDAVis","url":U}}
    return '<script type="application/ld+json">\n%s\n</script>\n' % json.dumps(d, ensure_ascii=False)

def shell(lang, nav, crumb_home, crumb_title, h1, img, body, footer):
    return f'''<body>
<header class="top"><div class="wrap">
  <img src="{U}img/logo.svg" alt="SciDAVis logo" width="30" height="30"><b>SciDAVis 3</b>
  <nav>{nav}</nav>
</div></header>
<main><div class="art">
<p class="crumbs"><a href="{U}">{crumb_home}</a> &rsaquo; {crumb_title}</p>
<h1>{h1}</h1>
<p><img src="{U}{img[0]}" alt="{html.escape(img[1], quote=True)}" width="960" height="540" loading="lazy"></p>
{body}
</div></main>
<footer><div class="wrap">{footer}</div></footer>
</body>
</html>
'''

en_nav = (f'<a href="{U}#tutorials">Tutorials</a><a href="{U}#features">Features</a>' +
  "".join(f'<a href="{U}{q["slug"]}.html">{q["nav"]}</a>' for q in PAGES["en"]) +
  f'<a href="{R}">GitHub</a><a href="{U}uk/" hreflang="uk" lang="uk">Українською</a>')
NOTE = "Origin and OriginPro are trademarks of OriginLab Corporation; Windows is a trademark of Microsoft Corporation; they are named only for identification. SciDAVis 3 is an independent fork of SciDAVis 2.8 and is not affiliated with them, with High Performance Coders or with scidavis.org."
en_foot = f'Continued by Sergiy M. Ponomarenko (aka sergiokapone). Free software under the GNU GPL. <a href="{U}">Home</a><br><span class="small">' + NOTE + '</span>'
guides_en = PAGES["en"]
for p in guides_en:
    url = f"{U}{p['slug']}.html"
    body = p["body"] % dict(R=R, U=U)
    others = "".join(f'<li><a href="{q["slug"]}.html">{html.escape(q["h1"])}</a></li>' for q in guides_en if q is not p)
    body += f'<div class="more"><h2>More guides</h2><ul>{others}</ul></div>'
    out = head("en", p["title"], p["desc"], url, alt=None, extra_ld=ld(p["title"], p["desc"], url, "en"))
    out += shell("en", en_nav, "SciDAVis", html.escape(p["h1"]), p["h1"], p["img"], body, en_foot)
    (ROOT / f"{p['slug']}.html").write_text(out, encoding="utf-8")

# ---- Ukrainian home page -------------------------------------------------------------------
uk_title = "SciDAVis 3 - безкоштовна програма для аналізу даних і побудови графіків"
uk_desc = "SciDAVis 3: безкоштовна відкрита портативна програма для наукового аналізу даних і побудови графіків у Windows. Таблиці, 2D і 3D графіки, апроксимація кривих, формули LaTeX, Python та IPython."
uk_body = f'''
<p><b>SciDAVis</b> - вільна програма для таблиць, графіків наукової якості, апроксимації кривих і скриптів. Версія 3 продовжує проєкт після 2.8: сучасний вигляд, LaTeX у графіках, Python з IPython і портативна збірка для Windows. З версії 3.5 програма працює на Qt 6.</p>
<p><a class="btn dl" href="{R}/releases/latest">Завантажити для Windows</a> <a class="btn alt" href="{R}">GitHub</a></p>
<p class="small">Портативний zip, без встановлення, без записів у реєстрі. Windows 10/11, 64 біт. Безкоштовно, GPL.</p>
<h2>Можливості</h2>
<ul>
<li><b>Таблиці й матриці:</b> формули, ролі стовпців, сортування, статистика, імпорт тексту й CSV.</li>
<li><b>Графіки 2D і 3D:</b> лінії, символи, стовпці, секторні діаграми, контури, поверхні.</li>
<li><b>LaTeX у підписах:</b> формули в заголовках, підписах осей і легенді без встановлення TeX.</li>
<li><b>Апроксимація кривих:</b> лінійна, поліноміальна, експоненційна, гаусіана, власні функції та scipy.</li>
<li><b>Рисунки для статей:</b> PNG, PDF, SVG, EPS із шириною в міліметрах; експорт у gnuplot і pgfplots.</li>
<li><b>Python та IPython</b> всередині програми, з numpy і scipy.</li>
<li><b>Інструменти даних:</b> оцифровка графіка з картинки, статистичні тести, згладжування LOWESS.</li>
<li><b>Темна тема</b> та підтримка HiDPI.</li>
</ul>
<h2>Відеоуроки</h2>
<p>Десять коротких уроків на YouTube та на <a href="{U}#tutorials">головній сторінці</a> (англійською): таблиці, формули, 2D і 3D графіки, лінійна регресія, Python у нотатці, консоль IPython, інструменти даних, майстер нелінійної апроксимації.</p>
<h2>Статті (англійською)</h2>
<ul>
<li><a href="{U}origin-alternative.html">SciDAVis як безкоштовна альтернатива Origin</a></li>
<li><a href="{U}nonlinear-fit.html">Нелінійна апроксимація: майстер і scipy</a></li>
<li><a href="{U}export-figures.html">Експорт рисунків для статей</a></li>
<li><a href="{U}latex-labels.html">Формули LaTeX у підписах графіків</a></li>
<li><a href="{U}plugins.html">Плагіни SciDAVis: підгонка, піки, похибки, символьна регресія</a></li>
</ul>
<h2>Про проєкт</h2>
<p>SciDAVis створено 2007 року як вільну альтернативу комерційним програмам аналізу даних; оригінальна команда розвивала його до версії 2.8 (2022). Далі проєкт веде Сергій М. Пономаренко (sergiokapone) за тією ж ліцензією (GNU GPL 2 або новіша). Формат файлів проєкту не змінився, тож старі проєкти відкриваються як раніше.</p>
<p><b>Незалежне продовження.</b> SciDAVis 3 - незалежне продовження (форк) SciDAVis 2.8. Проєкт не пов'язаний з оригінальним репозиторієм <a href="https://github.com/SciDAVis/scidavis">SciDAVis/scidavis</a> (High Performance Coders), який розвивається окремо, зі старим проєктом на SourceForge і з сайтом scidavis.org; збірки тут не підписані ними.</p>
<p><a class="btn donate" href="https://send.monobank.ua/jar/7EiyaxfeWZ">&#9749; Підтримати</a></p>'''
uk_url = U + "uk/"
alt = [("en", U), ("uk", uk_url), ("x-default", U)]
uk_nav = (f'<a href="{U}#tutorials">Відеоуроки</a>' + "".join(f'<a href="{U}{q["slug"]}.html">{q["nav"]}</a>' for q in PAGES["en"]) + f'<a href="{R}">GitHub</a><a href="{U}" hreflang="en" lang="en">English</a>')
uk_foot = f'Розробку продовжує Сергій М. Пономаренко (sergiokapone). Вільне програмне забезпечення за ліцензією GNU GPL. <a href="{U}">English</a><br><span class="small">Origin, OriginPro - торгові марки OriginLab Corporation; Windows - торгова марка Microsoft Corporation; згадані лише для ідентифікації. SciDAVis 3 - незалежний форк SciDAVis 2.8, не пов’язаний з ними, з High Performance Coders і з scidavis.org.</span>'
(ROOT / "uk").mkdir(exist_ok=True)
out = head("uk", uk_title, uk_desc, uk_url, alt=alt, extra_ld=ld(uk_title, uk_desc, uk_url, "uk").replace("TechArticle","WebPage"))
out = out.replace('og:type" content="article"', 'og:type" content="website"')
out += shell("uk", uk_nav, "SciDAVis", "Українською", "SciDAVis 3 - аналіз даних і графіки", ("img/console-en.png","SciDAVis 3 з графіком, консоллю IPython і бічною панеллю"), uk_body, uk_foot)
(ROOT / "uk" / "index.html").write_text(out, encoding="utf-8")

# ---- patch the English home page: hreflang + guides section (idempotent) -------------------
s = (ROOT / "index.html").read_text(encoding="utf-8")
if 'hreflang="uk"' not in s:
    s = s.replace('<link rel="canonical" href="%s">' % U, '<link rel="canonical" href="%s">\n<link rel="alternate" hreflang="en" href="%s">\n<link rel="alternate" hreflang="uk" href="%s">\n<link rel="alternate" hreflang="x-default" href="%s">' % (U, U, uk_url, U), 1)
guides = ('<section id="guides"><div class="wrap">\n  <h2>Guides</h2>\n  <div class="grid">\n' +
  "".join(f'    <div class="card"><h3><a href="{p["slug"]}.html">{html.escape(p["h1"])}</a></h3><p>{html.escape(p["desc"])}</p></div>\n' for p in guides_en) +
  '  </div>\n  <p class="small"><a href="uk/">Українська версія</a></p>\n</div></section>\n\n')
s = re.sub(r'<section id="guides">.*?</section>\n\n', '', s, flags=re.S)
s = s.replace('<section id="scripting">', guides + '<section id="scripting">', 1)
if '<a href="#guides">' not in s:
    s = s.replace('<a href="#scripting">Scripting</a>', '<a href="#guides">Guides</a><a href="#scripting">Scripting</a>', 1)
(ROOT / "index.html").write_text(s, encoding="utf-8")

# ---- sitemap ---------------------------------------------------------------------------------
urls = [(U, "1.0")] + [(U + "uk/", "0.8")] + [(f"{U}{p['slug']}.html", "0.8") for p in guides_en]
sm = '<?xml version="1.0" encoding="UTF-8"?>\n<urlset xmlns="http://www.sitemaps.org/schemas/sitemap/0.9">\n' + \
     "".join(f"  <url><loc>{u}</loc><lastmod>{TODAY}</lastmod><changefreq>monthly</changefreq><priority>{pr}</priority></url>\n" for u, pr in urls) + "</urlset>\n"
(ROOT / "sitemap.xml").write_text(sm, encoding="utf-8")
print("ok:", [u for u, _ in urls])
