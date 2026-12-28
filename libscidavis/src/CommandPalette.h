/***************************************************************************
 *  This program is free software; you can redistribute it and/or modify  *
 *  it under the terms of the GNU General Public License as published by  *
 *  the Free Software Foundation; either version 2 of the License, or     *
 *  (at your option) any later version.                                   *
 ***************************************************************************/
#ifndef COMMANDPALETTE_H
#define COMMANDPALETTE_H

#include <QAction>
#include <QDialog>
#include <QList>
#include <QPointer>
#include <QStringList>

class QLabel;
class QLineEdit;
class QListWidget;
class QMenu;
class QMenuBar;

//! Search over all commands (Ctrl+Shift+P): type a few letters or a key, Enter runs the command.
//! With OnlyKeys it is the list of the keyboard shortcuts, in groups.
/**
 * The commands come from the menus themselves (addMenuBar(), addMenu(), addActions()), so nothing has to
 * be kept up to date by hand. What cannot be used now stands at the end, in grey, with the reason.
 */
class CommandPalette : public QDialog
{
    Q_OBJECT
public:
    enum Mode { AllCommands, OnlyKeys };
    //! Data of the entries of the list
    enum Role { EntryRole = Qt::UserRole, NameRole, MenuRole, KeyRole, LastRecentRole, NeedsRole, GroupRole };

    //! recent: paths of the commands used last, the newest first; they lead the list
    CommandPalette(Mode mode, const QStringList &recent, QWidget *parent);
    //! The menus that are on the screen now; the commands of the menu everywhere (Edit) are not repeated
    //! when a window has them too
    void addMenuBar(QMenuBar *bar, const QMenu *everywhere);
    //! needs: what is missing for these commands, for example "needs a table"; empty: they can be used now
    void addMenu(QMenu *menu, const QString &needs = QString());
    void addActions(const QList<QAction *> &actions, const QString &group, const QString &needs = QString());
    //! A key without a command in a menu; only in the list of the keys
    void addKey(const QString &name, const QString &group, const QString &keys);
    //! Fill the list and find the place under the menu bar; after the last add...()
    void prepare(const QWidget *bar);

    //! recent with the chosen command in front
    QStringList recent() const { return d_recent; }
    //! the command chosen by the user (null: cancelled); run it after the dialog is closed
    QAction *chosen() const { return d_chosen; }
    //! rank of an entry for the typed words: -1 = no match, smaller is better.
    //! keys: "Ctrl+Shift+R", several with ", " between them
    static int score(const QString &path, const QString &keys, const QString &typed);

protected:
    bool eventFilter(QObject *o, QEvent *e) override;
    void paintEvent(QPaintEvent *) override;

private:
    struct Entry
    {
        QPointer<QAction> action;
        QString path, keys, needs;
    };
    void collect(const QList<QAction *> &actions, const QString &path, const QString &needs, int depth);
    void filter(const QString &typed);
    void accept() override;
    void fitHeight();
    void step(int by);

    const Mode d_mode;
    QList<Entry> d_entries;
    QString d_everywhere;
    bool d_from_bar = false;
    QPointer<QAction> d_chosen;
    QStringList d_recent;
    QLabel *d_empty;
    QLineEdit *d_edit;
    QListWidget *d_list;
};

#endif
