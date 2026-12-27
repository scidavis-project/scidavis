/***************************************************************************
 *  This program is free software; you can redistribute it and/or modify  *
 *  it under the terms of the GNU General Public License as published by  *
 *  the Free Software Foundation; either version 2 of the License, or     *
 *  (at your option) any later version.                                   *
 ***************************************************************************/
#ifndef OUTPUTPANEL_H
#define OUTPUTPANEL_H

#include <QWidget>

class CodeEdit;
class QLabel;
class QPlainTextEdit;
class QToolButton;

//! What a Python note (x.py) prints, under its code: the code itself is not changed by a run.
//! Hidden until there is something to show; a click on a line of an error goes to the line of the code.
class OutputPanel : public QWidget
{
    Q_OBJECT
public:
    OutputPanel(CodeEdit *editor, QWidget *parent = nullptr);
    QString text() const;

public Q_SLOTS:
    void clear();
    //! \a firstLine: the line of the note (from 0) where the code of this run began
    void append(const QString &text, bool error, int firstLine);
    void save();

protected:
    bool eventFilter(QObject *o, QEvent *e) override;
    void changeEvent(QEvent *e) override;

private:
    void retranslate();
    //! The line of the note (from 0) that this line of the output is about, or -1
    int codeLine(const QString &line, int firstLine) const;
    CodeEdit *d_editor;
    QPlainTextEdit *d_text;
    QLabel *d_title;
    QToolButton *d_clear, *d_save, *d_close;
};

#endif
