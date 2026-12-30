/***************************************************************************
    File                 : MergeGraphsDialog.h
    Project              : SciDAVis
    Description          : 1-click dialog to merge multiple 2D Graph windows
                           into a single aligned multi-panel MultiLayer grid.
 ***************************************************************************/
#ifndef MERGE_GRAPHS_DIALOG_H
#define MERGE_GRAPHS_DIALOG_H

#include <QDialog>
#include <QList>

class MultiLayer;
class QCheckBox;
class QListWidget;
class QSpinBox;

//! Dialog for merging selected 2D Graph windows into an R x C multi-panel figure.
class MergeGraphsDialog : public QDialog
{
    Q_OBJECT
public:
    MergeGraphsDialog(const QList<MultiLayer *> &graphs, MultiLayer *activeGraph,
                      QWidget *parent = nullptr);

    QList<MultiLayer *> selectedGraphs() const;
    int rows() const;
    int cols() const;
    bool shareX() const;
    bool shareY() const;
    bool addPanelLabels() const;
    int gap() const;

private slots:
    void moveUp();
    void moveDown();
    void selectAll();
    void selectNone();
    void updateAutoGrid();

private:
    QList<MultiLayer *> d_graphs;
    QListWidget *d_list;
    QSpinBox *d_rows;
    QSpinBox *d_cols;
    QSpinBox *d_gap;
    QCheckBox *d_share_x;
    QCheckBox *d_share_y;
    QCheckBox *d_panel_labels;
    bool d_user_edited_grid = false;
};

#endif // MERGE_GRAPHS_DIALOG_H
