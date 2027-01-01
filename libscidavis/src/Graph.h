/***************************************************************************
    File                 : Graph.h
    Project              : SciDAVis
    --------------------------------------------------------------------
    Copyright            : (C) 2006 by Ion Vasilief, Tilman Benkert
    Email (use @ for *)  : ion_vasilief*yahoo.fr, thzs*gmx.net
    Description          : Graph widget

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
#ifndef GRAPH_H
#define GRAPH_H

#include "QwtCompat.h"
#include <QList>
#include <QPointer>
#include <QPrinter>
#include <QVector>
#include <QEvent>
#include <QMap>

#include <qwt_plot.h>
#include <qwt_plot_marker.h>
#include <qwt_plot_curve.h>

#include "Plot.h"
#include "Table.h"
#include "PlotToolInterface.h"
#include "core/column/Column.h"

class QwtPlotCurve;
class QwtPlotZoomer;
class QwtPieCurve;
class Table;
class Legend;
class ArrowMarker;
class ImageMarker;
class TitlePicker;
class ScalePicker;
class CanvasPicker;
class ApplicationWindow;
class Matrix;
class SelectionMoveResizer;
class RangeSelectorTool;
class DataCurve;
class PlotCurve;
class QwtErrorPlotCurve;
class InsetFrame;
class ReferenceItem;
class PolarGridItem;
class TernaryGridItem;
struct GraphAxesSnapshot;

//! Structure containing curve layout parameters
typedef struct CurveLayout_struct
{
    unsigned int lCol; //!< line color
    int lWidth; //!< line width
    int lStyle; //!< line style
    int lCapStyle = 0; //!< line CapStyle
    int lJoinStyle = 0x40; //!< line JoinStyle
    QString lCustomDash;
    int filledArea; //!< flag: toggles area filling under curve
    unsigned int aCol; //!< curve area color
    int aStyle; //!< area filling style
    unsigned int symCol; //!< symbol outline color
    bool symbolFill; //!< flag: toggles symbol filling
    unsigned int fillCol; //!< symbol fill color
    int penWidth; //!< symbol outline width
    int sSize; //!< symbol size
    int sType; //!< symbol type (shape)
    int connectType; //!< symbol connection type
} CurveLayout;

/**
 * \brief A 2D-plotting widget.
 *
 * Graphs are managed by a MultiLayer, where they are sometimes referred to as "graphs" and
 * sometimes as "layers". Other parts of the code also call them "plots", regardless of the fact
 * that there's also a class Plot. Within the user interface, they are quite consistently called
 * "layers".
 *
 * Each graph owns a Plot called #d_plot, which handles parts of the curve, axis and marker
 * management (similarly to QwtPlot), as well as the pickers #d_zoomer (a QwtPlotZoomer),
 * #titlePicker (a TitlePicker), #scalePicker (a ScalePicker) and #cp (a CanvasPicker), which handle
 * various parts of the user interaction.
 *
 * Graph contains support for various curve types (see #CurveType),
 * some of them relying on SciDAVis-specific QwtPlotCurve subclasses for parts of the functionality.
 *
 * %Note that some of Graph's methods are implemented in analysis.cpp.
 *
 * \section future_plans Future Plans
 * Merge with Plot and CanvasPicker.
 * Think about merging in TitlePicker and ScalePicker.
 * On the other hand, things like range selection, peak selection or (re)moving data points could be
 * split out into tool classes like QwtPlotZoomer or SelectionMoveResizer.
 *
 * What definitely should be split out are plot types like histograms and pie charts (TODO: which
 * others?). We need a generic framework for this in any case so that new plot types can be
 * implemented in plugins, and Graph could do with a little diet. Especially after merging in Plot
 * and CanvasPicker. [ Framework needs to support plug-ins; assigned to knut ]
 *
 * Add support for floating-point line widths of curves and axes (request 2300).
 * [ assigned to thzs ]
 */

class Graph : public QWidget
{
    Q_OBJECT

public:
    Graph(QWidget *parent = 0, QString name = QString(), Qt::WindowFlags f = Qt::Widget);
    ~Graph();

    enum Axis { Left, Right, Bottom, Top };
    enum class AxisType : int {
        Numeric = 0,
        Txt = 1,
        Day = 2,
        Month = 3,
        Time = 4,
        Date = 5,
        ColHeader = 6,
        DateTime = 22
    };
    enum MarkerType { None = -1, Text = 0, Arrow = 1, Image = 2 };
    enum CurveType {
        Line,
        Scatter,
        LineSymbols,
        VerticalBars,
        Area,
        Pie,
        VerticalDropLines,
        Spline,
        HorizontalSteps,
        Histogram,
        HorizontalBars,
        VectXYXY,
        ErrorBars,
        Box,
        VectXYAM,
        VerticalSteps,
        ColorMap,
        GrayMap,
        ContourMap,
        Function,
        Polar,
        Ternary
    };

    Plot *d_plot;
    QwtPlotZoomer *d_zoomer[2];
    TitlePicker *titlePicker;
    ScalePicker *scalePicker;
    CanvasPicker *cp;

    static int mapToQwtAxis(int axis);

    //! Returns the name of the parent MultiLayer object.
    QString parentPlotName();

    //! Change the active tool, deleting the old one if it exists.
    void setActiveTool(PlotToolInterface *tool);
    //! Return the active tool, or NULL if none is active.
    PlotToolInterface *activeTool() const { return d_active_tool; }

    Grid *grid() { return d_plot->grid(); };

    void exportPainter(QPaintDevice &paintDevice, bool keepAspect = false, QRect rect = QRect());
    void exportPainter(QPainter &painter, bool keepAspect = false, QRect rect = QRect(),
                       QSize size = QSize());
public slots:
    //! Accessor method for #d_plot.
    Plot *plotWidget() const { return d_plot; };
    //! Everything of g; without markers no texts, legend, images and arrows
    void copy(ApplicationWindow *parent, Graph *g, bool markers = true);
    //! This layer shows a part of `source` enlarged: it keeps its axes when the data change, and `source`
    //! has a frame around this part.
    void setInsetOf(Graph *source);
    Graph *insetOf() const { return d_inset_of; }

    //! \name Pie Curves
    //@{
    //! Returns true if this Graph is a pie plot, false otherwise.
    bool isPiePlot() const { return (c_type.count() == 1 && c_type[0] == Pie); };
    void plotPie(Table *w, const QString &name, int startRow = 0, int endRow = -1);
    //! Used when restoring a pie plot from a project file
    void plotPie(Table *w, const QString &name, const QPen &pen, int brush, int size,
                 int firstColor, int startRow = 0, int endRow = -1, bool visible = true);
    void removePie();
    QString pieLegendText();
    QString savePieCurveLayout();
    //@}

    bool insertCurvesList(Table *w, const QStringList &names, int style, int lWidth, int sSize,
                          int startRow = 0, int endRow = -1);
    bool insertCurve(Table *w, const QString &name, int style, int startRow = 0, int endRow = -1);
    bool insertCurve(Table *w, int xcol, const QString &name, int style);
    bool insertCurve(Table *w, const QString &xColName, const QString &yColName, int style,
                     int startRow = 0, int endRow = -1);
    void insertPlotItem(QwtPlotItem *i, int type);

    //! Shows/Hides a curve defined by its index.
    void showCurve(int index, bool visible = true);
    int visibleCurves();

    //! Removes a curve defined by its index.
    void removeCurve(int index);
    /**
     * \brief Removes a curve defined by its title string s.
     */
    void removeCurve(const QString &s);
    /**
     * \brief Removes all curves defined by the title/plot association string s.
     */
    void removeCurves(const QString &s);

    void updateCurvesData(Table *w, const QString &yColName);

    int curves() const { return n_curves; };
    bool validCurvesDataSize() const;
    double selectedXStartValue();
    double selectedXEndValue();

    long curveKey(int curve) { return c_keys[curve]; }
    int curveIndex(long key) const { return c_keys.indexOf(key); }
    //! Map curve pointer to index.
    int curveIndex(QwtPlotCurve *c) const;
    //! map curve title to index
    int curveIndex(const QString &title) const { return plotItemsList().indexOf(title); }
    //! get curve by index
    QwtPlotCurve *curve(int index) const;
    //! get curve by name
    QwtPlotCurve *curve(const QString &title) const { return curve(curveIndex(title)); }

    //! Returns the names of all the curves suitable for data analysis, as a string list. The list excludes error bars and spectrograms.
    QStringList analysableCurvesList();
    //! Returns the names of all the QwtPlotCurve items on the plot, as a string list
    QStringList curvesList();
    //! Returns the names of all plot items, including spectrograms, as a string list
    QStringList plotItemsList() const;
    //! get plotted item by index
    QwtPlotItem *plotItem(int index);
    //! get plot item by index
    int plotItemIndex(QwtPlotItem *it) const;

    void updateCurveNames(const QString &oldName, const QString &newName,
                          bool updateTableName = true);

    int curveType(int curveIndex);
    //! Test whether curve can be converted to type using setCurveType().
    static bool canConvertTo(QwtPlotCurve *curve, CurveType type);
    //! Change the type of the given curve.
    /**
     * The option to disable updating is provided so as not to break the project opening code
     * (ApplicationWindow::openGraph()).
     */
    void setCurveType(int curve, CurveType type, bool update = true);
    void setCurveFullRange(int curveIndex);

    //! \name Output: Copy/Export/Print
    //@{
    void print();
    void setScaleOnPrint(bool on) { d_scale_on_print = on; };
    void printCropmarks(bool on) { d_print_cropmarks = on; };

    void copyImage();
    //! Provided for convenience in scripts
    void exportToFile(const QString &fileName);
    void exportSVG(const QString &fname);
    void exportVector(const QString &fileName, int res = 0, bool color = true,
                      bool keepAspect = true, QPageSize pageSize = QPageSize(QPageSize::Custom),
                      QPageLayout::Orientation orientation = QPageLayout::Portrait);
    void exportImage(const QString &fileName, int quality = -1);
    //@}

    void replot() { d_plot->replot(); };
    void updatePlot();

    //! \name Error Bars
    //@{
    bool addErrorBars(const QString &xColName, const QString &yColName, Table *errTable,
                      const QString &errColName, int type = 1, int width = 1, int cap = 8,
                      const QColor &color = QColor(Qt::black), bool through = false,
                      bool minus = true, bool plus = true, bool band = false, int opacity = 25);

    bool addErrorBars(const QString &yColName, Table *errTable, const QString &errColName,
                      int type = 1, int width = 1, int cap = 8,
                      const QColor &color = QColor(Qt::black), bool through = false,
                      bool minus = true, bool plus = true, bool band = false, int opacity = 25);

    void updateErrorBars(QwtErrorPlotCurve *er, bool xErr, int width, int cap, const QColor &c,
                         bool plus, bool minus, bool through, bool band = false, int opacity = 25);

    //! Returns a valid master curve for the error bars curve.
    DataCurve *masterCurve(QwtErrorPlotCurve *er);
    //! Returns a valid master curve for a plot association.
    DataCurve *masterCurve(const QString &xColName, const QString &yColName);
    //@}

    //! \name Event Handlers
    //@{
    void contextMenuEvent(QContextMenuEvent *);
    void closeEvent(QCloseEvent *e);
    bool focusNextPrevChild(bool next);
    //@}

    //! Set axis scale
    void setScale(int axis, double start, double end, double step = 0.0, int majorTicks = 5,
                  int minorTicks = 5, int type = 0, bool inverted = false);
    double axisStep(int axis) { return d_user_step[axis]; };

    //! \name Curves Layout
    //@{
    CurveLayout initCurveLayout(int style, int curves = 0);
    static CurveLayout initCurveLayout();
    //! Set layout parameters of the curve given by index.
    void updateCurveLayout(int index, const CurveLayout *cL);
    //! Tries to guess not already used curve color and symbol style
    void guessUniqueCurveLayout(int &colorIndex, int &symbolIndex);
    //! the colours that new curves get, one after another
    static const QList<QColor> &autoColors();
    //@}

    //! \name Zoom
    //@{
    void zoomed(const QRectF &);
    void zoom(bool on);
    void zoomOut();
    bool zoomOn();
    void zoomAxisAt(int axis, double factor, double anchorValue);
    void zoomAt(const QPoint &canvasPos, double factor);
    void panBy(const QPoint &deltaPx);
    //@}

    void setAutoScale();
    void updateScale();

    //! \name Saving to File
    //@{
    QString saveToString(bool saveAsTemplate = false);
    QString saveScale();
    QString saveScaleTitles();
    QString saveFonts();
    QString saveMarkers();
    QString saveCurveLayout(int index);
    QString saveAxesTitleColors();
    QString saveAxesColors();
    QString saveEnabledAxes();
    QString saveCanvas();
    QString saveTitle();
    QString saveAxesTitleAlignement();
    QString saveEnabledTickLabels();
    QString saveTicksType();
    QString saveCurves();
    QString saveLabelsFormat();
    QString saveLabelsRotation();
    QString saveAxesLabelsType();
    QString saveAxesBaseline();
    QString saveAxesFormulas();
    //@}

    //! \name Text Markers
    //@{
    void drawText(bool on);
    bool drawTextActive() { return drawTextOn; };
    long insertTextMarker(Legend *mrk);

    //! Used when opening a project file
    long insertTextMarker(const QStringList &list, int fileVersion);
    void updateTextMarker(const QString &text, int angle, int bkg, const QFont &fnt,
                          const QColor &textColor, const QColor &backgroundColor);

    QFont defaultTextMarkerFont() { return defaultMarkerFont; };
    QColor textMarkerDefaultColor() { return defaultTextMarkerColor; };
    QColor textMarkerDefaultBackground() { return defaultTextMarkerBackground; };
    int textMarkerDefaultFrame() { return defaultMarkerFrame; };
    void setTextMarkerDefaults(int f, const QFont &font, const QColor &textCol,
                               const QColor &backgroundCol);

    void setCopiedMarkerType(Graph::MarkerType type) { selectedMarkerType = type; };
    void setCopiedMarkerEnds(const QPoint &start, const QPoint &end);
    void setCopiedTextOptions(int bkg, const QString &text, const QFont &font, const QColor &color,
                              const QColor &bkgColor, int angle = 0);
    void setCopiedArrowOptions(int width, Qt::PenStyle style, const QColor &color, bool start,
                               bool end, int headLength, int headAngle, bool filledHead);
    void setCopiedImageName(const QString &fn) { auxMrkFileName = fn; };
    QRect copiedMarkerRect() { return QRect(auxMrkStart, auxMrkEnd); };
    QVector<int> textMarkerKeys() { return d_texts; };
    Legend *textMarker(long id);

    void addTimeStamp();

    void removeLegend();
    void removeLegendItem(int index);
    void addLegendItem(const QString &colName);
    void insertLegend(const QStringList &lst, int fileVersion);
    Legend *legend();
    Legend *newLegend();
    Legend *newLegend(const QString &text);
    bool hasLegend() { return legendMarkerID >= 0; };

    //! Creates a new legend text using the curves titles
    QString legendText();
    //@}

    //! \name Line Markers
    //@{
    ArrowMarker *arrow(long id);
    void addArrow(ArrowMarker *mrk);

    //! Used when opening a project file
    void addArrow(QStringList list, int fileVersion);
    QVector<int> lineMarkerKeys() { return d_lines; };

    //!Draws a line/arrow depending on the value of "arrow"
    void drawLine(bool on, bool arrow = false);
    bool drawArrow() { return drawArrowOn; };
    bool drawLineActive() { return drawLineOn; };

    Qt::PenStyle arrowLineDefaultStyle() { return defaultArrowLineStyle; };
    bool arrowHeadDefaultFill() { return defaultArrowHeadFill; };
    int arrowDefaultWidth() { return defaultArrowLineWidth; };
    int arrowHeadDefaultLength() { return defaultArrowHeadLength; };
    int arrowHeadDefaultAngle() { return defaultArrowHeadAngle; };
    QColor arrowDefaultColor() { return defaultArrowColor; };

    void setArrowDefaults(int lineWidth, const QColor &c, Qt::PenStyle style, int headLength,
                          int headAngle, bool fillHead);
    bool arrowMarkerSelected();
    //@}

    //! \name Image Markers
    //@{
    ImageMarker *imageMarker(long id);
    QVector<int> imageMarkerKeys() { return d_images; };
    ImageMarker *addImage(ImageMarker *mrk);
    ImageMarker *addImage(const QString &fileName);

    void insertImageMarker(const QStringList &lst, int fileVersion);
    bool imageMarkerSelected();
    void updateImageMarker(int x, int y, int width, int height);
    //@}

    //! \name Common to all Markers
    //@{
    void removeMarker();
    void cutMarker();
    void copyMarker();
    void pasteMarker();
    //! Keep the markers on screen each time the scales are modified by adding/removing curves
    void updateMarkersBoundingRect();

    long selectedMarkerKey();
    /*!\brief Set the selected marker.
     * \param mrk key of the marker to be selected.
     * \param add whether the marker is to be added to an existing selection.
     * If <i>add</i> is false (the default) or there is no existing selection, a new
     * SelectionMoveResizer is created and stored in #d_markers_selector.
     */
    void setSelectedMarker(long mrk, bool add = false);
    QwtPlotMarker *selectedMarkerPtr();
    bool markerSelected();
    //! Reset any selection states on markers.
    void deselectMarker();
    MarkerType copiedMarkerType() { return selectedMarkerType; };
    //@}

    //! \name Axes
    //@{
    QList<AxisType> axesType();

    QStringList scalesTitles();
    void setXAxisTitle(const QString &text);
    void setYAxisTitle(const QString &text);
    void setRightAxisTitle(const QString &text);
    void setTopAxisTitle(const QString &text);
    void setAxisTitle(int axis, const QString &text);
    QString axisTitle(int axis) { return d_plot->axisTitle(axis).text(); }

    QFont axisTitleFont(int axis);
    void setXAxisTitleFont(const QFont &fnt);
    void setYAxisTitleFont(const QFont &fnt);
    void setRightAxisTitleFont(const QFont &fnt);
    void setTopAxisTitleFont(const QFont &fnt);
    void setAxisTitleFont(int axis, const QFont &fnt);

    void setAxisFont(int axis, const QFont &fnt);
    QFont axisFont(int axis);
    void initFonts(const QFont &scaleTitleFnt, const QFont &numbersFnt);

    QColor axisTitleColor(int axis);
    void setXAxisTitleColor(const QColor &c);
    void setYAxisTitleColor(const QColor &c);
    void setRightAxisTitleColor(const QColor &c);
    void setTopAxisTitleColor(const QColor &c);
    void setAxesTitleColor(QStringList l);

    int axisTitleAlignment(int axis);
    void setXAxisTitleAlignment(int align);
    void setYAxisTitleAlignment(int align);
    void setTopAxisTitleAlignment(int align);
    void setRightAxisTitleAlignment(int align);
    void setAxesTitlesAlignment(const QStringList &align);

    QColor axisColor(int axis);
    QStringList axesColors();
    void setAxesColors(const QStringList &colors);

    QColor axisNumbersColor(int axis);
    QStringList axesNumColors();
    void setAxesNumColors(const QStringList &colors);

    void showAxis(int axis, AxisType type, const QString &formatInfo, Table *table, bool axisOn,
                  int majTicksType, int minTicksType, bool labelsOn, const QColor &c, int format,
                  int prec, int rotation, int baselineDist, const QString &formula,
                  const QColor &labelsColor);

    void enableAxis(int axis, bool on = true);
    QVector<bool> enabledAxes();
    void enableAxes(QVector<bool> axesOn);
    void enableAxes(const QStringList &list);

    int labelsRotation(int axis);
    void setAxisLabelRotation(int axis, int rotation);

    QStringList enabledTickLabels();
    void setEnabledTickLabels(const QStringList &list);

    void setAxesLinewidth(int width);
    //! used when opening a project file
    void loadAxesLinewidth(int width);

    void drawAxesBackbones(bool yes);
    bool axesBackbones() { return drawAxesBackbone; };
    //! used when opening a project file
    void loadAxesOptions(const QString &s);

    QList<int> axesBaseline();
    void setAxesBaseline(const QList<int> &lst);
    void setAxesBaseline(QStringList &lst);

    void setMajorTicksType(const QList<int> &lst);
    void setMajorTicksType(const QStringList &lst);

    void setMinorTicksType(const QList<int> &lst);
    void setMinorTicksType(const QStringList &lst);

    int minorTickLength();
    int majorTickLength();
    void setAxisTicksLength(int axis, int majTicksType, int minTicksType, int minLength,
                            int majLength);
    void setTicksLength(int minLength, int majLength);
    void changeTicksLength(int minLength, int majLength);

    void setLabelsNumericFormat(const QStringList &l);
    void setLabelsNumericFormat(int axis, const QStringList &l);
    void setLabelsNumericFormat(int axis, int format, int prec = 6,
                                const QString &formula = QString());
    void setLabelsDateTimeFormat(int axis, AxisType type, const QString &formatInfo);
    void setLabelsDayFormat(int axis, int format);
    void setLabelsMonthFormat(int axis, int format);

    QString axisFormatInfo(int axis);
    QStringList axesLabelsFormatInfo() { return axesFormatInfo; };

    void setLabelsTextFormat(int axis, const Column *column, int startRow, int endRow);
    void setLabelsTextFormat(int axis, Table *table, const QString &columnName);
    void setLabelsColHeaderFormat(int axis, Table *table);

    QStringList getAxesFormulas() { return axesFormulas; };
    void setAxesFormulas(const QStringList &l) { axesFormulas = l; };
    void setAxisFormula(int pos, const QString &f) { axesFormulas[pos] = f; };
    //@}

    //! \name Canvas Frame
    //@{
    void drawCanvasFrame(bool frameOn, int width);
    void drawCanvasFrame(const QStringList &frame);
    void drawCanvasFrame(bool frameOn, int width, const QColor &color);
    QColor canvasFrameColor();
    int canvasFrameWidth();
    bool framed();
    //@}

    //! \name Plot Title
    //@{
    void setTitle(const QString &t);
    void setTitleFont(const QFont &fnt);
    void setTitleColor(const QColor &c);
    void setTitleAlignment(int align);

    bool titleSelected();
    void selectTitle();

    void removeTitle();
    void initTitle(bool on, const QFont &fnt);
    //@}

    //! \name Modifing insertCurve Data
    //@{
    int selectedCurveID();
    int selectedCurveIndex() { return curveIndex(selectedCurveID()); }
    QString selectedCurveTitle();
    //@}

    void disableTools();
    void cancelActiveTool();

    /*! Enables the data range selector tool.
     *
     * This one is a bit special, because other tools can depend upon an existing selection.
     * Therefore, range selection (like zooming) has to be provided in addition to the generic
     * tool interface.
     */
    bool enableRangeSelectors(const QObject *status_target = NULL, const char *status_slot = "");

    //! Check wether range selectors are currently enabled.
    bool rangeSelectorsEnabled() const { return !d_range_selector.isNull(); }

    //! \name Border and Margin
    //@{
    void setMargin(int d);
    void setFrame(int width = 1, const QColor &color = QColor(Qt::black));
    void setBackgroundColor(const QColor &color);
    void setCanvasBackground(const QColor &color);
    //@}

    void addFitCurve(QwtPlotCurve *c);
    void deleteFitCurves();
    QList<QwtPlotCurve *> fitCurvesList() { return d_fit_curves; };
    /*! Set start and end to to the curve's minimum and maximum.
     *
     * \return the number of total points
     */
    int range(const int index, double& start, double& end) const;



    //!  Used for VerticalBars, HorizontalBars and Histograms
    void setBarsGap(int curve, int gapPercent, int offset);

    //! \name Image Analysis Tools
    //@{
    void showIntensityTable();
    //@}

    //! \name User-defined Functions
    //@{
    bool modifyFunctionCurve(ApplicationWindow *parent, int curve, int type,
                             const QStringList &formulas, const QString &var, QList<double> &ranges,
                             int points);
    bool addFunctionCurve(ApplicationWindow *parent, int type, const QStringList &formulas,
                          const QString &var, QList<double> &ranges, int points,
                          const QString &title = {});
    //! Used when reading from a project file.
    bool insertFunctionCurve(ApplicationWindow *parent, const QStringList &func_spec, int points,
                             int fileVersion);
    //! Returns an unique function name
    QString generateFunctionName(const QString &name = tr("F"));
    //@}

    //! Provided for convenience in scripts.
    void createTable(const QString &curveName);
    void createTable(const QwtPlotCurve *curve);
    //! The points of a curve as an X and a Y column; what is not a number is an empty cell
    static QList<Column *> pointsAsColumns(const QwtPlotCurve *curve);
    //! Put a curve of the first two columns of the table in the place of a function, with its look
    bool replaceFunction(int index, Table *t);
    void activateGraph();

    //! \name Vector Curves
    //@{
    void plotVectorCurve(Table *w, const QStringList &colList, int style, int startRow = 0,
                         int endRow = -1);
    void updateVectorsLayout(int curve, const QColor &color, int width, int arrowLength,
                             int arrowAngle, bool filled, int position,
                             const QString &xEndColName = QString(),
                             const QString &yEndColName = QString());
    //@}

    //! \name Box Plots
    //@{
    void openBoxDiagram(Table *w, const QStringList &l, int fileVersion);
    void plotBoxDiagram(Table *w, const QStringList &names, int startRow = 0, int endRow = -1);
    //@}

    bool plotHistogram(Table *w, QStringList names, int startRow = 0, int endRow = -1);

    void setCurveSymbol(int index, const QwtSymbol &s);
    void setCurvePen(int index, const QPen &p);
    void setCurveBrush(int index, const QBrush &b);
    void setCurveStyle(int index, int s);

    //! \name Resizing
    //@{
    bool ignoresResizeEvents() { return ignoreResize; };
    void setIgnoreResizeEvents(bool ok) { ignoreResize = ok; };
    void resizeEvent(QResizeEvent *e);
    void changeEvent(QEvent *e) override;
    void hideEvent(QHideEvent *e);
    void scaleFonts(double factor);
    //! The sizes of the title, of the numbers and the title of each axis, and of the texts
    QList<double> fontSizes() const;
    void setFontSizes(const QList<double> &sizes);
    //! Scaled fonts have fractions of a point, the lines of the fonts in a project have not: one more line,
    //! which older versions skip. Empty when all sizes are whole numbers.
    QString saveFontSizes() const;
    void restoreFontSizes(const QString &line);
    //! Another place and size. The text is scaled here, if at all: a layer that is not seen gets its
    //! resize event later or not at all.
    void place(const QRectF &r, bool fonts);
    //! The place without rounding to pixels: a window that is made smaller and larger again has the
    //! layers where they were. The geometry, if the layer was moved in another way since.
    QRectF exactPlace() const;
    //@}

    void notifyChanges();

    void updateSecondaryAxis(int axis);
    void enableAutoscaling(bool yes) { m_autoscale = yes; };

    bool autoscaleFonts() { return autoScaleFonts; };
    void setAutoscaleFonts(bool yes) { autoScaleFonts = yes; };

    static int obsoleteSymbolStyle(int type);
    static QString penStyleName(Qt::PenStyle style);
    static Qt::PenStyle getPenStyle(const QString &s);
    static Qt::PenStyle getPenStyle(int style);
    static Qt::BrushStyle getBrushStyle(int style);
    static void showPlotErrorMessage(QWidget *parent, const QStringList &emptyColumns);
    static QPageSize::PageSizeId minPageSize(const QPrinter &printer, const QRect &r);

    void showTitleContextMenu();
    void copyTitle();
    void cutTitle();

    void removeAxisTitle();
    void cutAxisTitle();
    void copyAxisTitle();
    void showAxisTitleMenu(int axis);
    void showAxisContextMenu(int axis);
    void hideSelectedAxis();
    void showGrids();

    //! Convenience function enabling the grid for QwtScaleDraw::Left and Bottom Scales
    void showGrid();
    //! Convenience function enabling the grid for a user defined axis
    void showGrid(int axis);

    void showAxisDialog();
    void showScaleDialog();

    //! Add a spectrogram to the graph
    void plotSpectrogram(Matrix *m, CurveType type);
    //! Restores a spectrogram. Used when opening a project file.
    void restoreSpectrogram(ApplicationWindow *app, const QStringList &lst);

    bool antialiasing() { return d_antialiasing; };
    //! Enables/Disables antialiasing of plot items.
    void setAntialiasing(bool on = true, bool update = true);

    void deselect();
    void setHighlightedCurve(long curveKey);
    long highlightedCurveKey() const { return d_highlighted_curve_key; }
    void selectCurveByKey(long curveKey);
    void print(QPainter *, const QRect &rect);

public:
    //! \name Graph Undo/Redo support
    //@{
    GraphAxesSnapshot captureAxesSnapshot() const;
    void applyAxesSnapshot(const GraphAxesSnapshot &snap);
    void pushAxesUndo(const GraphAxesSnapshot &before, const QString &text, int mergeId = -1);
    bool isRestoringUndo() const { return d_restoring_undo; }
    void setRestoringUndo(bool on) { d_restoring_undo = on; }
    void clearForRestore();
    //@}

    //! \name Reference Lines & Shaded Regions
    //@{
    ReferenceItem *addReferenceLine(bool horizontal, double value,
                                    const QColor &color = QColor("#d62728"), int width = 1,
                                    Qt::PenStyle style = Qt::DashLine,
                                    const QString &label = QString(), int axis = -1);
    ReferenceItem *addShadedRegion(bool horizontal, double v1, double v2,
                                   const QColor &color = QColor("#1f77b4"), int opacity = 20,
                                   const QString &label = QString(), int axis = -1, int width = 0,
                                   Qt::PenStyle style = Qt::NoPen);
    void addReferenceItem(ReferenceItem *item);
    QList<ReferenceItem *> referenceItems() const { return d_reference_items; }
    int referenceItemCount() const { return d_reference_items.size(); }
    void removeReferenceItem(int index);
    void clearReferenceItems();
    //@}

    //! \name Linked Axes between Layers
    //@{
    struct AxisLink
    {
        QPointer<Graph> source;
        int sourceAxis = QwtPlot::xBottom;
        QString formula;
        bool operator==(const AxisLink &o) const
        {
            return source == o.source && sourceAxis == o.sourceAxis && formula == o.formula;
        }
    };
    //! The links of the four axes
    QVector<AxisLink> axisLinks() const;
    void setAxisLinks(const QVector<AxisLink> &links);
    //! The layers whose axes are linked to this one follow it
    void notifyScales();
    void linkAxis(int targetAxis, Graph *source, int sourceAxis = -1,
                  const QString &formula = QString());
    void unlinkAxis(int targetAxis);
    Graph *linkedSourceLayer(int axis) const;
    int linkedSourceAxis(int axis) const;
    QString linkedFormula(int axis) const;
    bool syncAxisFromSource(int targetAxis);
    //@}

    //! \name Color-Mapped Scatter & Bubble Mapping
    //@{
    bool setCurveColorMap(int curveIndex, const QString &colName,
                          const QString &palette = QStringLiteral("Viridis"),
                          bool showColorBar = true);
    bool setCurveSymbolSizeColumn(int curveIndex, const QString &colName, double minSize = 4.0,
                                  double maxSize = 20.0);
    QString curveColorColumn(int curveIndex) const;
    QString curveSizeColumn(int curveIndex) const;
    //@}

    //! \name Copy / Paste Graph & Curve Format (Origin-style)
    //@{
    enum FormatScope {
        FormatAxes = 1 << 0,
        FormatColors = 1 << 1,
        FormatFonts = 1 << 2,
        FormatCurves = 1 << 3,
        FormatAll = FormatAxes | FormatColors | FormatFonts | FormatCurves
    };
    void copyFormat(int curveIndex = -1);
    bool pasteFormat(int scope = FormatAll, int targetCurveIndex = -1);
    static bool hasCopiedFormat();
    static void clearCopiedFormat();
    //@}

    //! \name Axis Break (Origin-style piecewise axis scale)
    //@{
    struct AxisBreak
    {
        bool enabled = false;
        double start = 0.0;
        double end = 0.0;
        double pos = 0.5; //!< fraction along axis [0.15, 0.85]
    };
    void setAxisBreak(int axis, bool enabled, double breakStart, double breakEnd,
                      double posPercent = 50.0);
    void clearAxisBreak(int axis);
    bool hasAxisBreak(int axis) const;
    double axisBreakStart(int axis) const;
    double axisBreakEnd(int axis) const;
    double axisBreakPosition(int axis) const;
    //@}

    //! \name Curve Data Labels & Stacked Y-Offset (Waterfall) / Violin Helpers
    //@{
    bool setCurveDataLabels(int curveIndex, int source, const QString &labelCol = QString(),
                            int offsetX = 0, int offsetY = -8, int rotation = 0,
                            bool skipOverlap = true, bool halo = true);
    int curveDataLabelSource(int curveIndex) const;
    bool setCurveYOffset(int curveIndex, double dy);
    double curveYOffset(int curveIndex) const;
    void plotViolinDiagram(Table *w, const QStringList &names, bool withBox = true,
                           bool showJitter = false, int startRow = 0, int endRow = -1);
    void plotWaterfall(Table *w, const QStringList &names, double yOffset = 0.0,
                       bool autoOffset = true, bool opaqueFill = false, int startRow = 0,
                       int endRow = -1);
    //@}

    //! \name Interactive Point Masking, Batch Rebinding, and HTML Export
    //@{
    int maskPointsInCanvasRect(const QRect &rect, bool unmask = false, bool singleClosest = false,
                               int curveIndex = -1);
    //! Where the plot has the point of a row, whether it is excluded or not (columns as on the axes)
    static bool curveRowPosition(const DataCurve *dc, Column *xCol, Column *yCol, int row, double &x,
                                 double &y);
    int maskPointsInRect(double xMin, double xMax, double yMin, double yMax, bool unmask = false,
                         int curveIndex = -1);
    int unmaskAllPoints(int curveIndex = -1);
    Table *primaryDataTable() const;
    int rebindTable(Table *oldTable, Table *newTable, bool matchByName = true,
                    bool autoScale = true);
    bool exportHtml(const QString &fileName);
    //@}

    //! \name Double-Y, Polar, and Ternary Plots
    //@{
    void plotDoubleY(Table *w, const QStringList &names, int startRow = 0, int endRow = -1);
    void plotPolar(Table *w, const QStringList &names, bool degrees = true, int startRow = 0,
                   int endRow = -1);
    void plotTernary(Table *w, const QString &aCol, const QString &bCol, const QString &cCol,
                     int startRow = 0, int endRow = -1);
    bool isPolarPlot() const { return d_polar_grid != nullptr; }
    bool polarDegrees() const;
    void setPolarDegrees(bool degrees);
    bool isTernaryPlot() const { return d_ternary_grid != nullptr; }
    void restorePolarGrid(bool degrees, double rMax);
    void restoreTernaryGrid(const QString &labelA, const QString &labelB, const QString &labelC);
    void insertPolarCurve(Table *w, const QString &thetaCol, const QString &rCol, bool degrees,
                          const QPen &pen, QwtPlotCurve::CurveStyle style, const Symbol &sym,
                          int startRow = 0, int endRow = -1);
    void insertTernaryCurve(Table *w, const QString &aCol, const QString &bCol, const QString &cCol,
                            const QPen &pen, QwtPlotCurve::CurveStyle style, const Symbol &sym,
                            int startRow = 0, int endRow = -1);
    //@}
signals:
    void axisScaleChanged(Graph *source, int axis);

private slots:
    void handleScaleDivChanged();

signals:
    void selectedGraph(Graph *);
    void curveSelected(int curveIndex);
    void closedGraph();
    void curveRemoved(); //!< removeCurve() has deleted a curve
    void drawTextOff();
    void drawLineEnded(bool);
    void cursorInfo(const QString &);
    void showPlotDialog(int);
    void createTable(const QString &, const QString &, QList<Column *>);

    void viewImageDialog();
    void viewTextDialog();
    void viewLineDialog();
    void viewTitleDialog();
    void modifiedGraph();
    void hiddenPlot(QWidget *);

    void showLayerButtonContextMenu();
    void showContextMenu();
    void showCurveContextMenu(int curveKey, int point);
    void showMarkerPopupMenu();

    void showAxisDialog(int);
    void axisDblClicked(int);
    void xAxisTitleDblClicked();
    void yAxisTitleDblClicked();
    void rightAxisTitleDblClicked();
    void topAxisTitleDblClicked();

    void createIntensityTable(const QString &);
    void dataRangeChanged();
    void showFitResults(const QString &);

private:
    //! List storing pointers to the curves resulting after a fit session, in case the user wants to delete them later on.
    QList<QwtPlotCurve *> d_fit_curves;
    //! Render hint for plot items.
    bool d_antialiasing;
    bool autoScaleFonts;
    QSize hidden_size;
    QRectF d_place;
    bool d_scale_on_print, d_print_cropmarks;
    int selectedAxis;
    QStringList axesFormulas;
    //! Stores columns used for axes with text labels or time/date format info
    QStringList axesFormatInfo;
    QList<AxisType> axisType;
    MarkerType selectedMarkerType;
    QwtPlotMarker::LineStyle mrklStyle;

    //! Stores the step the user specified for the four scale. If step = 0.0, the step will be calculated automatically by the Qwt scale engine.
    QVector<double> d_user_step;
    //! Curve types
    QVector<int> c_type;
    //! Curves on plot keys
    QVector<int> c_keys;
    //! Arrows/lines on plot keys
    QVector<int> d_lines;
    //! Images on plot keys
    QVector<int> d_images;
    //! Stores the identifiers (keys) of the text objects on the plot
    QVector<int> d_texts;

    QPen mrkLinePen;
    QFont auxMrkFont, defaultMarkerFont;
    QColor auxMrkColor, auxMrkBkgColor;
    QPoint auxMrkStart, auxMrkEnd;
    Qt::PenStyle auxMrkStyle;
    QString auxMrkFileName, auxMrkText;

    int n_curves;
    int widthLine, defaultMarkerFrame;
    QColor defaultTextMarkerColor, defaultTextMarkerBackground;
    int auxMrkAngle = 0, auxMrkBkg = 0, auxMrkWidth = 1;
    int auxArrowHeadLength, auxArrowHeadAngle;
    long selectedMarker, legendMarkerID;
    bool startArrowOn, endArrowOn, drawTextOn, drawLineOn, drawArrowOn;

    bool auxFilledArrowHead, ignoreResize;
    bool drawAxesBackbone, m_autoscale;
    QPointer<Graph> d_inset_of;
    QPointer<InsetFrame> d_inset_frame; //!< belongs to the plot of d_inset_of

    QColor defaultArrowColor;
    int defaultArrowLineWidth, defaultArrowHeadLength, defaultArrowHeadAngle;
    bool defaultArrowHeadFill;
    Qt::PenStyle defaultArrowLineStyle;

    //! The markers selected for move/resize operations or NULL if none are selected.
    QPointer<SelectionMoveResizer> d_markers_selector;
    //! The current curve selection, or NULL if none is active.
    QPointer<RangeSelectorTool> d_range_selector;
    //! The currently active tool, or NULL for default (pointer).
    PlotToolInterface *d_active_tool;
    //! Key of the curve highlighted on the canvas (-1: none) and its overlay item.
    long d_highlighted_curve_key = -1;
    QwtPlotItem *d_highlight_item = nullptr;
    bool d_restoring_undo = false;
    QList<ReferenceItem *> d_reference_items;
    AxisLink d_axis_links[QwtPlot::axisCnt];
    AxisBreak d_axis_breaks[QwtPlot::axisCnt];
    //! The engine of an axis from `lo` to `hi`, with the break of the axis `breakOf` when it is inside
    QwtScaleEngine *newScaleEngine(int axis, double lo, double hi, bool log, int breakOf = -1);
    //! The columns of the boxes by their places on the axis
    QMap<int, QString> boxLabels(Table *table);
    //! Automatic scales; polar and ternary plots and colour bars have scales of their own
    void autoScaleAxes();
    void fitPolarScale();
    PolarGridItem *d_polar_grid = nullptr;
    TernaryGridItem *d_ternary_grid = nullptr;
};
#endif // GRAPH_H
