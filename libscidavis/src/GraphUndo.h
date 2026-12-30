/***************************************************************************
    File                 : GraphUndo.h
    Project              : SciDAVis
    Description          : Undo/Redo commands for 2D Graph layers
 ***************************************************************************/
#ifndef GRAPHUNDO_H
#define GRAPHUNDO_H

#include "Graph.h"

#include <QElapsedTimer>
#include <QPointer>
#include <QString>
#include <QUndoCommand>
#include <QVector>
#include <qwt_plot.h>

class QUndoStack;

struct GraphAxesSnapshot
{
    struct AxisState
    {
        double lower = 0.0;
        double upper = 1.0;
        double userStep = 0.0;
        bool logScale = false;
        bool inverted = false;
        bool autoScale = false;
    };
    AxisState axes[QwtPlot::axisCnt];

    //! The same place on an axis: compared with the length of the axis, not with 1 (data may be 1e-15)
    static bool samePlace(double a, double b, double axisLength);

    bool operator==(const GraphAxesSnapshot &o) const;
    bool operator!=(const GraphAxesSnapshot &o) const { return !(*this == o); }
};

//! Coalescing undo command for interactive axis zoom / pan / autoscale changes.
class GraphAxesCommand : public QUndoCommand
{
public:
    enum { ZoomMergeId = 0x47415801, PanMergeId = 0x47415802 };

    GraphAxesCommand(Graph *graph, const GraphAxesSnapshot &before, const GraphAxesSnapshot &after,
                     const QString &text, int mergeId = -1);

    void undo() override;
    void redo() override;
    int id() const override { return d_merge_id; }
    bool mergeWith(const QUndoCommand *other) override;

private:
    QPointer<Graph> d_graph;
    GraphAxesSnapshot d_before;
    GraphAxesSnapshot d_after;
    int d_merge_id = -1;
    bool d_first = true;
    QElapsedTimer d_timer;
};

//! Snapshot-based undo command for structural and visual Graph edits.
class GraphStateCommand : public QUndoCommand
{
public:
    using AxisLinks = QVector<Graph::AxisLink>;

    GraphStateCommand(Graph *graph, const QString &before, const QString &after,
                      const QString &text, int mergeId = -1);
    //! The links to the axes of other layers are not a part of the text of one layer
    void setAxisLinks(const AxisLinks &before, const AxisLinks &after);

    void undo() override;
    void redo() override;
    int id() const override { return d_merge_id; }
    bool mergeWith(const QUndoCommand *other) override;

private:
    void apply(const QString &state, const AxisLinks &links);

    QPointer<Graph> d_graph;
    QString d_before;
    QString d_after;
    AxisLinks d_links_before;
    AxisLinks d_links_after;
    int d_merge_id = -1;
    bool d_first = true;
    QElapsedTimer d_timer;
};

//! RAII helper: captures Graph state before a user action and pushes an Undo command on commit.
class GraphUndoScope
{
public:
    GraphUndoScope(Graph *graph, const QString &text, int mergeId = -1);
    ~GraphUndoScope();

    void cancel() { d_active = false; }

private:
    QPointer<Graph> d_graph;
    QString d_before;
    GraphStateCommand::AxisLinks d_links_before;
    QString d_text;
    int d_merge_id = -1;
    bool d_active = false;
};

#endif // GRAPHUNDO_H
