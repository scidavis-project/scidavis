/***************************************************************************
    File                 : PgfplotsExport.h
    Description          : Export of a 2D layer to a standalone pgfplots document
 ***************************************************************************/
#ifndef PGFPLOTSEXPORT_H
#define PGFPLOTSEXPORT_H

#include <QString>

class Graph;
class MultiLayer;
class QWidget;

namespace PgfplotsExport {
//! Write <name>.tex (\documentclass{standalone}, one axis, curves read with
//! \pgfplotstableread) and <name>_<n>.dat (x y tables) for the layer.
bool write(Graph *g, const QString &texPath, QString *err = nullptr);
//! Write a MultiLayer (1 layer -> standalone axis; >1 layers -> groupplots grid).
bool writeMultiLayer(MultiLayer *ml, const QString &texPath, QString *err = nullptr);
//! File dialog + write.
void exportDialog(Graph *g, QWidget *parent);
void exportDialog(MultiLayer *ml, QWidget *parent);
}

#endif
