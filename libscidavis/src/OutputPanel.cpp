/***************************************************************************
 *  This program is free software; you can redistribute it and/or modify  *
 *  it under the terms of the GNU General Public License as published by  *
 *  the Free Software Foundation; either version 2 of the License, or     *
 *  (at your option) any later version.                                   *
 ***************************************************************************/
#include "OutputPanel.h"
#include "CodeEdit.h"

#include <QEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPlainTextEdit>
#include <QRegularExpression>
#include <QScrollBar>
#include <QTextBlock>
#include <QToolButton>
#include <QVBoxLayout>

static const int maxLines = 20000; // the oldest ones go: an endless print() must not eat the memory

OutputPanel::OutputPanel(CodeEdit *editor, QWidget *parent) : QWidget(parent), d_editor(editor)
{
    setObjectName("outputPanel");
    d_title = new QLabel(this);
    auto button = [this](const char *name) {
        auto *b = new QToolButton(this);
        b->setObjectName(name);
        b->setAutoRaise(true);
        b->setFocusPolicy(Qt::NoFocus);
        return b;
    };
    d_clear = button("outputClear");
    d_save = button("outputSave");
    d_close = button("outputClose");
    d_close->setText(QString::fromUtf8("✕"));
    auto *top = new QHBoxLayout();
    top->setContentsMargins(6, 1, 2, 1);
    top->addWidget(d_title, 1);
    for (QToolButton *b : { d_clear, d_save, d_close })
        top->addWidget(b);

    d_text = new QPlainTextEdit(this);
    d_text->setObjectName("noteOutput");
    d_text->setReadOnly(true);
    d_text->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
    d_text->setUndoRedoEnabled(false);
    d_text->setMaximumBlockCount(maxLines);
    d_text->setLineWrapMode(QPlainTextEdit::NoWrap);
    d_text->viewport()->setMouseTracking(true);
    d_text->viewport()->installEventFilter(this);

    auto *l = new QVBoxLayout(this);
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(0);
    l->addLayout(top);
    l->addWidget(d_text);

    connect(d_clear, &QToolButton::clicked, this, &OutputPanel::clear);
    connect(d_save, &QToolButton::clicked, this, &OutputPanel::save);
    connect(d_close, &QToolButton::clicked, this, [this]() {
        hide();
        d_editor->setFocus();
    });
    retranslate();
    hide();
}

void OutputPanel::retranslate()
{
    d_title->setText(tr("Output"));
    d_clear->setText(tr("Clear"));
    d_save->setText(tr("Save..."));
    d_save->setToolTip(tr("Save the output as a text file"));
    d_close->setToolTip(tr("Close; the next output opens it again"));
}

void OutputPanel::changeEvent(QEvent *e)
{
    QWidget::changeEvent(e);
    if (e->type() == QEvent::LanguageChange)
        retranslate();
}

QString OutputPanel::text() const
{
    return d_text->toPlainText();
}

void OutputPanel::clear()
{
    d_text->clear();
    d_text->setCurrentCharFormat(QTextCharFormat());
}

int OutputPanel::codeLine(const QString &line, int firstLine) const
{
    // the built-in Python: "at <x.py>:3", or "at <x.py:5>:3" for a part that began at line 5
    const QRegularExpression own("<" + QRegularExpression::escape(d_editor->objectName())
                                 + "(?::(\\d+))?>:(\\d+)");
    QRegularExpressionMatch m = own.match(line);
    if (m.hasMatch())
        return qMax(1, m.captured(1).toInt()) + m.captured(2).toInt() - 2;
    // the kernel of the console: "Cell In[7], line 3"
    static const QRegularExpression cell("Cell In\\s*\\[\\d+\\], line (\\d+)");
    m = cell.match(line);
    return m.hasMatch() ? firstLine + m.captured(1).toInt() - 1 : -1;
}

void OutputPanel::append(const QString &text, bool error, int firstLine)
{
    if (text.isEmpty())
        return;
    d_text->setFont(CodeEdit::editorFont());
    QScrollBar *bar = d_text->verticalScrollBar();

    QTextCursor c(d_text->document());
    c.movePosition(QTextCursor::End);
    c.beginEditBlock();
    if (error && !c.atBlockStart()) // print(..., end='') before the error
        c.insertText("\n", QTextCharFormat());
    const QStringList lines = text.split('\n');
    for (int i = 0; i < lines.size(); ++i) {
        QTextCharFormat f;
        if (error)
            f.setForeground(QColor(0xd0, 0x40, 0x40)); // seen on the light and on the dark theme
        if (codeLine(lines[i], firstLine) >= 0)
            f.setFontUnderline(true);
        c.insertText(lines[i], f);
        c.block().setUserState(firstLine);
        if (i < lines.size() - 1)
            c.insertText("\n", QTextCharFormat());
    }
    c.endEditBlock();
    if (isHidden())
        show();
    bar->setValue(bar->maximum());
}

void OutputPanel::save()
{
    QString fn = QFileDialog::getSaveFileName(this, tr("Save the output as a text file"), QString(),
                                              tr("Text") + " (*.txt)");
    if (fn.isEmpty())
        return;
    if (!QFileInfo(fn).fileName().contains("."))
        fn += ".txt";
    const QByteArray data = text().toUtf8();
    QFile f(fn);
    if (!f.open(QIODevice::WriteOnly) || f.write(data) != data.size() || !f.flush())
        QMessageBox::critical(this, tr("File Save Error"), tr("Could not write to file: %1").arg(fn));
}

bool OutputPanel::eventFilter(QObject *o, QEvent *e)
{
    if (o == d_text->viewport() && (e->type() == QEvent::MouseMove || e->type() == QEvent::MouseButtonRelease)) {
        auto *me = static_cast<QMouseEvent *>(e);
        const QTextBlock b = d_text->cursorForPosition(me->pos()).block();
        const int line = codeLine(b.text(), qMax(0, b.userState()));
        if (e->type() == QEvent::MouseMove)
            d_text->viewport()->setCursor(line >= 0 ? Qt::PointingHandCursor : Qt::IBeamCursor);
        else if (line >= 0 && line < d_editor->lines() && me->button() == Qt::LeftButton
                 && !d_text->textCursor().hasSelection()) { // not at the end of selecting a text
            d_editor->setCursorPosition(line, 0);
            d_editor->ensureLineVisible(line);
            d_editor->setFocus();
        }
    }
    return QWidget::eventFilter(o, e);
}
