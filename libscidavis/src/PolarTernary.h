/***************************************************************************
    File                 : PolarTernary.h
    Project              : SciDAVis
    Description          : Polar (r, theta) and Ternary (A, B, C) plot curves
                           and coordinate grid overlays.
 ***************************************************************************/
#ifndef POLAR_TERNARY_H
#define POLAR_TERNARY_H

#include "PlotCurve.h"
#include <QColor>
#include <QString>
#include <qwt_plot_item.h>

//! Concentric circular grid + radial spokes + angular labels for Polar plots.
class PolarGridItem : public QwtPlotItem
{
public:
    enum { Rtti_PolarGrid = QwtPlotItem::Rtti_PlotUserItem + 51 };

    PolarGridItem(double rMax = 1.0, bool degrees = true);

    int rtti() const override { return Rtti_PolarGrid; }
    void draw(QPainter *painter, const QwtScaleMap &xMap, const QwtScaleMap &yMap,
              const QRectF &canvasRect) const override;

    double rMax() const { return d_r_max; }
    void setRMax(double rMax);

    bool degrees() const { return d_degrees; }
    void setDegrees(bool deg) { d_degrees = deg; }

    QColor gridColor() const { return d_grid_color; }
    void setGridColor(const QColor &c) { d_grid_color = c; }

private:
    double d_r_max;
    bool d_degrees;
    QColor d_grid_color = QColor(180, 188, 200);
};

//! Equilateral triangle grid + percentage ticks + vertex titles for Ternary plots.
class TernaryGridItem : public QwtPlotItem
{
public:
    enum { Rtti_TernaryGrid = QwtPlotItem::Rtti_PlotUserItem + 52 };

    TernaryGridItem(const QString &labelA = QStringLiteral("A"),
                    const QString &labelB = QStringLiteral("B"),
                    const QString &labelC = QStringLiteral("C"));

    int rtti() const override { return Rtti_TernaryGrid; }
    void draw(QPainter *painter, const QwtScaleMap &xMap, const QwtScaleMap &yMap,
              const QRectF &canvasRect) const override;

    QString labelA() const { return d_label_a; }
    QString labelB() const { return d_label_b; }
    QString labelC() const { return d_label_c; }
    void setVertexLabels(const QString &a, const QString &b, const QString &c);

private:
    QString d_label_a;
    QString d_label_b;
    QString d_label_c;
    QColor d_grid_color = QColor(185, 192, 204);
};

//! DataCurve mapping (theta, r) columns to Cartesian (r cos theta, r sin theta).
class PolarCurve : public DataCurve
{
public:
    PolarCurve(Table *t, const QString &thetaCol, const QString &rCol, bool degrees = true,
               int startRow = 0, int endRow = -1);

    bool degrees() const { return d_degrees; }
    void setDegrees(bool deg);

    double maxRadius() const { return d_max_radius; }

    bool loadData() override;
    //! Where the plot has the point of this row (also of an excluded one)
    bool rowPosition(int row, double &x, double &y) const;
    QString savePolarToString() const;

private:
    bool d_degrees = true;
    double d_max_radius = 1.0;
};

//! DataCurve mapping 3 columns (A, B, C) to equilateral barycentric coordinates.
class TernaryCurve : public DataCurve
{
public:
    TernaryCurve(Table *t, const QString &aCol, const QString &bCol, const QString &cCol,
                 int startRow = 0, int endRow = -1);

    QString cColumnName() const { return d_c_column; }
    void setCColumnName(const QString &cCol) { d_c_column = cCol; }

    bool updateData(Table *t, const QString &colName) override;
    void updateColumnNames(const QString &oldName, const QString &newName,
                           bool updateTableName) override;
    bool loadData() override;
    QString plotAssociation() override;
    //! Where the plot has the point of this row (also of an excluded one)
    bool rowPosition(int row, double &x, double &y) const;
    QString saveTernaryToString() const;

private:
    QString d_c_column;
};

#endif // POLAR_TERNARY_H
