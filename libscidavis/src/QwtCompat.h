/***************************************************************************
    File                 : QwtCompat.h
    Description          : includes and small helpers shared by all code that talks to Qwt 6.3
 ***************************************************************************/
#ifndef QWTCOMPAT_H
#define QWTCOMPAT_H

#include <qwt_global.h>
#include <qwt_math.h>
#include <qwt_text.h>
#include <qwt_interval.h>
#include <qwt_scale_div.h>
#include <qwt_scale_map.h>
#include <qwt_scale_draw.h>
#include <qwt_scale_engine.h>
#include <qwt_scale_widget.h>
#include <qwt_symbol.h>
#include <qwt_painter.h>
#include <qwt_plot.h>
#include <qwt_plot_item.h>
#include <qwt_plot_curve.h>
#include <qwt_plot_canvas.h>
#include <qwt_plot_layout.h>
#include <qwt_plot_marker.h>
#include <qwt_plot_renderer.h>
#include <qwt_series_data.h>
#include <qwt_color_map.h>
#include <QSharedPointer>
#include <QPointF>
#include <QRectF>
#include <QVector>

//! A copyable value wrapper around QwtLinearColorMap (which is not copyable in Qwt 6).
//! Copies are deep and independent; clone() gives Qwt an object it may own.
class LinearColorMap
{
public:
    LinearColorMap() : d(new QwtLinearColorMap()) {}
    LinearColorMap(const QColor &c1, const QColor &c2, QwtColorMap::Format f = QwtColorMap::RGB)
        : d(new QwtLinearColorMap(c1, c2, f))
    {
    }
    LinearColorMap(const LinearColorMap &o) : d(o.clone()) {}
    LinearColorMap &operator=(const LinearColorMap &o)
    {
        if (this != &o)
            d.reset(o.clone());
        return *this;
    }

    QColor color1() const { return d->color1(); }
    QColor color2() const { return d->color2(); }
    QwtLinearColorMap::Mode mode() const { return d->mode(); }
    void setMode(QwtLinearColorMap::Mode m) { d->setMode(m); }
    void addColorStop(double value, const QColor &c) { d->addColorStop(value, c); }
    QVector<double> colorStops() const { return d->colorStops(); }
    QRgb rgb(const QwtInterval &i, double v) const { return d->rgb(i, v); }

    //! A new, independent QwtLinearColorMap (the caller, or Qwt, owns it).
    QwtLinearColorMap *clone() const
    {
        QwtLinearColorMap *m = new QwtLinearColorMap(d->color1(), d->color2(), d->format());
        m->setMode(d->mode());
        const QVector<double> stops = d->colorStops();
        for (int i = 1; i < stops.size() - 1; ++i)
            m->addColorStop(stops[i], QColor(d->rgb(QwtInterval(0, 1), stops[i])));
        return m;
    }

private:
    QSharedPointer<QwtLinearColorMap> d;
};

#endif
