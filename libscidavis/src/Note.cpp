/***************************************************************************
    File                 : Note.cpp
    Project              : SciDAVis
    --------------------------------------------------------------------
    Copyright            : (C) 2006 by Ion Vasilief,
                           Tilman Benkert,
                                          Knut Franke
    Email (use @ for *)  : ion_vasilief*yahoo.fr, thzs*gmx.net,
                           knut.franke*gmx.de
    Description          : Notes window class

 ***************************************************************************/

/***************************************************************************
 *                                                                         *
 *  This program is free software; you can redistribute it and/or modify   *
 *  it under the terms of the GNU General Public License as published by   *
 *  the Free Software Foundation; either version 2 of the License, or      *
 *  (at your option) any later version.                                    *
 *                                                                         *
 *  This program is distributed in the hope that it will be useful,        *
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of         *
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the          *
 *  GNU General Public License for more details.                           *
 *                                                                         *
 *   You should have received a copy of the GNU General Public License     *
 *   along with this program; if not, write to the Free Software           *
 *   Foundation, Inc., 51 Franklin Street, Fifth Floor,                    *
 *   Boston, MA  02110-1301  USA                                           *
 *                                                                         *
 ***************************************************************************/
#include "ApplicationWindow.h"
#include "Note.h"
#include "CodeEdit.h"
#include "FindBar.h"
#include "OutputPanel.h"

#include <QDateTime>
#include <QLayout>
#include <QApplication>
#include <QPrinter>
#include <QPainter>
#include <QPaintDevice>
#include <QVBoxLayout>
#include <QSplitter>
#include <QToolBar>
#include <QToolButton>
#include <QActionGroup>
#include <QMenu>
#include <QKeyEvent>
#include "SvgIcon.h"
#include <QStyle>
#include <QPrintDialog>

Note::Note(ScriptingEnv *env, const QString &label, QWidget *parent, const char *name,
           Qt::WindowFlags f)
    : MyWidget(label, parent, name, f)
{
    init(env);
}

void Note::init(ScriptingEnv *env)
{
    autoExec = false;
    QDateTime dt = QDateTime::currentDateTime();
    setBirthDate(ApplicationWindow::localizedDateTime(dt));

    te = new CodeEdit(env, this, name());
    te->setContext(this);

    // a small bar over the text: running a note needed keys only (Ctrl+J, Shift+Enter...)
    QWidget *box = new QWidget(this);
    QVBoxLayout *lay = new QVBoxLayout(box);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(0);
    QToolBar *bar = new QToolBar(box);
    d_run_bar = bar;
    bar->setIconSize(QSize(18, 18));
    bar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    bar->setMovable(false);
    bar->setStyleSheet("QToolButton { padding: 3px 10px 3px 6px; margin: 1px 2px; }");
    d_act_run = bar->addAction(themeIcon("run_play"), QString(), te, SLOT(execute()));
    d_act_run_all = bar->addAction(themeIcon("run_all"), QString(), te, SLOT(executeAll()));
    d_act_to_ipy = bar->addAction(themeIcon("run_ipython"), QString(), te, SLOT(sendToIPython()));
    d_act_stop = bar->addAction(style()->standardIcon(QStyle::SP_BrowserStop), QString(), this,
                                &Note::stopConsoleRuns);
    d_act_stop->setVisible(false);
    d_python_button = new QToolButton(bar);
    d_python_button->setObjectName("pythonOfNote");
    d_python_button->setPopupMode(QToolButton::InstantPopup);
    d_python_button->setToolButtonStyle(Qt::ToolButtonTextOnly);
    d_python_button->setStyleSheet("QToolButton { padding: 3px 18px 3px 6px; }"); // room for the arrow
    QMenu *pm = new QMenu(d_python_button);
    QActionGroup *pg = new QActionGroup(pm);
    d_act_builtin = pm->addAction(QString(), this, [this]() {
        setTextOnly(false);
        setConsolePython(false);
    });
    d_act_console = pm->addAction(QString(), this, [this]() { setConsolePython(true); });
    d_act_text = pm->addAction(QString(), this, [this]() { setTextOnly(true); });
    for (QAction *a : { d_act_builtin, d_act_console, d_act_text }) {
        a->setCheckable(true);
        pg->addAction(a);
    }
    d_act_builtin->setChecked(true);
    pm->addSeparator();
    d_act_choose = pm->addAction(QString(), this, &Note::chooseConsolePython);
    d_python_button->setMenu(pm);
    d_act_python_button = bar->addWidget(d_python_button);
    connect(te, &CodeEdit::consoleRunsChanged, this, [this](int n) { d_act_stop->setVisible(n > 0); });
    connect(te, &CodeEdit::languageChanged, this, &Note::retranslateBar);
    retranslateBar();
    updateBar();
    lay->addWidget(bar);
    auto *split = new QSplitter(Qt::Vertical, box);
    split->setChildrenCollapsible(false);
    split->addWidget(te);
    d_output = new OutputPanel(te, split);
    split->addWidget(d_output);
    split->setStretchFactor(0, 3);
    split->setStretchFactor(1, 1);
    split->setSizes({ 300, 120 });
    connect(te, &CodeEdit::outputCleared, d_output, &OutputPanel::clear);
    connect(te, &CodeEdit::outputText, d_output, &OutputPanel::append);
    lay->addWidget(split, 1);
    d_find_bar = new FindBar(te, box);
    lay->addWidget(d_find_bar);
    te->installEventFilter(this);
    connect(te, &CodeEdit::findRequested, d_find_bar, &FindBar::open);
    box->setFocusProxy(te);
    this->setWidget(box);

    setGeometry(0, 0, 500, 200);
    connect(te, SIGNAL(textChanged()), this, SLOT(modifiedNote()));
}

//! In a note Ctrl+F, Ctrl+H and F3 mean find and replace, whatever the main menu uses them for.
bool Note::eventFilter(QObject *o, QEvent *e)
{
    if (o == te && (e->type() == QEvent::ShortcutOverride || e->type() == QEvent::KeyPress)) {
        auto *k = static_cast<QKeyEvent *>(e);
        const bool ctrl = k->modifiers() == Qt::ControlModifier;
        const bool shift = k->modifiers() == Qt::ShiftModifier;
        const bool open = ctrl && (k->key() == Qt::Key_F || k->key() == Qt::Key_H);
        const bool next = k->key() == Qt::Key_F3 && (shift || k->modifiers() == Qt::NoModifier);
        const bool close = k->key() == Qt::Key_Escape && d_find_bar->isVisible() && !te->isListActive();
        if (open || next || close) {
            if (e->type() == QEvent::KeyPress) {
                if (open)
                    d_find_bar->open(k->key() == Qt::Key_H);
                else if (next)
                    d_find_bar->find(!shift);
                else
                    d_find_bar->closeBar();
            }
            e->accept();
            return true;
        }
    }
    return MyWidget::eventFilter(o, e);
}

void Note::modifiedNote()
{
    emit modifiedWindow(this);
}

QString Note::saveToString(const QString &info)
{
    QString s = "<note>\n";
    s += QString(name()) + "\t" + birthDate() + "\n";
    s += info;
    s += "WindowLabel\t" + windowLabel() + "\t" + QString::number(captionPolicy()) + "\n";
    // older versions read only the first number of this line
    s += "AutoExec\t" + QString(autoExec ? "1" : "0") + (consolePython() ? "\tconsole" : textOnly() ? "\ttext" : "") + "\n";
    s += "<content>\n" + te->toPlainText() + "\n</content>"; // as typed: blank lines at the end stay
    s += "\n</note>\n";
    return s;
}

void Note::setNoteName(const QString &n)
{
    te->setNoteName(n);
    te->setObjectName(n);
    updateBar();
    if (d_output && !te->outputApart())
        d_output->hide();
}

void Note::updateBar()
{
    if (!d_run_bar)
        return;
    const bool code = te->isCode(), console = d_console_available || consolePython();
    const bool byChoice = te->kind() == CodeEdit::Plain || textOnly(); // the name does not tell the kind
    d_run_bar->setVisible(code || byChoice);
    d_act_run->setVisible(code);
    d_act_run_all->setVisible(code);
    d_act_to_ipy->setVisible(code && d_console_available);
    d_act_console->setVisible(console);
    d_act_choose->setVisible(console);
    d_act_text->setVisible(byChoice);
    d_act_python_button->setVisible(console || byChoice);
}

void Note::retranslateBar()
{
    if (d_act_run) {
        d_act_run->setText(tr("Run"));
        d_act_run->setToolTip(tr("Run the current line or selection (Ctrl+J)"));
    }
    if (d_act_run_all) {
        d_act_run_all->setText(tr("Run all"));
        d_act_run_all->setToolTip(tr("Run the whole note (Ctrl+Shift+J)"));
    }
    if (d_act_to_ipy) {
        d_act_to_ipy->setText(tr("To IPython"));
        d_act_to_ipy->setToolTip(tr("Send the current cell to the IPython console (Ctrl+Alt+Enter)"));
    }
    if (d_python_button) {
        const bool python = te->language() == "Python";
        d_act_builtin->setText(python ? tr("Built-in Python") : te->language());
        d_act_console->setText(tr("Python of the console"));
        d_act_choose->setText(tr("Choose the Python of the console..."));
        d_act_text->setText(tr("Text only"));
        QAction *now = textOnly() ? d_act_text : consolePython() ? d_act_console : d_act_builtin;
        now->setChecked(true);
        d_python_button->setText(now->text());
        QString tip = tr("Where the note runs: in the program, or in the kernel of the IPython console "
                         "with its packages and variables. Saved with the project.");
        if (!python)
            tip += "\n" + tr("%1 is the language of the project, see Scripting > Scripting Language. "
                             "A note with a name like x.py is always Python.").arg(te->language());
        if (textOnly())
            tip = tr("The note is a text, nothing in it is run. Choose a language here to calculate in it again.");
        d_python_button->setToolTip(tip);
        d_act_stop->setText(tr("Stop"));
        d_act_stop->setToolTip(tr("Interrupt the Python of the console"));
    }
}

void Note::changeEvent(QEvent *e)
{
    MyWidget::changeEvent(e);
    if (e->type() == QEvent::LanguageChange)
        retranslateBar();
}

void Note::restore(const QStringList &data)
{
    if (data.isEmpty())
        return;
    QStringList::ConstIterator line = data.begin();
    QStringList fields = (*line).split("\t");
    if (!fields.isEmpty() && fields[0] == "AutoExec") {
        autoExec = (fields.size() > 1 && fields[1] == "1");
        te->setAutoexecTint(autoExec);
        te->setConsoleRun(fields.size() > 2 && fields[2] == "console");
        te->setTextOnly(fields.size() > 2 && fields[2] == "text");
        retranslateBar();
        updateBar();
        if (textOnly())
            emit textOnlyChanged();
        ++line;
    }

    if (line != data.end() && *line == "<content>")
        ++line;
    // the lines between the markers are the text; the last line break was added by saveToString()
    QStringList text;
    while (line != data.end() && *line != "</content>")
        text << *line++;
    const QSignalBlocker blocker(te);
    te->setText(text.join("\n"));
    te->SendScintilla(QsciScintillaBase::SCI_EMPTYUNDOBUFFER);
}

void Note::setConsoleAvailable(bool on)
{
    d_console_available = on;
    updateBar();
}

void Note::setTextOnly(bool on)
{
    if (on == textOnly() || (on && te->kind() != CodeEdit::Plain)) // x.py and x.md are what the name says
        return;
    if (on) {
        setConsolePython(false);
        setAutoexec(false);
    }
    te->setTextOnly(on);
    retranslateBar();
    updateBar();
    emit textOnlyChanged();
    modifiedNote();
}

void Note::setConsolePython(bool on)
{
    if (on)
        setTextOnly(false);
    if (consolePython() == on)
        return;
    te->setConsoleRun(on);
    retranslateBar();
    updateBar();
    modifiedNote();
}

void Note::setAutoexec(bool exec)
{
    if (autoExec == exec)
        return;
    autoExec = exec;
    te->setAutoexecTint(autoExec);
    modifiedNote();
}
