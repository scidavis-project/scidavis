/***************************************************************************
    File                 : Inset.h
    Description          : A small layer that shows a part of another layer enlarged
 ***************************************************************************/
#ifndef INSET_H
#define INSET_H

#include "PlotToolInterface.h"
#include "QwtCompat.h"

#include <QObject>
#include <qwt_plot_item.h>
#include <qwt_plot_picker.h>

//! The frame on the large layer around what the inset shows; it follows the axes of the inset.
class InsetFrame : public QObject, public QwtPlotItem
{
    Q_OBJECT
public:
    explicit InsetFrame(Graph *inset);
    void draw(QPainter *painter, const QwtScaleMap &xMap, const QwtScaleMap &yMap,
              const QRectF &canvasRect) const override;

private slots:
    void follow();

private:
    Graph *d_inset; //!< it deletes this frame before itself
};

//! The mouse draws the part to be enlarged.
class InsetTool : public QwtPlotPicker, public PlotToolInterface
{
    Q_OBJECT
public:
    explicit InsetTool(Graph *graph);
    ~InsetTool() override;
    RTTI rtti() const override { return Inset; }

signals:
    //! In the units of the axes; it passes on QwtPlotPicker::selected(), whose address in the library of
    //! Qwt is not the one that connect() finds here (MinGW)
    void framed(const QRectF &region);

protected:
    //! A click, or a line, is not a part of the graph
    bool accept(QPolygon &selection) const override;
};

#endif
