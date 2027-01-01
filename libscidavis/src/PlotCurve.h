/***************************************************************************
    File                 : PlotCurve.h
    Project              : SciDAVis
    --------------------------------------------------------------------
    Copyright            : (C) 2007 by Ion Vasilief
    Email (use @ for *)  : ion_vasilief*yahoo.fr
    Description          : AbstractPlotCurve and DataCurve classes

 ***************************************************************************/

/***************************************************************************
 *                                                                         *
 *  This program is free software; you can redistribute it and/or modify   *
 *  it under the terms of the GNU General Public License as published by   *
 *  the Free Software Foundation; either version 2 of the License, or      *
 *  (at your option) any later version.                                    *
 *                                                                         *
 *  This program is distributed in the hope that it will be useful,        *
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of         *
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the          *
 *  GNU General Public License for more details.                           *
 *                                                                         *
 *   You should have received a copy of the GNU General Public License     *
 *   along with this program; if not, write to the Free Software           *
 *   Foundation, Inc., 51 Franklin Street, Fifth Floor,                    *
 *   Boston, MA  02110-1301  USA                                           *
 *                                                                         *
 ***************************************************************************/
#ifndef PLOTCURVE_H
#define PLOTCURVE_H

#include "QwtCompat.h"
#include <qwt_plot_curve.h>
#include "Table.h"

class QwtLinearColorMap;

//! One x value for a whole array of y values (used by box plots).
struct QwtSingleArrayData
{
    QwtSingleArrayData(const double x, QVector<double> y, size_t = 0) : d_x(x), d_y(y) {}
    double d_x;
    QVector<double> d_y;
};

//! Abstract 2D plot curve class
class PlotCurve : public QwtPlotCurve
{

public:
    PlotCurve(const QString &name = {}) : QwtPlotCurve(name), d_type(0) {};

    int type() const { return d_type; };
    void setType(int t) { d_type = t; };

    // Qwt 5 style access to the samples, kept so that the rest of the code reads the same
    double x(int i) const
    {
        if (i == 0 && dataSize() == 0 && d_has_single_x)
            return d_single_x;
        return sample(i).x();
    }
    double y(int i) const { return sample(i).y(); }
    void setData(const double *x, const double *y, int size) { setSamples(x, y, size); }

    // Qwt 5 style, value based symbol access (Qwt 6 hands out owned pointers)
    Symbol symbol() const
    {
        const QwtSymbol *s = QwtPlotCurve::symbol();
        return s ? Symbol(*s) : Symbol();
    }
    void setSymbol(const QwtSymbol &s) { QwtPlotCurve::setSymbol(Symbol(s).clone()); }
    void setData(const QVector<double> &x, const QVector<double> &y) { setSamples(x, y); }
    void setData(const QwtSingleArrayData &d)
    {
        d_single_x = d.d_x;
        d_has_single_x = true;
        setSamples(QVector<double>(d.d_y.size(), d.d_x), d.d_y);
    }

    QRectF boundingRect() const;

protected:
    //! In a vector file (PDF, SVG) symbols outside of the canvas are left out
    void drawSymbols(QPainter *painter, const QwtSymbol &symbol, const QwtScaleMap &xMap,
                     const QwtScaleMap &yMap, const QRectF &canvasRect, int from,
                     int to) const override;

    int d_type;
    double d_single_x = 0.0;
    bool d_has_single_x = false;
};

class DataCurve : public PlotCurve
{

public:
    DataCurve(Table *t, const QString &xColName, const QString &name, int startRow = 0,
              int endRow = -1);

    QString xColumnName() { return d_x_column; };
    void setXColumnName(const QString &name) { d_x_column = name; };

    QString yColumnName() { return title().text(); }
    void setYColumnName(const QString &name) { setTitle(name); }

    Table *table() const { return d_table; };
    void setTable(Table *t) { d_table = t; };
    void copyCurveExtras(const DataCurve *other);

    int startRow() { return d_start_row; };
    int endRow() { return d_end_row; };
    void setRowRange(int startRow, int endRow);

    bool isFullRange();
    void setFullRange();

    virtual bool updateData(Table *t, const QString &colName);
    virtual bool loadData();
    //! There are values, but all of them are excluded: the curve stays, without points
    static bool allExcluded(const QList<Column *> &columns, int from, int to);
    QList<QVector<double>> convertData(const QList<Column *> &cols, const QList<int> &axes) const;
    void setNamesAtAxis(Graph *g, int axis, const Column *col, const QList<int> &rows) const;

    //! Returns the row index in the data source table corresponding to the data point index.
    int tableRow(int point);

    void remove();

    /**
     * \brief A list of data sources for this curve.
     *
     * Elements must be in either of the following forms:
     *  - &lt;id of X column> "(X)," &lt;id of Y column> "(Y)" [ "," &lt;id of error column>
     * ("(xErr)" | "(yErr)") ]
     *  - &lt;id of Xstart column> "(X)," &lt;id of Ystart column>"(Y)," &lt;id of Xend column>
     * "(X)," &lt;id of Yend column> "(Y)"\n (denoting start and end coordinates for the #VectXYXY
     * style)
     *  - &lt;id of Xstart column> "(X)," &lt;id of Ystart column> "(Y)," &lt;id of angle column>
     * "(A)," &lt;id of magnitude column> "(M)"\n (denoting start coordinates, angle in radians and
     * length for the #VectXYAM style)
     *
     * Column ids are of the form '&lt;name of table> "_" &lt;name of column>'.
     */
    virtual QString plotAssociation();
    //! The same for the user: "table: x(X),y(Y)", without the name of the table before every column.
    QString shownAssociation();
    virtual void updateColumnNames(const QString &oldName, const QString &newName,
                                   bool updateTableName);

    //! The list of attached error bars.
    QList<DataCurve *> errorBarsList() { return d_error_bars; };
    //! Adds a single error bars curve to the list of attached error bars.
    void addErrorBars(DataCurve *c)
    {
        if (c)
            d_error_bars << c;
    };
    //! Remove a single error bars curve from the list of attached error bars.
    void removeErrorBars(DataCurve *c);
    //! Clears the list of attached error bars.
    void clearErrorBars();

    void setVisible(bool on);

    bool hasSelectedLabels();
    void setLabelsSelected(bool on = true);

    //! \name Per-point Color-Mapped Scatter & Bubble Mapping
    //@{
    static QStringList colorPaletteNames();
    static QwtLinearColorMap *createColorMap(const QString &paletteName);

    QString colorColumnName() const { return d_color_column; }
    void setColorColumnName(const QString &colName);

    QString sizeColumnName() const { return d_size_column; }
    void setSizeColumnName(const QString &colName);

    QString colorPalette() const { return d_color_palette; }
    void setColorPalette(const QString &palette);

    bool colorAutoRange() const { return d_color_auto; }
    void setColorAutoRange(bool on) { d_color_auto = on; }

    double colorMin() const { return d_color_min; }
    double colorMax() const { return d_color_max; }
    void setColorRange(double lo, double hi);

    double symbolSizeMin() const { return d_size_min; }
    double symbolSizeMax() const { return d_size_max; }
    void setSymbolSizeRange(double lo, double hi);

    bool showColorBar() const { return d_show_colorbar; }
    //! The right axis is the colour bar of this curve
    bool ownsColorBar() const
    {
        return d_show_colorbar && !d_color_column.isEmpty() && !d_color_values.isEmpty();
    }
    void setShowColorBar(bool on);

    bool hasPointMapping() const { return !d_color_column.isEmpty() || !d_size_column.isEmpty(); }
    void updateColorBar();
    QString saveColorBubbleToString(int curveIndex) const;
    //@}

    //! \name Per-point Data Labels
    //@{
    enum LabelSource {
        NoLabels = 0,
        YValues = 1,
        XValues = 2,
        XYValues = 3,
        RowNumber = 4,
        ColumnLabels = 5
    };
    int dataLabelSource() const { return d_label_source; }
    void setDataLabelSource(int src);
    QString dataLabelColumn() const { return d_label_column; }
    void setDataLabelColumn(const QString &colName);
    int dataLabelOffsetX() const { return d_label_offset_x; }
    int dataLabelOffsetY() const { return d_label_offset_y; }
    void setDataLabelOffset(int dx, int dy)
    {
        d_label_offset_x = dx;
        d_label_offset_y = dy;
    }
    int dataLabelRotation() const { return d_label_rotation; }
    void setDataLabelRotation(int deg) { d_label_rotation = deg; }
    QFont dataLabelFont() const { return d_label_font; }
    void setDataLabelFont(const QFont &f) { d_label_font = f; }
    QColor dataLabelColor() const { return d_label_color; }
    void setDataLabelColor(const QColor &c) { d_label_color = c; }
    bool dataLabelHalo() const { return d_label_halo; }
    void setDataLabelHalo(bool on) { d_label_halo = on; }
    bool dataLabelSkipOverlap() const { return d_label_skip_overlap; }
    void setDataLabelSkipOverlap(bool on) { d_label_skip_overlap = on; }
    int dataLabelPrecision() const { return d_label_precision; }
    void setDataLabelPrecision(int prec);
    bool hasDataLabels() const { return d_label_source != NoLabels; }
    const QVector<QString> &pointLabels() const { return d_point_labels; }
    QString saveDataLabelsToString(int curveIndex) const;
    //@}

    //! \name Stacked Y-Offset (Waterfall)
    //@{
    double yOffset() const { return d_y_offset; }
    void setYOffset(double dy);
    QString saveYOffsetToString(int curveIndex) const;
    //@}

protected:
    void drawSeries(QPainter *painter, const QwtScaleMap &xMap, const QwtScaleMap &yMap,
                    const QRectF &canvasRect, int from, int to) const override;
    void drawSymbols(QPainter *painter, const QwtSymbol &symbol, const QwtScaleMap &xMap,
                     const QwtScaleMap &yMap, const QRectF &canvasRect, int from,
                     int to) const override;
    void drawDataLabels(QPainter *painter, const QwtScaleMap &xMap, const QwtScaleMap &yMap,
                        const QRectF &canvasRect, int from, int to) const;
    void rebuildDataLabels();
    //! The values that give the points their colours and sizes, see #d_index_to_row
    void loadPointMapping();
    //! The name with the table before it: only such names are told by the table when data change
    QString fullColumnName(const QString &name) const;

    //! The data source table.
    Table *d_table;
    //! List of the error bar curves associated to this curve.
    QList<DataCurve *> d_error_bars;
    //!\brief The name of the column used for abscissae values.
    /*
     *The column name used for Y values is stored in title().text().
     */
    QString d_x_column;
    //! First row of #d_tabel to be plotted, provided all relevant columns have valid entries.
    int d_start_row;
    //! Last row of #d_tabel to be plotted, provided all relevant columns have valid entries.
    int d_end_row;

    /**
     * \brief Mapping of curve indices to row indices in #d_table.
     *
     * Besides #d_start_row and #d_end_row, this takes into account rows which had invalid entries
     * in one of the relevant columns the last time convertData() was called. Usually, changes in
     * validity should cause the curve to be updated via updateData(); however, subclasses of
     * DataCurve may depend on more columns than X and Y (in particular, this is true of vector
     * curves); so DataCurve cannot (within the current architecture) compute this mapping on demand
     * and has to store it like this.
     */
    mutable QVector<int> d_index_to_row;
    //! Axes that got names of months or days from a column, and its mode. Later the user may choose other labels.
    mutable QHash<int, SciDAVis::ColumnMode> d_named_axes;

    QString d_color_column;
    QString d_size_column;
    QString d_color_palette = QStringLiteral("Viridis");
    bool d_color_auto = true;
    double d_color_min = 0.0;
    double d_color_max = 1.0;
    double d_size_min = 4.0;
    double d_size_max = 20.0;
    bool d_show_colorbar = true;
    QVector<double> d_color_values;
    QVector<double> d_size_values;

    int d_label_source = NoLabels;
    QString d_label_column;
    int d_label_offset_x = 0;
    int d_label_offset_y = -8;
    int d_label_rotation = 0;
    QFont d_label_font;
    QColor d_label_color = Qt::black;
    bool d_label_halo = true;
    bool d_label_skip_overlap = true;
    int d_label_precision = 4;
    QVector<QString> d_point_labels;

    double d_y_offset = 0.0;

private:
    bool validCurveType();
};
#endif
