/***************************************************************************
    File                 : GraphUndo.cpp
    Project              : SciDAVis
    Description          : Undo/Redo commands for 2D Graph layers
 ***************************************************************************/
#include "GraphUndo.h"
#include "ApplicationWindow.h"
#include "Graph.h"

#include <QUndoStack>
#include <cmath>
#include <limits>

static ApplicationWindow *findAppForGraph(Graph *g)
{
    for (QWidget *p = g; p; p = p->parentWidget()) {
        if (auto *app = qobject_cast<ApplicationWindow *>(p))
            return app;
    }
    return nullptr;
}

bool GraphAxesSnapshot::samePlace(double a, double b, double axisLength)
{
    const double rounding = 4.0 * std::numeric_limits<double>::epsilon()
            * qMax(std::abs(a), std::abs(b));
    return std::abs(a - b) <= qMax(1e-9 * std::abs(axisLength), rounding);
}

bool GraphAxesSnapshot::operator==(const GraphAxesSnapshot &o) const
{
    for (int i = 0; i < QwtPlot::axisCnt; ++i) {
        const auto &a = axes[i];
        const auto &b = o.axes[i];
        if (a.logScale != b.logScale || a.inverted != b.inverted || a.autoScale != b.autoScale)
            return false;
        const double length = qMin(std::abs(a.upper - a.lower), std::abs(b.upper - b.lower));
        if (!samePlace(a.lower, b.lower, length) || !samePlace(a.upper, b.upper, length)
            || !samePlace(a.userStep, b.userStep, qMin(a.userStep, b.userStep)))
            return false;
    }
    return true;
}

GraphAxesCommand::GraphAxesCommand(Graph *graph, const GraphAxesSnapshot &before,
                                   const GraphAxesSnapshot &after, const QString &text,
                                   int mergeId)
    : QUndoCommand(text),
      d_graph(graph),
      d_before(before),
      d_after(after),
      d_merge_id(mergeId)
{
    d_timer.start();
}

void GraphAxesCommand::undo()
{
    if (!d_graph)
        return;
    d_graph->applyAxesSnapshot(d_before);
}

void GraphAxesCommand::redo()
{
    if (d_first) {
        d_first = false;
        return;
    }
    if (!d_graph)
        return;
    d_graph->applyAxesSnapshot(d_after);
}

bool GraphAxesCommand::mergeWith(const QUndoCommand *other)
{
    if (d_merge_id < 0 || other->id() != d_merge_id)
        return false;
    const auto *o = static_cast<const GraphAxesCommand *>(other);
    if (o->d_graph != d_graph)
        return false;
    if (d_timer.elapsed() > 800)
        return false;
    d_after = o->d_after;
    d_timer.restart();
    return true;
}

GraphStateCommand::GraphStateCommand(Graph *graph, const QString &before, const QString &after,
                                     const QString &text, int mergeId)
    : QUndoCommand(text),
      d_graph(graph),
      d_before(before),
      d_after(after),
      d_merge_id(mergeId)
{
    d_timer.start();
}

void GraphStateCommand::setAxisLinks(const AxisLinks &before, const AxisLinks &after)
{
    d_links_before = before;
    d_links_after = after;
}

void GraphStateCommand::apply(const QString &state, const AxisLinks &links)
{
    if (!d_graph)
        return;
    if (!links.isEmpty())
        d_graph->setAxisLinks(links);
    if (ApplicationWindow *app = findAppForGraph(d_graph))
        app->restoreGraphState(d_graph, state);
}

void GraphStateCommand::undo()
{
    apply(d_before, d_links_before);
}

void GraphStateCommand::redo()
{
    if (d_first) {
        d_first = false;
        return;
    }
    apply(d_after, d_links_after);
}

bool GraphStateCommand::mergeWith(const QUndoCommand *other)
{
    if (d_merge_id < 0 || other->id() != d_merge_id)
        return false;
    const auto *o = static_cast<const GraphStateCommand *>(other);
    if (o->d_graph != d_graph)
        return false;
    if (d_timer.elapsed() > 1000)
        return false;
    d_after = o->d_after;
    d_links_after = o->d_links_after;
    d_timer.restart();
    return true;
}

GraphUndoScope::GraphUndoScope(Graph *graph, const QString &text, int mergeId)
    : d_graph(graph), d_text(text), d_merge_id(mergeId)
{
    if (d_graph && !d_graph->isRestoringUndo()) {
        if (ApplicationWindow *app = findAppForGraph(d_graph)) {
            if (app->undoStack()) {
                d_before = d_graph->saveToString(false);
                d_links_before = d_graph->axisLinks();
                d_active = true;
            }
        }
    }
}

GraphUndoScope::~GraphUndoScope()
{
    if (!d_active || !d_graph || d_graph->isRestoringUndo())
        return;
    const QString after = d_graph->saveToString(false);
    const GraphStateCommand::AxisLinks links = d_graph->axisLinks();
    if (after == d_before && links == d_links_before)
        return;
    if (ApplicationWindow *app = findAppForGraph(d_graph)) {
        if (QUndoStack *stack = app->undoStack()) {
            auto *command = new GraphStateCommand(d_graph, d_before, after, d_text, d_merge_id);
            command->setAxisLinks(d_links_before, links);
            stack->push(command);
        }
    }
}
