/***************************************************************************
    File                 : GnuplotExport.cpp
    Description          : Export of a 2D layer to a gnuplot script (+ data files)
 ***************************************************************************/
#include <QStringConverter>
#include "GnuplotExport.h"
#include "ApplicationWindow.h"
#include "Graph.h"
#include "Plot.h"
#include "PlotCurve.h"
#include "Grid.h"

#include <qwt_plot_curve.h>
#include <qwt_symbol.h>
#include <qwt_scale_engine.h>
#include <qwt_scale_div.h>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QMessageBox>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTextStream>

namespace {

QString q(const QString &s) // single-quoted gnuplot string
{
    QString t = s;
    t.replace('\'', "''");
    t.replace('\n', ' ');
    return "'" + t + "'";
}

QString rgb(const QColor &c)
{
    return "'" + c.name() + "'";
}

int dashType(Qt::PenStyle s)
{
    switch (s) {
    case Qt::DashLine: return 2;
    case Qt::DotLine: return 3;
    case Qt::DashDotLine: return 4;
    case Qt::DashDotDotLine: return 5;
    default: return 1;
    }
}

int pointType(int style) // QwtSymbol::Style -> gnuplot pt (wxt/qt terminals)
{
    switch (style) {
    case QwtSymbol::Ellipse: return 7;
    case QwtSymbol::Rect: return 5;
    case QwtSymbol::Diamond: return 13;
    case QwtSymbol::Triangle:
    case QwtSymbol::UTriangle: return 9;
    case QwtSymbol::DTriangle: return 11;
    case QwtSymbol::Cross: return 1;
    case QwtSymbol::XCross: return 2;
    default: return 7;
    }
}

} // namespace

namespace GnuplotExport {

QString findGnuplot()
{
    QSettings &s = ApplicationWindow::getSettings();
    s.beginGroup("/Gnuplot");
    const QString configured = s.value("/Path").toString().trimmed();
    s.endGroup();
    if (!configured.isEmpty() && QFileInfo::exists(configured))
        return configured;
    return QStandardPaths::findExecutable("gnuplot");
}

bool write(Graph *g, const QString &pltPath, QString *err)
{
    auto fail = [&](const QString &m) {
        if (err)
            *err = m;
        return false;
    };
    if (!g)
        return fail("no layer");
    Plot *plot = g->plotWidget();
    const QFileInfo fi(pltPath);
    const QString base = fi.absolutePath() + "/" + fi.completeBaseName();

    QFile plt(pltPath);
    if (!plt.open(QIODevice::WriteOnly | QIODevice::Text))
        return fail(plt.errorString());
    QTextStream o(&plt);
    o.setEncoding(QStringConverter::Utf8);

    o << "# gnuplot script written by SciDAVis\n"
      << "# run: gnuplot -persist " << fi.fileName() << "\n"
      << "# for a file instead of a window, uncomment and edit:\n"
      << "#set terminal pngcairo size 1000,700 font 'sans,11'\n"
      << "#set output '" << fi.completeBaseName() << ".png'\n"
      << "#set terminal pdfcairo size 15cm,10cm\n\n";
    o << "set encoding utf8\nset termoption noenhanced\n";

    const QString title = g->plotWidget()->title().text();
    if (!title.isEmpty())
        o << "set title " << q(title) << "\n";
    struct Ax { int id; const char *x; };
    const QString xl = g->axisTitle(QwtPlot::xBottom), yl = g->axisTitle(QwtPlot::yLeft);
    if (!xl.isEmpty())
        o << "set xlabel " << q(xl) << "\n";
    if (!yl.isEmpty())
        o << "set ylabel " << q(yl) << "\n";

    auto range = [&](int axis, const char *name) {
        const QwtScaleDiv *d = &plot->axisScaleDiv(axis);
        if (!d)
            return;
        o << "set " << name << "range [" << QString::number(d->lowerBound(), 'g', 12) << ":"
          << QString::number(d->upperBound(), 'g', 12) << "]\n";
        if (QwtScaleEngine *e = plot->axisScaleEngine(axis))
            if (isLogEngine(e))
                o << "set logscale " << name << " 10\n";
    };
    range(QwtPlot::xBottom, "x");
    range(QwtPlot::yLeft, "y");

    // grid: major / minor lines with the pens of the layer
    Grid *grid = plot->grid();
    if (grid) {
        auto lt = [&](int n, const QPen &p) {
            o << "set style line " << n << " lc rgb " << rgb(p.color()) << " lw "
              << QString::number(qMax(0.5, p.widthF()), 'g', 3) << " dt " << dashType(p.style())
              << "\n";
        };
        lt(101, grid->majPenX());
        lt(102, grid->minPenX());
        QStringList tics;
        if (grid->xEnabled())
            tics << "xtics";
        if (grid->yEnabled())
            tics << "ytics";
        if (grid->xMinEnabled())
            tics << "mxtics";
        if (grid->yMinEnabled())
            tics << "mytics";
        if (!tics.isEmpty()) {
            if (grid->xMinEnabled() || grid->yMinEnabled())
                o << "set mxtics\nset mytics\n";
            o << "set grid " << tics.join(' ') << " linestyle 101, linestyle 102\n";
        }
    }
    o << "set key top right\n\n";

    // curves
    QStringList plots;
    int n = 0;
    for (int key : plot->curveKeys()) {
        QwtPlotCurve *c = plot->curve(key);
        if (!c || !c->isVisible() || c->dataSize() < 1)
            continue;
        if (auto *pc = dynamic_cast<PlotCurve *>(c); pc && pc->type() == Graph::ErrorBars)
            continue;
        ++n;
        const QString dat = base + QString("_%1.dat").arg(n);
        QFile df(dat);
        if (!df.open(QIODevice::WriteOnly | QIODevice::Text))
            return fail(df.errorString());
        QTextStream d(&df);
        d << "# " << c->title().text() << "\n# x y\n";
        for (int i = 0; i < c->dataSize(); ++i)
            d << QString::number(curveX(c, i), 'g', 15) << " " << QString::number(curveY(c, i), 'g', 15)
              << "\n";

        const QPen pen = c->pen();
        const Symbol sym = curveSymbol(c);
        const bool hasSym = sym.style() != QwtSymbol::NoSymbol;
        const bool hasLine = c->style() != QwtPlotCurve::NoCurve && pen.style() != Qt::NoPen;
        QString with = hasLine && hasSym ? "linespoints" : (hasSym ? "points" : "lines");
        if (c->style() == QwtPlotCurve::Steps)
            with = "steps";
        QString spec = QString("%1 using 1:2 with %2 lc rgb %3 lw %4 dt %5")
                               .arg(q(QFileInfo(dat).fileName()), with,
                                    rgb(hasLine ? pen.color() : sym.pen().color()),
                                    QString::number(qMax(0.5, pen.widthF()), 'g', 3))
                               .arg(dashType(pen.style()));
        if (hasSym)
            spec += QString(" pt %1 ps %2")
                            .arg(pointType(sym.style()))
                            .arg(QString::number(qMax(0.4, sym.size().width() / 7.0), 'g', 3));
        spec += " title " + q(c->title().text());
        plots << spec;
    }
    if (plots.isEmpty()) {
        plt.close();
        return fail(QObject::tr("The layer has no curves to export."));
    }
    o << "plot " << plots.join(", \\\n     ") << "\n";
    return true;
}

void exportDialog(Graph *g, QWidget *parent)
{
    if (!g)
        return;
    const QString path = QFileDialog::getSaveFileName(
            parent, QObject::tr("Export to gnuplot"), QString(), "gnuplot script (*.plt *.gp)");
    if (path.isEmpty())
        return;
    QString err;
    if (!write(g, path, &err))
        QMessageBox::critical(parent, QObject::tr("Export Error"), err);
}

void openInGnuplot(Graph *g, QWidget *parent)
{
    if (!g)
        return;
    const QString exe = findGnuplot();
    if (exe.isEmpty()) {
        QMessageBox::warning(parent, QObject::tr("gnuplot not found"),
                             QObject::tr("gnuplot was not found in PATH.\nSet its location in "
                                         "Edit > Preferences > General > Application > gnuplot."));
        return;
    }
    // the folder must outlive this call: gnuplot -persist keeps the window (and may re-read data)
    const QString dir = QDir::tempPath() + "/scidavis-gnuplot";
    QDir().mkpath(dir);
    const QString plt = dir + "/graph.plt";
    QString err;
    if (!write(g, plt, &err)) {
        QMessageBox::critical(parent, QObject::tr("Export Error"), err);
        return;
    }
    QProcess::startDetached(exe, { "-persist", plt }, dir);
}

} // namespace GnuplotExport
