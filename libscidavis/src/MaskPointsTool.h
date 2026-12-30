/***************************************************************************
    File                 : MaskPointsTool.h
    Project              : SciDAVis
    Description          : Interactive brush/rectangle tool for masking and
                           unmasking curve points directly on a Graph.
 ***************************************************************************/
#ifndef MASK_POINTS_TOOL_H
#define MASK_POINTS_TOOL_H

#include "PlotToolInterface.h"
#include "QwtCompat.h"
#include <qwt_plot_item.h>
#include <qwt_plot_picker.h>

class ApplicationWindow;
class QKeyEvent;

//! Lightweight overlay rendering currently masked points on the graph while MaskPointsTool is active.
class MaskedPointsOverlay : public QwtPlotItem
{
public:
    explicit MaskedPointsOverlay(Graph *graph);
    void draw(QPainter *painter, const QwtScaleMap &xMap, const QwtScaleMap &yMap,
              const QRectF &canvasRect) const override;

private:
    Graph *d_graph;
};

//! Plot tool: drag a rectangle to mask curve points (Shift+drag to unmask, Esc to exit).
class MaskPointsTool : public QwtPlotPicker, public PlotToolInterface
{
    Q_OBJECT
public:
    MaskPointsTool(Graph *graph, ApplicationWindow *app, const QObject *status_target = nullptr,
                   const char *status_slot = "");
    ~MaskPointsTool() override;

    RTTI rtti() const override { return MaskPoints; }
    bool eventFilter(QObject *obj, QEvent *event) override;

signals:
    void statusText(const QString &);

protected:
    bool end(bool ok) override;
    bool mouseMatch(const MousePattern &pattern, const QMouseEvent *event) const override;

private:
    void updatePenForModifiers(Qt::KeyboardModifiers mods);

    ApplicationWindow *d_app;
    MaskedPointsOverlay *d_overlay;
    bool d_shift_held = false;
};

#endif // MASK_POINTS_TOOL_H
