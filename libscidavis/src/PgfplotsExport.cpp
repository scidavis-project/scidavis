/***************************************************************************
    File                 : PgfplotsExport.cpp
    Description          : Export of a 2D Graph or MultiLayer to a standalone
                           pgfplots document (single axis or groupplots grid)
 ***************************************************************************/
#include <QStringConverter>
#include "PgfplotsExport.h"
#include "CurveExport.h"
#include "Graph.h"
#include "Grid.h"
#include "MultiLayer.h"
#include "Plot.h"
#include "PlotCurve.h"
#include "ReferenceItem.h"

#include <qwt_plot_curve.h>
#include <qwt_scale_div.h>
#include <qwt_scale_engine.h>
#include <qwt_symbol.h>

#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QMap>
#include <QMessageBox>
#include <QTextStream>
#include <cmath>

namespace {

// LaTeX text: keep $...$ as the user typed it, escape everything else
QString tex(const QString &s)
{
    QString out;
    bool math = false;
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
            case '_':
            case '%':
            case '&':
            case '#':
            case '{':
            case '}':
                out += QString("\\") + c;
                break;
            case '^':
                out += "\\^{}";
                break;
            case '~':
                out += "\\~{}";
                break;
            case '\\':
                out += "\\textbackslash{}";
                break;
            case '$':
                out += "\\$";
                break;
            default:
                out += c;
            }
        }
    }
    return out;
}

QString num(double v, int prec = 3)
{
    return QString::number(v, 'g', prec);
}

QString colorName(int n)
{
    return QString("sdcolor%1").arg(n);
}

QString dash(Qt::PenStyle s)
{
    switch (s) {
    case Qt::DashLine:
        return "dashed";
    case Qt::DotLine:
        return "dotted";
    case Qt::DashDotLine:
        return "dash dot";
    case Qt::DashDotDotLine:
        return "dash dot dot";
    default:
        return "solid";
    }
}

QString mark(int style)
{
    switch (style) {
    case QwtSymbol::Ellipse:
        return "*";
    case QwtSymbol::Rect:
        return "square*";
    case QwtSymbol::Diamond:
        return "diamond*";
    case QwtSymbol::Triangle:
    case QwtSymbol::UTriangle:
        return "triangle*";
    case QwtSymbol::DTriangle:
        return "triangle*";
    case QwtSymbol::Cross:
        return "+";
    case QwtSymbol::XCross:
        return "x";
    default:
        return "*";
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

int pair(const ExportCurve &c)
{
    return (c.top ? 1 : 0) + (c.right ? 2 : 0);
}

struct LayerExportData
{
    Graph *graph = nullptr;
    QStringList axisOpts;
    QMap<int, QStringList> plots;
    QStringList extraDrawCommands;
    QStringList secondaryAxisBlocks;
    QStringList comments;
};

bool collectLayer(Graph *g, const QFileInfo &fi, const QString &base, int &curveCounter,
                  int &mapCounter, QStringList &colorDefs, QStringList &colormapDefs,
                  QStringList &tables, QStringList &skipped, LayerExportData &out, QString *err,
                  const QList<Graph *> &insetChildren = {})
{
    auto fail = [&](const QString &m) {
        if (err)
            *err = m;
        return false;
    };

    out.graph = g;
    Plot *plot = g->plotWidget();
    const QList<ExportCurve> curves = exportCurves(g, &skipped, true);
    const QList<ExportBox> boxes = exportBoxes(g);
    const QList<ExportSpectrogram> specs = exportSpectrograms(g);
    if (curves.isEmpty() && boxes.isEmpty() && specs.isEmpty())
        return fail(QObject::tr("The layer has no curves to export."));

    // 1. Spectrograms (underneath line/scatter curves)
    for (const ExportSpectrogram &es : specs) {
        const int maxDim = 60;
        const int stepR = qMax(1, (es.rows + maxDim - 1) / maxDim);
        const int stepC = qMax(1, (es.cols + maxDim - 1) / maxDim);
        QVector<int> rIdx, cIdx;
        for (int r = 0; r < es.rows; r += stepR)
            rIdx << r;
        if (rIdx.last() != es.rows - 1)
            rIdx << (es.rows - 1);
        for (int c = 0; c < es.cols; c += stepC)
            cIdx << c;
        if (cIdx.last() != es.cols - 1)
            cIdx << (es.cols - 1);

        const int outRows = rIdx.size();
        const int outCols = cIdx.size();
        const QString datName = fi.completeBaseName() + QString("_map%1.dat").arg(mapCounter + 1);
        QFile df(base + QString("_map%1.dat").arg(mapCounter + 1));
        if (!df.open(QIODevice::WriteOnly | QIODevice::Text))
            return fail(df.errorString());
        QTextStream d(&df);
        d << "x y z\n";
        for (int ri = 0; ri < outRows; ++ri) {
            const int r = rIdx[ri];
            // "matrix plot" wants the middle of each cell
            const double yv = es.yMin + (es.yMax - es.yMin) * (r + 0.5) / es.rows;
            for (int ci = 0; ci < outCols; ++ci) {
                const int c = cIdx[ci];
                const double xv = es.xMin + (es.xMax - es.xMin) * (c + 0.5) / es.cols;
                double zv = es.zValues[r * es.cols + c];
                if (!std::isfinite(zv))
                    zv = es.zMin;
                d << QString::number(xv, 'g', 12) << " " << QString::number(yv, 'g', 12) << " "
                  << QString::number(zv, 'g', 12) << "\n";
            }
            d << "\n";
        }
        d.flush();
        if (df.error() != QFileDevice::NoError)
            return fail(df.errorString());
        df.close();

        const QString mapName = QString("sdmap%1").arg(mapCounter);
        QStringList stops;
        for (const auto &st : es.colorStops) {
            stops << QString("rgb255(%1cm)=(%2,%3,%4)")
                             .arg(QString::number(st.first, 'f', 4))
                             .arg(st.second.red())
                             .arg(st.second.green())
                             .arg(st.second.blue());
        }
        if (stops.size() < 2)
            stops = { "rgb255(0cm)=(0,0,255)", "rgb255(1cm)=(255,0,0)" };
        colormapDefs << QString("\\pgfplotsset{colormap={%1}{%2}}").arg(mapName, stops.join("; "));
        out.axisOpts << QString("colormap name=%1").arg(mapName);
        if (es.hasColorBar) {
            out.axisOpts << "colorbar"
                         << QString("point meta min=%1").arg(QString::number(es.zMin, 'g', 12))
                         << QString("point meta max=%1").arg(QString::number(es.zMax, 'g', 12));
        }
        out.plots[0] << QString("\\addplot[matrix plot*, mesh/rows=%1, mesh/cols=%2, "
                                "point meta=explicit, forget plot] table[meta=z] {%3};")
                                .arg(outRows)
                                .arg(outCols)
                                .arg(datName);
        ++mapCounter;
    }

    // 2. Standard curves, bars, histograms, error bars, bands, data labels
    for (const ExportCurve &c : curves) {
        const bool errors = c.kind == ExportCurve::YErrors || c.kind == ExportCurve::XErrors;
        const bool bars = c.kind == ExportCurve::Bars || c.kind == ExportCurve::HorizontalBars;
        const bool band = c.kind == ExportCurve::Band;
        const bool emitLabels = c.hasLabels && !errors && !band && !bars
                && c.pointLabels.size() == c.x.size();

        const QString datName = fi.completeBaseName() + QString("_%1.dat").arg(curveCounter + 1);
        QFile df(base + QString("_%1.dat").arg(curveCounter + 1));
        if (!df.open(QIODevice::WriteOnly | QIODevice::Text))
            return fail(df.errorString());
        QTextStream d(&df);
        if (errors)
            d << "x y minus plus\n";
        else if (emitLabels)
            d << "x y lbl\n";
        else
            d << "x y\n";

        for (int i = 0; i < c.x.size(); ++i) {
            d << QString::number(c.x[i], 'g', 15) << " " << QString::number(c.y[i], 'g', 15);
            if (errors) {
                const double v = c.kind == ExportCurve::XErrors ? c.x[i] : c.y[i];
                d << " " << QString::number(v - c.low[i], 'g', 15) << " "
                  << QString::number(c.high[i] - v, 'g', 15);
            } else if (emitLabels) {
                QString lbl = tex(c.pointLabels[i]).trimmed();
                lbl.replace('\n', ' ');
                lbl.replace('\r', ' ');
                d << " {" << lbl << "}";
            }
            d << "\n";
        }
        d.flush();
        if (df.error() != QFileDevice::NoError)
            return fail(df.errorString());
        df.close();

        const QColor col = c.hasLine || errors || band ? c.pen.color() : c.symbol.pen().color();
        colorDefs << QString("\\definecolor{%1}{HTML}{%2}")
                             .arg(colorName(curveCounter), col.name().mid(1).toUpper());
        tables << QString("\\pgfplotstableread{%1}%2").arg(datName, tableName(curveCounter));
        const bool filled = c.brush.style() != Qt::NoBrush && !errors;
        if (filled) {
            colorDefs << QString("\\definecolor{%1fill}{HTML}{%2}")
                                 .arg(colorName(curveCounter),
                                      c.brush.color().name().mid(1).toUpper());
        }

        QStringList opt;
        opt << "color=" + colorName(curveCounter);
        const QString width = QString("line width=%1pt").arg(num(qMax(0.3, c.pen.widthF() * 0.75)));
        if (band) {
            out.plots[pair(c)] << QString("\\addplot[draw=none, mark=none, forget plot, fill=%1, "
                                          "fill opacity=%2] table[x=x, y=y] {%3} \\closedcycle;")
                                          .arg(colorName(curveCounter), num(c.opacity),
                                               tableName(curveCounter));
            ++curveCounter;
            continue;
        }
        if (errors) {
            const char *dir = c.kind == ExportCurve::XErrors ? "x" : "y";
            opt << "only marks" << "mark=none" << "forget plot"
                << QString("error bars/.cd, %1 dir=both, %1 explicit, error bar style={%2}, "
                           "error mark options={%2, mark size=2pt, rotate=90}")
                           .arg(dir, width);
            out.plots[pair(c)] << QString("\\addplot[%1] table[x=x, y=y, %2 error minus=minus, "
                                          "%2 error plus=plus] {%3};")
                                          .arg(opt.join(", "), dir, tableName(curveCounter));
            ++curveCounter;
            continue;
        }
        if (c.hasLine || bars) {
            opt << width << dash(c.pen.style());
            switch (c.kind) {
            case ExportCurve::StepsLate:
                opt << "const plot";
                break;
            case ExportCurve::StepsEarly:
                opt << "const plot mark right";
                break;
            case ExportCurve::Sticks:
                opt << "ycomb";
                break;
            case ExportCurve::Bars:
            case ExportCurve::HorizontalBars:
                opt << (c.kind == ExportCurve::Bars ? "ybar" : "xbar") << "bar shift=0pt"
                    << "bar width=" + QString::number(c.barWidth, 'f', 8);
                if (!c.hasLine)
                    opt << "draw=none";
                break;
            default:
                break;
            }
        } else {
            opt << "only marks";
        }
        if (filled)
            opt << QString("fill=%1fill").arg(colorName(curveCounter));
        if (c.hasSymbol && !bars) {
            opt << "mark=" + mark(c.symbol.style());
            opt << QString("mark size=%1pt").arg(num(qMax(0.8, c.symbol.size().width() * 0.375), 2));
            QStringList mo = { "solid" };
            if (c.symbol.style() == QwtSymbol::DTriangle)
                mo << "rotate=180";
            opt << "mark options={" + mo.join(", ") + "}";
        } else {
            opt << "mark=none";
        }
        if (emitLabels) {
            const QString lblCol = colorName(curveCounter) + "lbl";
            colorDefs << QString("\\definecolor{%1}{HTML}{%2}")
                                 .arg(lblCol, c.labelColor.name().mid(1).toUpper());
            QStringList nstyle;
            nstyle << "font=\\scriptsize" << ("text=" + lblCol);
            if (c.labelRotation != 0)
                nstyle << QString("rotate=%1").arg(c.labelRotation);
            if (c.labelOffsetX != 0)
                nstyle << QString("xshift=%1pt").arg(num(c.labelOffsetX * 0.75, 2));
            // Qt y offset is downward; TikZ yshift is upward
            if (c.labelOffsetY != 0)
                nstyle << QString("yshift=%1pt").arg(num(-c.labelOffsetY * 0.75, 2));
            opt << "nodes near coords"
                << "point meta=explicit symbolic"
                << QString("every node near coord/.append style={%1}").arg(nstyle.join(", "));
        }
        const QString options = opt.join(", ");
        const QString tblCols = emitLabels ? "x=x, y=y, meta=lbl" : "x=x, y=y";
        QString plotCmd = QString("\\addplot[%1] table[%2] {%3}%4;")
                                  .arg(options, tblCols, tableName(curveCounter),
                                       filled && !bars ? " \\closedcycle" : "");
        const QString entry = "\n\\addlegendentry{" + tex(c.title) + "}";
        if (pair(c) == 0)
            plotCmd += entry;
        else
            out.plots[0] << QString("\\addlegendimage{%1}").arg(options) + entry;
        out.plots[pair(c)] << plotCmd;
        ++curveCounter;
    }

    // 3. Box & Violin curves (with optional KDE polygon, inner box, and jitter points)
    for (const ExportBox &eb : boxes) {
        const QString cStroke = colorName(curveCounter);
        const QString cFill = cStroke + "fill";
        const QColor strokeCol = eb.pen.color().isValid() ? eb.pen.color() : QColor(Qt::black);
        const QColor fillCol = (eb.brush.style() != Qt::NoBrush && eb.brush.color().isValid())
                ? eb.brush.color()
                : strokeCol;
        colorDefs << QString("\\definecolor{%1}{HTML}{%2}")
                             .arg(cStroke, strokeCol.name().mid(1).toUpper());
        colorDefs << QString("\\definecolor{%1}{HTML}{%2}")
                             .arg(cFill, fillCol.name().mid(1).toUpper());
        const QString lw = QString("line width=%1pt").arg(num(qMax(0.4, eb.pen.widthF() * 0.75)));

        if (eb.isViolin && !eb.kdeY.isEmpty()) {
            QStringList coords;
            for (int k = 0; k < eb.kdeY.size(); ++k)
                coords << QString("(%1,%2)").arg(eb.x + eb.kdeHalfW[k], 0, 'g', 10)
                                  .arg(eb.kdeY[k], 0, 'g', 10);
            for (int k = eb.kdeY.size() - 1; k >= 0; --k)
                coords << QString("(%1,%2)").arg(eb.x - eb.kdeHalfW[k], 0, 'g', 10)
                                  .arg(eb.kdeY[k], 0, 'g', 10);
            out.plots[0] << QString("\\addplot[draw=%1, %2, fill=%3, fill opacity=0.42] "
                                    "coordinates {%4} -- cycle;\n\\addlegendentry{%5}")
                                    .arg(cStroke, lw, cFill, coords.join(' '), tex(eb.title));
        }

        const double boxHW = eb.isViolin ? (eb.halfWidth * 0.16) : eb.halfWidth;
        const double capHW = boxHW * 0.6;
        if (eb.hasWhiskers && (!eb.isViolin || eb.hasInnerBox)) {
            out.extraDrawCommands
                    << QString("\\draw[color=%1, %2] (axis cs:%3,%4) -- (axis cs:%3,%5);")
                               .arg(cStroke, lw)
                               .arg(eb.x, 0, 'g', 10)
                               .arg(eb.whiskerLow, 0, 'g', 10)
                               .arg(eb.boxLow, 0, 'g', 10)
                    << QString("\\draw[color=%1, %2] (axis cs:%3,%4) -- (axis cs:%3,%5);")
                               .arg(cStroke, lw)
                               .arg(eb.x, 0, 'g', 10)
                               .arg(eb.boxHigh, 0, 'g', 10)
                               .arg(eb.whiskerHigh, 0, 'g', 10)
                    << QString("\\draw[color=%1, %2] (axis cs:%3,%5) -- (axis cs:%4,%5);")
                               .arg(cStroke, lw)
                               .arg(eb.x - capHW, 0, 'g', 10)
                               .arg(eb.x + capHW, 0, 'g', 10)
                               .arg(eb.whiskerLow, 0, 'g', 10)
                    << QString("\\draw[color=%1, %2] (axis cs:%3,%5) -- (axis cs:%4,%5);")
                               .arg(cStroke, lw)
                               .arg(eb.x - capHW, 0, 'g', 10)
                               .arg(eb.x + capHW, 0, 'g', 10)
                               .arg(eb.whiskerHigh, 0, 'g', 10);
        }
        if (eb.hasBox && (!eb.isViolin || eb.hasInnerBox)) {
            const QString boxFill = eb.isViolin
                    ? QString("fill=%1, fill opacity=0.85").arg(cStroke)
                    : (eb.brush.style() != Qt::NoBrush
                               ? QString("fill=%1, fill opacity=0.45").arg(cFill)
                               : QString("fill=none"));
            out.extraDrawCommands
                    << QString("\\draw[color=%1, %2, %3] (axis cs:%4,%5) rectangle (axis cs:%6,%7);")
                               .arg(cStroke, lw, boxFill)
                               .arg(eb.x - boxHW, 0, 'g', 10)
                               .arg(eb.boxLow, 0, 'g', 10)
                               .arg(eb.x + boxHW, 0, 'g', 10)
                               .arg(eb.boxHigh, 0, 'g', 10);
            if (!eb.isViolin) {
                out.plots[0] << QString("\\addlegendimage{area legend, draw=%1, %2, %3}\n"
                                        "\\addlegendentry{%4}")
                                        .arg(cStroke, lw, boxFill, tex(eb.title));
                out.extraDrawCommands
                        << QString("\\draw[color=%1, line width=1.2pt] (axis cs:%2,%4) -- (axis cs:%3,%4);")
                                   .arg(cStroke)
                                   .arg(eb.x - boxHW, 0, 'g', 10)
                                   .arg(eb.x + boxHW, 0, 'g', 10)
                                   .arg(eb.median, 0, 'g', 10);
            } else {
                out.extraDrawCommands
                        << QString("\\fill[white, draw=%1, line width=0.5pt] (axis cs:%2,%3) circle (2pt);")
                                   .arg(cStroke)
                                   .arg(eb.x, 0, 'g', 10)
                                   .arg(eb.median, 0, 'g', 10);
            }
        }
        if (eb.showJitter && !eb.jitter.isEmpty()) {
            QStringList jcoords;
            for (const QPointF &pt : eb.jitter)
                jcoords << QString("(%1,%2)").arg(pt.x(), 0, 'g', 10).arg(pt.y(), 0, 'g', 10);
            out.plots[0] << QString("\\addplot[only marks, mark=*, mark size=1.1pt, color=%1, "
                                    "mark options={fill=%1, fill opacity=0.65, draw=none}, "
                                    "forget plot] coordinates {%2};")
                                    .arg(cStroke, jcoords.join(' '));
        }
        ++curveCounter;
    }

    // 4. Axis titles, bounds, log, reverse, ticks, axis breaks
    const QString title = plot->title().text();
    if (!title.isEmpty())
        out.axisOpts << "title={" + tex(title) + "}";

    auto scale = [&](QStringList &ax, int axis, const char *nm) {
        const QString label = g->axisTitle(axis);
        if (!label.trimmed().isEmpty())
            ax << QString("%1label={%2}").arg(nm, tex(label));
        const QwtScaleDiv d = plot->axisScaleDiv(axis);
        const double lo = d.lowerBound(), hi = d.upperBound();
        ax << QString("%1min=%2").arg(nm, QString::number(qMin(lo, hi), 'g', 12));
        ax << QString("%1max=%2").arg(nm, QString::number(qMax(lo, hi), 'g', 12));
        if (lo > hi)
            ax << QString("%1 dir=reverse").arg(nm);
        if (QwtScaleEngine *e = plot->axisScaleEngine(axis))
            if (isLogEngine(e))
                ax << QString("%1mode=log").arg(nm);
        if (g->hasAxisBreak(axis)) {
            ax << QString("axis %1 discontinuity=parallel").arg(nm);
            out.comments << QString("% Axis %1 break: [%2, %3] at %4%")
                                    .arg(nm)
                                    .arg(g->axisBreakStart(axis), 0, 'g', 10)
                                    .arg(g->axisBreakEnd(axis), 0, 'g', 10)
                                    .arg(g->axisBreakPosition(axis), 0, 'f', 1);
        }
        const ExportTicks ticks = exportTicks(g, axis);
        if (!ticks.values.isEmpty()) {
            QStringList values, labels;
            for (double v : ticks.values)
                values << QString::number(v, 'g', 15);
            for (const QString &t : ticks.labels)
                labels << "{" + tex(t) + "}";
            ax << QString("%1tick={%2}").arg(nm, values.join(","))
               << QString("%1ticklabels={%2}").arg(nm, labels.join(","));
        }
    };
    scale(out.axisOpts, QwtPlot::xBottom, "x");
    scale(out.axisOpts, QwtPlot::yLeft, "y");

    bool top = false, right = false;
    for (const ExportCurve &c : curves) {
        top = top || c.top;
        right = right || c.right;
    }
    if (right)
        out.axisOpts << "axis y line*=left";
    if (top)
        out.axisOpts << "axis x line*=bottom";

    if (Grid *grid = plot->grid()) {
        if (grid->xEnabled())
            out.axisOpts << "xmajorgrids";
        if (grid->yEnabled())
            out.axisOpts << "ymajorgrids";
        if (grid->xMinEnabled())
            out.axisOpts << "xminorgrids" << "minor x tick num=4";
        if (grid->yMinEnabled())
            out.axisOpts << "yminorgrids" << "minor y tick num=4";
        auto style = [&](const char *nm, const QPen &p) {
            out.axisOpts << QString("%1 grid style={color={rgb,255:red,%2;green,%3;blue,%4}, "
                                    "line width=%5pt, %6}")
                                    .arg(nm)
                                    .arg(p.color().red())
                                    .arg(p.color().green())
                                    .arg(p.color().blue())
                                    .arg(num(qMax(0.2, p.widthF() * 0.75)), dash(p.style()));
        };
        style("major", grid->majPenX());
        style("minor", grid->minPenX());
    }
    out.axisOpts << "legend pos=north east" << "legend cell align=left";

    // 5. Reference lines and shaded bands
    for (ReferenceItem *ri : g->referenceItems()) {
        if (!ri || !ri->isVisible())
            continue;
        const QString col = QStringLiteral("{rgb,255:red,%1;green,%2;blue,%3}")
                                    .arg(ri->color().red())
                                    .arg(ri->color().green())
                                    .arg(ri->color().blue());
        const QString dstyle = dash(ri->penStyle());
        if (ri->kind() == ReferenceItem::HorizontalLine) {
            out.extraDrawCommands
                    << QStringLiteral("\\draw[color=%1, line width=%2pt, %3] "
                                      "(axis cs:\\pgfkeysvalueof{/pgfplots/xmin},%4) -- "
                                      "(axis cs:\\pgfkeysvalueof{/pgfplots/xmax},%4);")
                               .arg(col)
                               .arg(qMax(0.5, double(ri->lineWidth())))
                               .arg(dstyle)
                               .arg(ri->pos(), 0, 'g', 10);
            if (!ri->label().isEmpty()) {
                out.extraDrawCommands
                        << QStringLiteral("\\node[anchor=south east, font=\\scriptsize, text=%1] "
                                          "at (axis cs:\\pgfkeysvalueof{/pgfplots/xmax},%2) {%3};")
                                   .arg(col)
                                   .arg(ri->pos(), 0, 'g', 10)
                                   .arg(tex(ri->label()));
            }
        } else if (ri->kind() == ReferenceItem::VerticalLine) {
            out.extraDrawCommands
                    << QStringLiteral("\\draw[color=%1, line width=%2pt, %3] "
                                      "(axis cs:%4,\\pgfkeysvalueof{/pgfplots/ymin}) -- "
                                      "(axis cs:%4,\\pgfkeysvalueof{/pgfplots/ymax});")
                               .arg(col)
                               .arg(qMax(0.5, double(ri->lineWidth())))
                               .arg(dstyle)
                               .arg(ri->pos(), 0, 'g', 10);
            if (!ri->label().isEmpty()) {
                out.extraDrawCommands
                        << QStringLiteral("\\node[anchor=north west, font=\\scriptsize, text=%1] "
                                          "at (axis cs:%2,\\pgfkeysvalueof{/pgfplots/ymax}) {%3};")
                                   .arg(col)
                                   .arg(ri->pos(), 0, 'g', 10)
                                   .arg(tex(ri->label()));
            }
        } else if (ri->kind() == ReferenceItem::HorizontalBand) {
            out.extraDrawCommands
                    << QStringLiteral("\\fill[color=%1, opacity=%2] "
                                      "(axis cs:\\pgfkeysvalueof{/pgfplots/xmin},%3) rectangle "
                                      "(axis cs:\\pgfkeysvalueof{/pgfplots/xmax},%4);")
                               .arg(col)
                               .arg(ri->opacity() / 100.0, 0, 'f', 2)
                               .arg(ri->pos(), 0, 'g', 10)
                               .arg(ri->pos2(), 0, 'g', 10);
        } else if (ri->kind() == ReferenceItem::VerticalBand) {
            out.extraDrawCommands
                    << QStringLiteral("\\fill[color=%1, opacity=%2] "
                                      "(axis cs:%3,\\pgfkeysvalueof{/pgfplots/ymin}) rectangle "
                                      "(axis cs:%4,\\pgfkeysvalueof{/pgfplots/ymax});")
                               .arg(col)
                               .arg(ri->opacity() / 100.0, 0, 'f', 2)
                               .arg(ri->pos(), 0, 'g', 10)
                               .arg(ri->pos2(), 0, 'g', 10);
        }
    }

    // 6. Zoom inset frames pointing into this layer
    for (Graph *inset : insetChildren) {
        if (!inset || !inset->plotWidget())
            continue;
        const QwtScaleDiv ix = inset->plotWidget()->axisScaleDiv(QwtPlot::xBottom);
        const QwtScaleDiv iy = inset->plotWidget()->axisScaleDiv(QwtPlot::yLeft);
        out.extraDrawCommands
                << QStringLiteral("\\draw[color={rgb,255:red,80;green,80;blue,80}, line width=0.6pt] "
                                  "(axis cs:%1,%2) rectangle (axis cs:%3,%4);")
                           .arg(qMin(ix.lowerBound(), ix.upperBound()), 0, 'g', 10)
                           .arg(qMin(iy.lowerBound(), iy.upperBound()), 0, 'g', 10)
                           .arg(qMax(ix.lowerBound(), ix.upperBound()), 0, 'g', 10)
                           .arg(qMax(iy.lowerBound(), iy.upperBound()), 0, 'g', 10);
    }

    // 7. Secondary axes (right / top)
    for (int p = 1; p <= 3; ++p) {
        if (!out.plots.contains(p))
            continue;
        const bool t = (p & 1) != 0, r = (p & 2) != 0;
        QStringList second;
        scale(second, t ? QwtPlot::xTop : QwtPlot::xBottom, "x");
        scale(second, r ? QwtPlot::yRight : QwtPlot::yLeft, "y");
        second << (t ? "axis x line*=top" : "axis x line=none")
               << (r ? "axis y line*=right" : "axis y line=none");
        out.secondaryAxisBlocks << QString("\\begin{axis}[\n  %1\n]\n%2\n\\end{axis}\n")
                                           .arg(second.join(",\n  "), out.plots.value(p).join('\n'));
    }

    return true;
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
    const QFileInfo fi(texPath);
    const QString base = fi.absolutePath() + "/" + fi.completeBaseName();

    QStringList colorDefs, colormapDefs, tables, skipped;
    int curveCounter = 0, mapCounter = 0;
    LayerExportData layer;
    if (!collectLayer(g, fi, base, curveCounter, mapCounter, colorDefs, colormapDefs, tables,
                      skipped, layer, err))
        return false;

    QFile f(texPath);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text))
        return fail(f.errorString());
    QTextStream o(&f);
    o.setEncoding(QStringConverter::Utf8);
    o << "% pgfplots figure written by SciDAVis\n"
      << "% compile with: lualatex " << fi.fileName() << "   (or xelatex / pdflatex)\n"
      << "% a standalone figure; the size is not fixed here: set width/height in the axis options\n"
      << "% (or with \\pgfplotsset) or copy the tikzpicture into your document\n";
    if (!layer.comments.isEmpty())
        o << layer.comments.join('\n') << "\n";
    o << "\\documentclass[border=2pt]{standalone}\n"
      << "\\usepackage{pgfplots}\n"
      << "\\usepackage{pgfplotstable}\n"
      << "\\pgfplotsset{compat=newest}\n";
    if (!colorDefs.isEmpty())
        o << colorDefs.join('\n') << "\n";
    if (!colormapDefs.isEmpty())
        o << colormapDefs.join('\n') << "\n";
    o << "\n\\begin{document}\n";
    if (!tables.isEmpty())
        o << tables.join('\n') << "\n";
    o << "\\begin{tikzpicture}\n"
      << "\\begin{axis}[\n  " << layer.axisOpts.join(",\n  ") << "\n]\n";
    if (!layer.plots.value(0).isEmpty())
        o << layer.plots.value(0).join('\n') << "\n";
    if (!layer.extraDrawCommands.isEmpty())
        o << layer.extraDrawCommands.join('\n') << "\n";
    o << "\\end{axis}\n";
    for (const QString &sec : layer.secondaryAxisBlocks)
        o << sec;
    o << "\\end{tikzpicture}\n"
      << "\\end{document}\n";
    o.flush();
    if (f.error() != QFileDevice::NoError)
        return fail(f.errorString());
    if (err && !skipped.isEmpty())
        *err = QObject::tr("These curves cannot be exported and were left out: %1")
                       .arg(skipped.join(", "));
    return true;
}

bool writeMultiLayer(MultiLayer *ml, const QString &texPath, QString *err)
{
    auto fail = [&](const QString &m) {
        if (err)
            *err = m;
        return false;
    };
    if (!ml)
        return fail("no graph");
    const QWidgetList widgets = ml->graphPtrs();
    if (widgets.isEmpty())
        return fail(QObject::tr("The graph has no layers to export."));
    if (widgets.size() == 1)
        return write(static_cast<Graph *>(widgets.first()), texPath, err);

    const QFileInfo fi(texPath);
    const QString base = fi.absolutePath() + "/" + fi.completeBaseName();

    QMap<Graph *, QList<Graph *>> insetChildren;
    for (QWidget *w : widgets) {
        Graph *g = static_cast<Graph *>(w);
        if (g && g->insetOf())
            insetChildren[g->insetOf()] << g;
    }

    QStringList colorDefs, colormapDefs, tables, skipped;
    int curveCounter = 0, mapCounter = 0;
    QList<LayerExportData> layers;
    for (QWidget *w : widgets) {
        Graph *g = static_cast<Graph *>(w);
        if (!g)
            continue;
        LayerExportData ld;
        QString layerErr;
        if (!collectLayer(g, fi, base, curveCounter, mapCounter, colorDefs, colormapDefs, tables,
                          skipped, ld, &layerErr, insetChildren.value(g))) {
            continue; // skip empty helper/text layers in a multi-panel figure
        }
        layers << ld;
    }
    if (layers.isEmpty())
        return fail(QObject::tr("The graph has no curves to export."));
    if (layers.size() == 1)
        return write(layers.first().graph, texPath, err);

    int cols = qMax(1, ml->getCols());
    int rows = qMax(1, ml->getRows());
    if (cols * rows < layers.size()) {
        cols = qMax(1, int(std::ceil(std::sqrt(double(layers.size())))));
        rows = (layers.size() + cols - 1) / cols;
    }

    QFile f(texPath);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text))
        return fail(f.errorString());
    QTextStream o(&f);
    o.setEncoding(QStringConverter::Utf8);
    o << "% multi-panel pgfplots figure written by SciDAVis\n"
      << "% compile with: lualatex " << fi.fileName() << "   (or xelatex / pdflatex)\n";
    for (const LayerExportData &ld : layers) {
        if (!ld.comments.isEmpty())
            o << ld.comments.join('\n') << "\n";
    }
    o << "\\documentclass[border=4pt]{standalone}\n"
      << "\\usepackage{pgfplots}\n"
      << "\\usepackage{pgfplotstable}\n"
      << "\\usepgfplotslibrary{groupplots}\n"
      << "\\pgfplotsset{compat=newest}\n";
    if (!colorDefs.isEmpty())
        o << colorDefs.join('\n') << "\n";
    if (!colormapDefs.isEmpty())
        o << colormapDefs.join('\n') << "\n";
    o << "\n\\begin{document}\n";
    if (!tables.isEmpty())
        o << tables.join('\n') << "\n";
    o << "\\begin{tikzpicture}\n"
      << QString("\\begin{groupplot}[\n  group style={group size=%1 by %2, horizontal sep=1.8cm, "
                 "vertical sep=1.6cm}\n]\n")
                 .arg(cols)
                 .arg(rows);

    for (const LayerExportData &ld : layers) {
        o << "\\nextgroupplot[\n  " << ld.axisOpts.join(",\n  ") << "\n]\n";
        if (!ld.plots.value(0).isEmpty())
            o << ld.plots.value(0).join('\n') << "\n";
        if (!ld.extraDrawCommands.isEmpty())
            o << ld.extraDrawCommands.join('\n') << "\n";
    }
    o << "\\end{groupplot}\n";
    // the right and top axes, each over its panel
    for (int i = 0; i < layers.size(); ++i)
        for (const QString &sec : layers[i].secondaryAxisBlocks) {
            const QString begin = QStringLiteral("\\begin{axis}[\n");
            o << begin
              << QString("  at={(group c%1r%2.south west)},\n  anchor=south west,\n")
                         .arg(i % cols + 1)
                         .arg(i / cols + 1)
              << sec.mid(begin.size());
        }
    o << "\\end{tikzpicture}\n"
      << "\\end{document}\n";
    o.flush();
    if (f.error() != QFileDevice::NoError)
        return fail(f.errorString());
    if (err && !skipped.isEmpty())
        *err = QObject::tr("These curves cannot be exported and were left out: %1")
                       .arg(skipped.join(", "));
    return true;
}

void exportDialog(Graph *g, QWidget *parent)
{
    if (!g)
        return;
    QString path = QFileDialog::getSaveFileName(parent, QObject::tr("Export to pgfplots"),
                                                QString(), "LaTeX (*.tex)");
    if (path.isEmpty())
        return;
    if (QFileInfo(path).suffix().isEmpty())
        path += ".tex";
    QString err;
    if (!write(g, path, &err))
        QMessageBox::critical(parent, QObject::tr("Export Error"), err);
    else if (!err.isEmpty())
        QMessageBox::information(parent, QObject::tr("Export to pgfplots"), err);
}

void exportDialog(MultiLayer *ml, QWidget *parent)
{
    if (!ml)
        return;
    QString path = QFileDialog::getSaveFileName(parent, QObject::tr("Export to pgfplots"),
                                                QString(), "LaTeX (*.tex)");
    if (path.isEmpty())
        return;
    if (QFileInfo(path).suffix().isEmpty())
        path += ".tex";
    QString err;
    if (!writeMultiLayer(ml, path, &err))
        QMessageBox::critical(parent, QObject::tr("Export Error"), err);
    else if (!err.isEmpty())
        QMessageBox::information(parent, QObject::tr("Export to pgfplots"), err);
}

} // namespace PgfplotsExport
