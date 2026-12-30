/***************************************************************************
    File                 : BatchPlotDialog.h
    Project              : SciDAVis
    Description          : Dialog to clone a styled Graph / MultiLayer onto
                           one or more target Tables (Batch Plotting).
 ***************************************************************************/
#ifndef BATCH_PLOT_DIALOG_H
#define BATCH_PLOT_DIALOG_H

#include <QDialog>
#include <QList>

class QCheckBox;
class QComboBox;
class QLineEdit;
class QListWidget;
class MultiLayer;
class Table;

//! Origin-style "Clone Graph with New Data / Batch Plotting" dialog.
class BatchPlotDialog : public QDialog
{
    Q_OBJECT
public:
    BatchPlotDialog(MultiLayer *source, const QList<Table *> &tables, Table *sourceTable,
                    QWidget *parent = nullptr);

    QList<Table *> selectedTables() const;
    bool matchByName() const;
    bool autoScaleAxes() const;
    bool combineIntoSingleGraph() const;

private slots:
    void filterTables(const QString &text);
    void selectAllVisible();
    void selectNoneVisible();

private:
    QList<Table *> d_tables;
    QLineEdit *d_filter_edit;
    QListWidget *d_table_list;
    QComboBox *d_match_combo;
    QCheckBox *d_autoscale_check;
    QCheckBox *d_combine_check;
};

#endif // BATCH_PLOT_DIALOG_H
