#ifndef ERRORBOX_H
#define ERRORBOX_H

#include <QApplication>
#include <QDebug>
#include <QMessageBox>

//! Error of a calculation (fit, matrix inversion...): a message box for the user, but while a script
//! runs in batch mode (-x) the text goes to stderr: a modal box would hang the script, with nobody
//! to press OK.
inline void showCalcError(QWidget *parent, const QString &title, const QString &text)
{
    if (qApp->property("scidavisBatch").toBool()) {
        qWarning().noquote() << title + ": " + text;
        return;
    }
    QMessageBox::critical(parent, title, text);
}

#endif
