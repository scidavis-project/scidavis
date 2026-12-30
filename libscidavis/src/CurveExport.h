/***************************************************************************
    File                 : CurveExport.h
    Description          : The curves of a layer as gnuplot and pgfplots need them
 ***************************************************************************/
#ifndef CURVE_EXPORT_H
#define CURVE_EXPORT_H

#include "QwtCompat.h"

#include <QBrush>
#include <QColor>
#include <QPair>
#include <QPen>
#include <QPointF>
#include <QStringList>
#include <QVector>

class Graph;

//! What is drawn, in the units of the axes; free of the classes of the curves.
struct ExportCurve
{
    enum Kind {
        Line,
        StepsLate, //!< goes along x first, then up or down
        StepsEarly, //!< goes up or down first
        Sticks,
        Bars, //!< x is the middle of the bar, see barWidth
        HorizontalBars,
        YErrors, //!< low and high are the ends of the bars
        XErrors,
        Band //!< filled errors: x and y are the closed outline
    };
    Kind kind = Line;
    QString title;
    QVector<double> x, y, low, high;
    double barWidth = 0;
    double opacity = 1; //!< of a band
    QPen pen;
    QBrush brush;
    Symbol symbol;
    bool hasLine = false, hasSymbol = false;
    bool top = false, right = false; //!< the axes of the curve
    bool hasLabels = false;
    QStringList pointLabels;
    int labelOffsetX = 0, labelOffsetY = -8, labelRotation = 0;
    QColor labelColor = Qt::black;
    bool labelHalo = true;
    double labelFontPt = 9.0;
};

//! Summary geometry for a Box / Violin curve (with optional KDE outline and jitter points).
struct ExportBox
{
    QString title;
    double x = 1.0;
    double halfWidth = 0.35;
    double boxLow = 0.0, boxHigh = 0.0, median = 0.0, mean = 0.0;
    double whiskerLow = 0.0, whiskerHigh = 0.0, minVal = 0.0, maxVal = 0.0;
    bool hasBox = true;
    bool hasWhiskers = true;
    bool isViolin = false;
    bool hasInnerBox = false;
    bool showJitter = false;
    QVector<double> kdeY;
    QVector<double> kdeHalfW;
    QVector<QPointF> jitter;
    QPen pen;
    QBrush brush;
};

//! Matrix spectrogram / color map data for export.
struct ExportSpectrogram
{
    QString title;
    double xMin = 0.0, xMax = 1.0, yMin = 0.0, yMax = 1.0, zMin = 0.0, zMax = 1.0;
    int rows = 0, cols = 0;
    QVector<double> zValues; //!< row-major: r=0 at yMin .. r=rows-1 at yMax
    QVector<QPair<double, QColor>> colorStops;
    bool hasColorBar = true;
    bool showImage = true;
    bool showContour = false;
};

//! The labels of an axis with dates, names or texts; an axis with numbers has none.
struct ExportTicks
{
    QVector<double> values;
    QStringList labels;
};

//! The visible curves in the order of drawing; the names of what has no counterpart go to `skipped`.
QList<ExportCurve> exportCurves(Graph *g, QStringList *skipped, bool includeSpecial = false);
QList<ExportBox> exportBoxes(Graph *g);
QList<ExportSpectrogram> exportSpectrograms(Graph *g);
ExportTicks exportTicks(Graph *g, int axis);

#endif
