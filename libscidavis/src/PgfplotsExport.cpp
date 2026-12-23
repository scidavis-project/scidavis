/***************************************************************************
    File                 : PgfplotsExport.cpp
    Description          : Export of a 2D layer to a standalone pgfplots document
 ***************************************************************************/
#include <QStringConverter>
#include "PgfplotsExport.h"
#include "Graph.h"
#include "Plot.h"
#include "PlotCurve.h"
#include "Grid.h"

#include <qwt_plot_curve.h>
#include <qwt_symbol.h>
#include <qwt_scale_engine.h>
#include <qwt_scale_div.h>

#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QMessageBox>
#include <QTextStream>

namespace {

// LaTeX text: keep $...$ as the user typed it, escape everything else
QString tex(const QString &s)
{
    QString out;
    bool math = false;
    // Count unescaped '$' first: unmatched '$' should be escaped rather than breaking LaTeX
    int unescapedDollars = 0;
    for (int i = 0; i < s.size(); ++i) {
        if (s[i] == '\\' && i + 1 < s.size() && s[i + 1] == '$') {
            ++i;
            continue;
        }
        if (s[i] == '$')
            ++unescapedDollars;
    }
    const bool allowMath = (unescapedDollars >= 2 && (unescapedDollars % 2 == 0));
    for (int i = 0; i < s.size(); ++i) {
        const QChar c = s[i];
        if (!math && c == '\\' && i + 1 < s.size() && s[i + 1] == '$') {
            out += "\\$";
            ++i;
        } else if (allowMath && c == '$') {
            math = !math;
            out += c;
        } else if (math) {
            out += c;
        } else {
            switch (c.unicode()) {
            case '_': case '%': case '&': case '#': case '{': case '}':
                out += QString("\\") + c; break;
            case '^': out += "\\^{}"; break;
            case '~': out += "\\~{}"; break;
            case '\\': out += "\\textbackslash{}"; break;
            case '$': out += "\\$"; break;
            default: out += c;
            }
        }
    }
    return out;
}

QString num(double v, int prec = 3)
{
    return QString::number(v, 'g', prec);
}

QString colorName(int n) { return QString("sdcolor%1").arg(n); }

QString dash(Qt::PenStyle s)
{
    switch (s) {
    case Qt::DashLine: return "dashed";
    case Qt::DotLine: return "dotted";
    case Qt::DashDotLine: return "dash dot";
    case Qt::DashDotDotLine: return "dash dot dot";
    default: return "solid";
    }
}

QString mark(int style)
{
    switch (style) {
    case QwtSymbol::Ellipse: return "*";
    case QwtSymbol::Rect: return "square*";
    case QwtSymbol::Diamond: return "diamond*";
    case QwtSymbol::Triangle:
    case QwtSymbol::UTriangle: return "triangle*";
    case QwtSymbol::DTriangle: return "triangle*";
    case QwtSymbol::Cross: return "+";
    case QwtSymbol::XCross: return "x";
    default: return "*";
    }
}

QString tableName(int n) // \sdtableA, \sdtableB ... (control sequences cannot contain digits)
{
    QString s;
    do {
        s.prepend(QChar('A' + n % 26));
        n = n / 26 - 1;
    } while (n >= 0);
    return "\\sdtable" + s;
}

} // namespace

namespace PgfplotsExport {

bool write(Graph *g, const QString &texPath, QString *err)
{
    auto fail = [&](const QString &m) {
        if (err)
            *err = m;
        return false;
    };
    if (!g)
        return fail("no layer");
    Plot *plot = g->plotWidget();
    const QFileInfo fi(texPath);
    const QString base = fi.absolutePath() + "/" + fi.completeBaseName();

    QStringList colorDefs, tables, plots;
    int n = 0;
    for (int key : plot->curveKeys()) {
        QwtPlotCurve *c = plot->curve(key);
        if (!c || !c->isVisible() || c->dataSize() < 1)
            continue;
        if (auto *pc = dynamic_cast<PlotCurve *>(c); pc && pc->type() == Graph::ErrorBars)
            continue;
        const QString datName = fi.completeBaseName() + QString("_%1.dat").arg(n + 1);
        QFile df(base + QString("_%1.dat").arg(n + 1));
        if (!df.open(QIODevice::WriteOnly | QIODevice::Text))
            return fail(df.errorString());
        QTextStream d(&df);
        d << "x y\n";
        for (int i = 0; i < c->dataSize(); ++i)
            d << QString::number(curveX(c, i), 'g', 15) << " " << QString::number(curveY(c, i), 'g', 15)
              << "\n";
        df.close();

        const QPen pen = c->pen();
        const Symbol sym = curveSymbol(c);
        const bool hasSym = sym.style() != QwtSymbol::NoSymbol;
        const bool hasLine = c->style() != QwtPlotCurve::NoCurve && pen.style() != Qt::NoPen;
        const QColor col = hasLine ? pen.color() : sym.pen().color();
        colorDefs << QString("\\definecolor{%1}{HTML}{%2}")
                             .arg(colorName(n), col.name().mid(1).toUpper());
        tables << QString("\\pgfplotstableread{%1}%2").arg(datName, tableName(n));

        QStringList opt;
        opt << "color=" + colorName(n);
        if (hasLine) {
            opt << QString("line width=%1pt").arg(num(qMax(0.3, pen.widthF() * 0.75)));
            opt << dash(pen.style());
            if (c->style() == QwtPlotCurve::Steps)
                opt << "const plot";
        } else {
            opt << "only marks";
        }
        if (hasSym) {
            opt << "mark=" + mark(sym.style());
            opt << QString("mark size=%1pt").arg(num(qMax(0.8, sym.size().width() * 0.375), 2));
            QStringList mo = { "solid" };
            if (sym.style() == QwtSymbol::DTriangle)
                mo << "rotate=180";
            opt << "mark options={" + mo.join(", ") + "}";
        } else {
            opt << "mark=none";
        }
        plots << QString("\\addplot[%1] table[x=x, y=y] {%2};\n\\addlegendentry{%3}")
                         .arg(opt.join(", "), tableName(n), tex(c->title().text()));
        ++n;
    }
    if (plots.isEmpty())
        return fail(QObject::tr("The layer has no curves to export."));

    QStringList ax;
    // no width= / height=: a standalone figure takes the size pgfplots gives it, and whoever uses the
    // file (\pgfplotsset, or the options of the axis) decides otherwise
    const QString title = plot->title().text();
    if (!title.isEmpty())
        ax << "title={" + tex(title) + "}";
    const QString xl = g->axisTitle(QwtPlot::xBottom), yl = g->axisTitle(QwtPlot::yLeft);
    if (!xl.isEmpty())
        ax << "xlabel={" + tex(xl) + "}";
    if (!yl.isEmpty())
        ax << "ylabel={" + tex(yl) + "}";
    auto scale = [&](int axis, const char *nm) {
        if (const QwtScaleDiv *d = &plot->axisScaleDiv(axis)) {
            const double lo = d->lowerBound(), hi = d->upperBound();
            ax << QString("%1min=%2").arg(nm, QString::number(qMin(lo, hi), 'g', 12));
            ax << QString("%1max=%2").arg(nm, QString::number(qMax(lo, hi), 'g', 12));
            if (lo > hi)
                ax << QString("%1 dir=reverse").arg(nm);
        }
        if (QwtScaleEngine *e = plot->axisScaleEngine(axis))
            if (isLogEngine(e))
                ax << QString("%1mode=log").arg(nm);
    };
    scale(QwtPlot::xBottom, "x");
    scale(QwtPlot::yLeft, "y");

    // grid as set in SciDAVis: major / minor lines per axis with their pens
    if (Grid *grid = plot->grid()) {
        if (grid->xEnabled())
            ax << "xmajorgrids";
        if (grid->yEnabled())
            ax << "ymajorgrids";
        if (grid->xMinEnabled())
            ax << "xminorgrids" << "minor x tick num=4";
        if (grid->yMinEnabled())
            ax << "yminorgrids" << "minor y tick num=4";
        auto style = [&](const char *nm, const QPen &p) {
            ax << QString("%1 grid style={color={rgb,255:red,%2;green,%3;blue,%4}, line width=%5pt, "
                          "%6}")
                          .arg(nm).arg(p.color().red()).arg(p.color().green()).arg(p.color().blue())
                          .arg(num(qMax(0.2, p.widthF() * 0.75)), dash(p.style()));
        };
        style("major", grid->majPenX());
        style("minor", grid->minPenX());
    }
    ax << "legend pos=north east" << "legend cell align=left";

    QFile f(texPath);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text))
        return fail(f.errorString());
    QTextStream o(&f);
    o.setEncoding(QStringConverter::Utf8);
    o << "% pgfplots figure written by SciDAVis\n"
      << "% compile with: lualatex " << fi.fileName() << "   (or xelatex / pdflatex)\n"
      << "% a standalone figure; the size is not fixed here: set width/height in the axis options\n"
      << "% (or with \\pgfplotsset) or copy the tikzpicture into your document\n"
      << "\\documentclass[border=2pt]{standalone}\n"
      << "\\usepackage{pgfplots}\n"
      << "\\usepackage{pgfplotstable}\n"
      << "\\pgfplotsset{compat=newest}\n"
      << colorDefs.join('\n') << "\n\n"
      << "\\begin{document}\n"
      << tables.join('\n') << "\n"
      << "\\begin{tikzpicture}\n"
      << "\\begin{axis}[\n  " << ax.join(",\n  ") << "\n]\n"
      << plots.join('\n') << "\n"
      << "\\end{axis}\n\\end{tikzpicture}\n"
      << "\\end{document}\n";
    return true;
}

void exportDialog(Graph *g, QWidget *parent)
{
    if (!g)
        return;
    const QString path = QFileDialog::getSaveFileName(parent, QObject::tr("Export to pgfplots"),
                                                      QString(), "LaTeX (*.tex)");
    if (path.isEmpty())
        return;
    QString err;
    if (!write(g, path, &err))
        QMessageBox::critical(parent, QObject::tr("Export Error"), err);
}

} // namespace PgfplotsExport
