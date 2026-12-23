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

#include <QDateTime>
#include <QLayout>
#include <QApplication>
#include <QPrinter>
#include <QPainter>
#include <QPaintDevice>
#include <QVBoxLayout>
#include <QToolBar>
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
    retranslateBar();
    bar->setVisible(te->kind() != CodeEdit::Markdown);
    lay->addWidget(bar);
    lay->addWidget(te);
    box->setFocusProxy(te);
    this->setWidget(box);

    setGeometry(0, 0, 500, 200);
    connect(te, SIGNAL(textChanged()), this, SLOT(modifiedNote()));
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
    s += "AutoExec\t" + QString(autoExec ? "1" : "0") + "\n";
    s += "<content>\n" + te->toPlainText() + "\n</content>"; // as typed: blank lines at the end stay
    s += "\n</note>\n";
    return s;
}

void Note::setNoteName(const QString &n)
{
    te->setNoteName(n);
    te->setObjectName(n);
    if (d_run_bar)
        d_run_bar->setVisible(te->kind() != CodeEdit::Markdown);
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

void Note::setAutoexec(bool exec)
{
    if (autoExec == exec)
        return;
    autoExec = exec;
    te->setAutoexecTint(autoExec);
    modifiedNote();
}
