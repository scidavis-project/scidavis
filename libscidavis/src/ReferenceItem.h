/***************************************************************************
    File                 : ReferenceItem.h
    Project              : SciDAVis
    Description          : Reference lines, shaded regions, and dialogs for
                           reference items and linked layer axes
 ***************************************************************************/
#ifndef REFERENCEITEM_H
#define REFERENCEITEM_H

#include <QColor>
#include <QDialog>
#include <QPointer>
#include <QString>
#include <qwt_plot.h>
#include <qwt_plot_item.h>

class ColorButton;
class Graph;
class MultiLayer;
class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QSpinBox;

//! Horizontal/vertical reference line or shaded coordinate band attached to a Graph.
class ReferenceItem : public QwtPlotItem
{
public:
    enum Kind { HorizontalLine = 0, VerticalLine = 1, HorizontalBand = 2, VerticalBand = 3 };
    enum { Rtti_ReferenceItem = QwtPlotItem::Rtti_PlotUserItem + 43 };

    ReferenceItem(Kind kind, double pos, double pos2 = 0.0,
                  const QColor &color = QColor("#d62728"), int width = 1,
                  Qt::PenStyle penStyle = Qt::DashLine, int opacity = 20,
                  const QString &label = QString(), int axis = -1);

    int rtti() const override { return Rtti_ReferenceItem; }
    void draw(QPainter *painter, const QwtScaleMap &xMap, const QwtScaleMap &yMap,
              const QRectF &canvasRect) const override;

    Kind kind() const { return d_kind; }
    void setKind(Kind k);

    bool isHorizontal() const { return d_kind == HorizontalLine || d_kind == HorizontalBand; }
    bool isBand() const { return d_kind == HorizontalBand || d_kind == VerticalBand; }

    double pos() const { return d_pos; }
    void setPos(double v) { d_pos = v; }

    double pos2() const { return d_pos2; }
    void setPos2(double v) { d_pos2 = v; }

    QColor color() const { return d_color; }
    void setColor(const QColor &c) { d_color = c; }

    int lineWidth() const { return d_width; }
    void setLineWidth(int w) { d_width = qMax(0, w); }

    Qt::PenStyle penStyle() const { return d_pen_style; }
    void setPenStyle(Qt::PenStyle s) { d_pen_style = s; }

    int opacity() const { return d_opacity; }
    void setOpacity(int pct) { d_opacity = qBound(0, pct, 100); }

    QString label() const { return d_label; }
    void setLabel(const QString &s) { d_label = s; }

    int referenceAxis() const { return d_axis; }
    void setReferenceAxis(int axis);

    QString summaryText() const;
    QString saveToString() const;
    static ReferenceItem *fromString(const QString &line);

private:
    Kind d_kind;
    double d_pos;
    double d_pos2;
    QColor d_color;
    int d_width;
    Qt::PenStyle d_pen_style;
    int d_opacity;
    QString d_label;
    int d_axis;
};

//! Dialog to manage reference lines and shaded regions on a Graph layer.
class ReferenceDialog : public QDialog
{
    Q_OBJECT
public:
    explicit ReferenceDialog(Graph *graph, QWidget *parent = nullptr);

private slots:
    void populateList(int selectRow = -1);
    void onSelectionChanged(int row);
    void onKindChanged(int idx);
    void addItem();
    void updateItem();
    void removeItem();
    void fillCurveMean();
    void fillCurveMeanSd();

private:
    void updateFieldVisibility();
    void loadFromItem(const ReferenceItem *item);
    bool readFields(ReferenceItem::Kind &kind, int &axis, double &pos, double &pos2,
                    QColor &color, int &width, Qt::PenStyle &style, int &opacity,
                    QString &label) const;

    QPointer<Graph> d_graph;
    QListWidget *d_list = nullptr;
    QComboBox *d_kind = nullptr;
    QComboBox *d_axis = nullptr;
    QLineEdit *d_pos = nullptr;
    QLineEdit *d_pos2 = nullptr;
    QLabel *d_pos_label = nullptr;
    QLabel *d_pos2_label = nullptr;
    ColorButton *d_color = nullptr;
    QSpinBox *d_width = nullptr;
    QComboBox *d_style = nullptr;
    QSpinBox *d_opacity = nullptr;
    QLabel *d_opacity_label = nullptr;
    QLineEdit *d_label = nullptr;
    QPushButton *d_btn_update = nullptr;
    QPushButton *d_btn_remove = nullptr;
};

//! Dialog to link X and/or Y axes of the active layer to another layer in the same MultiLayer.
class LinkAxesDialog : public QDialog
{
    Q_OBJECT
public:
    explicit LinkAxesDialog(MultiLayer *ml, Graph *target, QWidget *parent = nullptr);

private slots:
    bool applyLinks(); //!< false: a formula has a mistake, and the user knows it
    void updateControls();

private:
    QPointer<MultiLayer> d_ml;
    QPointer<Graph> d_target;
    QComboBox *d_source = nullptr;
    QCheckBox *d_link_x = nullptr;
    QComboBox *d_x_mode = nullptr;
    QLineEdit *d_x_formula = nullptr;
    QCheckBox *d_link_y = nullptr;
    QComboBox *d_y_mode = nullptr;
    QLineEdit *d_y_formula = nullptr;
};

#endif // REFERENCEITEM_H
