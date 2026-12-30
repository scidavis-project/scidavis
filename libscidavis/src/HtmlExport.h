/***************************************************************************
    File                 : HtmlExport.h
    Project              : SciDAVis
    Description          : Export of a 2D Graph or MultiLayer to a standalone,
                           offline interactive HTML5 document (SVG + JS).
 ***************************************************************************/
#ifndef HTMLEXPORT_H
#define HTMLEXPORT_H

#include <QString>

class Graph;
class MultiLayer;
class QWidget;

namespace HtmlExport {
//! Write a standalone interactive HTML file for a single Graph layer.
bool write(Graph *g, const QString &htmlPath, QString *err = nullptr);
//! Write a standalone interactive HTML file for all layers of a MultiLayer.
bool writeMultiLayer(MultiLayer *ml, const QString &htmlPath, QString *err = nullptr);
//! File dialog + export for a MultiLayer (or active Graph).
void exportDialog(MultiLayer *ml, QWidget *parent);
}

#endif // HTMLEXPORT_H
