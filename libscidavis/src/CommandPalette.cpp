/***************************************************************************
 *  This program is free software; you can redistribute it and/or modify  *
 *  it under the terms of the GNU General Public License as published by  *
 *  the Free Software Foundation; either version 2 of the License, or     *
 *  (at your option) any later version.                                   *
 ***************************************************************************/
#include "CommandPalette.h"

#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QHash>
#include <QPainter>
#include <QRegularExpression>
#include <QStyledItemDelegate>
#include <QVBoxLayout>

#include <algorithm>

// typed by hand -> name of QKeySequence, in small letters
static QString keyName(const QString &typed)
{
    static const QHash<QString, QString> other { { "enter", "return" },  { "escape", "esc" },   { "delete", "del" },
                                                 { "insert", "ins" },    { "control", "ctrl" }, { "pageup", "pgup" },
                                                 { "pagedown", "pgdown" }, { "strg", "ctrl" } };
    const QString s = typed.toLower();
    return other.value(s, s);
}

// "Ctrl++" -> "ctrl", "+"; "Ctrl+" -> "ctrl", ""
static QStringList keyParts(QString chord)
{
    const bool plus = chord == "+" || chord.endsWith("++");
    if (plus)
        chord.chop(1);
    QStringList parts;
    for (const QString &p : chord.split('+'))
        parts << keyName(p);
    if (plus)
        parts.last() = "+";
    return parts;
}

// -1: another key; 0: this key; more: a part of it
static int keyScore(const QString &keys, const QString &word)
{
    const QStringList want = keyParts(word);
    int best = -1;
    for (const QString &chord : keys.split(", ", Qt::SkipEmptyParts)) {
        const QStringList have = keyParts(chord);
        const QStringList mods = have.mid(0, have.size() - 1);
        const QString key = want.last();
        int s = -1;
        if (want.size() == 1) { // "F12", "del"; one letter is a part of a name
            if (key.size() > 1 && (key == have.last() || mods.contains(key)))
                s = key == have.last() ? 2 * mods.size() : 6;
        } else if (std::all_of(want.cbegin(), want.cend() - 1, [&](const QString &m) { return mods.contains(m); })) {
            const int more = int(mods.size() - (want.size() - 1));
            if (key == have.last())
                s = 2 * more;
            else if (key.isEmpty() // "ctrl+", "ctrl+sh"
                     || (key.size() > 1 && have.last().startsWith(key))
                     || std::any_of(mods.cbegin(), mods.cend(), [&](const QString &m) {
                            return m.startsWith(key) && !want.mid(0, want.size() - 1).contains(m);
                        }))
                s = 2 + 2 * more;
        }
        if (s >= 0 && (best < 0 || s < best))
            best = s;
    }
    return best;
}

static QString plain(QString s)
{
    s.replace("&&", "\x01");
    s.remove('&');
    return s.replace("\x01", "&").section('\t', 0, 0);
}

namespace {
const int kRow = 28, kRows = 12, kKeyRows = 18, kWidth = 620, kShadow = 12, kPad = 8;

QColor mix(const QColor &a, const QColor &b, qreal part)
{
    return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * part, a.greenF() + (b.greenF() - a.greenF()) * part,
                            a.blueF() + (b.blueF() - a.blueF()) * part);
}

//! "Name  menu path                [Ctrl] + [T]"
class CommandDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override { return QSize(0, kRow); }

    void paint(QPainter *p, const QStyleOptionViewItem &o, const QModelIndex &i) const override
    {
        const QColor base = o.palette.color(QPalette::Base), text = o.palette.color(QPalette::Text);
        const QColor grey = mix(base, text, 0.6);
        const QString needs = i.data(CommandPalette::NeedsRole).toString();
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        if (i.data(CommandPalette::GroupRole).toBool()) { // the title of a group
            QFont bold = o.font;
            bold.setBold(true);
            p->setFont(bold);
            p->setPen(text);
            p->drawText(o.rect.adjusted(8, 0, -8, -3), Qt::AlignLeft | Qt::AlignBottom, i.data(Qt::DisplayRole).toString());
            p->setPen(mix(base, text, 0.2));
            p->drawLine(o.rect.bottomLeft() + QPoint(8, 0), o.rect.bottomRight() - QPoint(8, 0));
            p->restore();
            return;
        }
        if (o.state & (QStyle::State_Selected | QStyle::State_MouseOver)) {
            p->setPen(Qt::NoPen);
            p->setBrush(mix(base, o.palette.color(QPalette::Highlight), o.state & QStyle::State_Selected ? 0.28 : 0.1));
            p->drawRoundedRect(QRectF(o.rect).adjusted(0, 1, 0, -1), 4, 4);
        }
        QRect r = o.rect.adjusted(8, 0, -8, 0);
        qvariant_cast<QIcon>(i.data(Qt::DecorationRole)).paint(p, QRect(r.left(), r.center().y() - 7, 16, 16),
                Qt::AlignCenter, needs.isEmpty() ? QIcon::Normal : QIcon::Disabled);
        r.setLeft(r.left() + 24);

        QFont small = o.font;
        if (small.pointSizeF() > 0)
            small.setPointSizeF(small.pointSizeF() * 0.9);
        const QFontMetrics fs(small), fm(o.font);
        // the keys, from right to left
        p->setFont(small);
        const QStringList chords = i.data(CommandPalette::KeyRole).toString().split(", ", Qt::SkipEmptyParts);
        for (int c = chords.size() - 1; c >= 0; --c) {
            QString chord = chords[c];
            const bool plus = chord.endsWith('+'); // the key "+" itself
            if (plus)
                chord.chop(1);
            QStringList keys = chord.split('+', Qt::SkipEmptyParts);
            if (plus)
                keys << "+";
            for (int k = keys.size() - 1; k >= 0; --k) {
                const int w = qMax(18, fs.horizontalAdvance(keys[k]) + 10), h = fs.height() + 4;
                const QRectF cap(r.right() - w + 0.5, r.center().y() - h / 2 + 0.5, w, h);
                p->setPen(mix(base, text, 0.25));
                p->setBrush(mix(base, text, 0.07));
                p->drawRoundedRect(cap, 3, 3);
                p->setPen(text);
                p->drawText(cap, Qt::AlignCenter, keys[k]);
                r.setRight(r.right() - w - 2);
                if (k > 0) {
                    p->setPen(grey);
                    p->drawText(QRect(r.right() - 9, r.top(), 9, r.height()), Qt::AlignCenter, "+");
                    r.setRight(r.right() - 11);
                }
            }
            r.setRight(r.right() - 8);
        }
        if (!needs.isEmpty()) { // why it cannot be used, before the keys
            QFont italic = small;
            italic.setItalic(true);
            p->setFont(italic);
            p->setPen(grey);
            const int w = QFontMetrics(italic).horizontalAdvance(needs) + 4;
            p->drawText(QRect(r.right() - w, r.top(), w, r.height()), Qt::AlignRight | Qt::AlignVCenter, needs);
            r.setRight(r.right() - w - 10);
        }
        p->setFont(o.font);
        p->setPen(needs.isEmpty() ? text : grey);
        const QString name = fm.elidedText(i.data(CommandPalette::NameRole).toString(), Qt::ElideRight, r.width());
        p->drawText(r, Qt::AlignLeft | Qt::AlignVCenter, name);
        r.setLeft(r.left() + fm.horizontalAdvance(name) + 10);
        if (r.width() > 40) {
            p->setFont(small);
            p->setPen(grey);
            p->drawText(r, Qt::AlignLeft | Qt::AlignVCenter, fs.elidedText(i.data(CommandPalette::MenuRole).toString(), Qt::ElideRight, r.width()));
        }
        if (i.data(CommandPalette::LastRecentRole).toBool()) {
            p->setPen(mix(base, text, 0.2));
            p->drawLine(o.rect.bottomLeft(), o.rect.bottomRight());
        }
        p->restore();
    }
};
} // namespace

CommandPalette::CommandPalette(Mode mode, const QStringList &recent, QWidget *parent)
    : QDialog(parent, Qt::Popup | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint), d_mode(mode), d_recent(recent)
{
    setAttribute(Qt::WA_TranslucentBackground); // rounded corners and the shadow are drawn in paintEvent()
    setObjectName(mode == OnlyKeys ? "KeyboardShortcuts" : "CommandPalette");
    setWindowTitle(mode == OnlyKeys ? tr("Keyboard shortcuts") : tr("Find a command"));
    d_edit = new QLineEdit(this);
    d_edit->setPlaceholderText(mode == OnlyKeys
                                       ? tr("Keyboard shortcuts: type a key (Ctrl+S, F12) or a part of a name")
                                       : tr("Type a part of the name of a command, or a key: Ctrl+S"));
    d_edit->setClearButtonEnabled(true);
    d_list = new QListWidget(this);
    d_list->setUniformItemSizes(true);
    d_list->setFrameShape(QFrame::NoFrame);
    d_list->setMouseTracking(true);
    d_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    d_list->setItemDelegate(new CommandDelegate(d_list));
    d_list->setFocusPolicy(Qt::NoFocus);
    d_edit->setMinimumHeight(28);
    d_empty = new QLabel(tr("No such command"), this);
    d_empty->setAlignment(Qt::AlignCenter);
    d_empty->setFixedHeight(kRow);
    auto *l = new QVBoxLayout(this);
    l->setContentsMargins(kShadow + kPad, kShadow + kPad, kShadow + kPad, kShadow + kPad);
    l->setSpacing(6);
    l->addWidget(d_edit);
    l->addWidget(d_list);
    l->addWidget(d_empty);
    d_edit->installEventFilter(this);
    connect(d_edit, &QLineEdit::textChanged, this, &CommandPalette::filter);
    connect(d_edit, &QLineEdit::returnPressed, this, &CommandPalette::accept);
    connect(d_list, &QListWidget::itemActivated, this, &CommandPalette::accept);
    connect(d_list, &QListWidget::itemClicked, this, &CommandPalette::accept);
}

void CommandPalette::prepare(const QWidget *bar)
{
    filter(QString());
    if (const QWidget *window = parentWidget()) { // under the menu, in the middle of the main window
        const QPoint top = bar->mapToGlobal(QPoint(0, bar->height()));
        move(window->mapToGlobal(QPoint((window->width() - width()) / 2, 0)).x(), top.y() - kShadow + 4);
    }
    d_edit->setFocus();
}

void CommandPalette::fitHeight()
{
    const int n = d_list->count();
    d_list->setVisible(n > 0);
    d_empty->setVisible(n == 0);
    d_list->setFixedHeight(qMin(n, d_mode == OnlyKeys ? kKeyRows : kRows) * kRow);
    const int w = parentWidget() ? qBound(320, parentWidget()->width() - 40, kWidth) : kWidth;
    layout()->activate();
    setFixedSize(w + 2 * kShadow, 2 * (kShadow + kPad) + d_edit->minimumHeight() + layout()->spacing()
                                          + (n ? d_list->height() : kRow));
}

void CommandPalette::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF box = QRectF(rect()).adjusted(kShadow, kShadow, -kShadow, -kShadow);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0, 0, 0, 9));
    for (int i = 1; i < kShadow; ++i)
        p.drawRoundedRect(box.adjusted(-i, -i + 2, i, i), 8 + i, 8 + i);
    const QColor base = palette().color(QPalette::Base);
    p.setPen(mix(base, palette().color(QPalette::Text), 0.25));
    p.setBrush(base);
    p.drawRoundedRect(box.adjusted(0.5, 0.5, -0.5, -0.5), 8, 8);
}

void CommandPalette::addMenuBar(QMenuBar *bar, const QMenu *everywhere)
{
    d_everywhere = plain(everywhere->title()) + " > ";
    d_from_bar = true;
    collect(bar->actions(), QString(), QString(), 0);
    d_from_bar = false;
}

void CommandPalette::addMenu(QMenu *menu, const QString &needs)
{
    collect(menu->actions(), plain(menu->title()), needs, 1);
}

void CommandPalette::addActions(const QList<QAction *> &actions, const QString &group, const QString &needs)
{
    collect(actions, group, needs, 1);
}

void CommandPalette::addKey(const QString &name, const QString &group, const QString &keys)
{
    if (d_mode == OnlyKeys)
        d_entries.append({ nullptr, group + " > " + name, keys, QString() });
}

void CommandPalette::collect(const QList<QAction *> &actions, const QString &path, const QString &needs, int depth)
{
    if (depth > 6)
        return;
    for (QAction *a : actions) {
        if (a->isSeparator() || a->text().isEmpty() || !a->isVisible())
            continue;
        const QString name = plain(a->text());
        const QString full = path.isEmpty() ? name : path + " > " + name;
        if (a->menu()) {
            // menus that are filled when they open (recent files, windows). Not those of another kind of
            // window: they would look for it.
            if (needs.isEmpty())
                emit a->menu()->aboutToShow();
            collect(a->menu()->actions(), full, needs, depth + 1);
            continue;
        }
        QStringList chords;
        for (const QKeySequence &k : a->shortcuts())
            chords << k.toString(QKeySequence::PortableText);
        if (chords.isEmpty() && a->text().contains('\t')) // a menu with the key only written in the text
            chords << a->text().section('\t', 1);
        const QString keys = chords.join(", ");
        if (d_mode == OnlyKeys && keys.isEmpty())
            continue;
        const auto known = std::find_if(d_entries.begin(), d_entries.end(), [a](const Entry &e) { return e.action == a; });
        const QString why = !needs.isEmpty() ? needs : a->isEnabled() ? QString() : tr("not available now");
        if (known != d_entries.end()) {
            if (!known->needs.isEmpty() && !needs.isEmpty()) // disabled in the File menu, and here is the reason
                known->needs = needs;
            continue;
        }
        // Copy, Undo and others are in the Edit menu and once more in the menu of a window ("Copy Selection"
        // and "Copy", with the same key)
        const bool again = !d_from_bar && std::any_of(d_entries.cbegin(), d_entries.cend(), [&](const Entry &e) {
            if (!keys.isEmpty() && keys == e.keys && e.path.startsWith(d_everywhere))
                return true;
            return e.path.section(" > ", -1) == name && (keys.isEmpty() || keys == e.keys)
                    && (e.path.startsWith(d_everywhere) || (e.needs.isEmpty() && (needs.isEmpty() || d_mode != OnlyKeys)));
        });
        if (!again)
            d_entries.append({ a, full, keys, why });
    }
}

int CommandPalette::score(const QString &path, const QString &keys, const QString &typed)
{
    // "Ctrl + S" is one word; "ctrl+ plot" are two
    static const QRegularExpression before("(?<=\\w)\\s+\\+");
    static const QRegularExpression after("\\+\\s+(?=(\\S|f\\d{1,2}|ctrl|shift|alt)(\\s|\\+|$))",
                                          QRegularExpression::CaseInsensitiveOption);
    QString text = typed;
    text.replace(before, "+").replace(after, "+");
    const QStringList words = text.simplified().split(' ', Qt::SkipEmptyParts);
    const QString name = path.section(" > ", -1);
    int s = 0;
    for (const QString &w : words) {
        const int key = keyScore(keys, w);
        const int i = name.indexOf(w, 0, Qt::CaseInsensitive);
        int part = -1;
        if (i == 0)
            part = 0;
        else if (i > 0)
            part = name.at(i - 1).isLetterOrNumber() ? 4 : 1;
        else if (path.contains(w, Qt::CaseInsensitive))
            part = 8;
        if (key >= 0 && (part < 0 || key < part))
            part = key;
        if (part < 0)
            return -1;
        s += part;
    }
    return s;
}

void CommandPalette::filter(const QString &typed)
{
    QList<QPair<int, int>> hits;
    for (int i = 0; i < d_entries.size(); ++i) {
        const int s = score(d_entries[i].path, d_entries[i].keys, typed);
        if (s >= 0)
            hits.append({ s, i });
    }
    const int kUnavailable = 1000000;
    int recent = 0; // the commands used last come first while nothing is typed
    QStringList groups;
    if (d_mode == OnlyKeys) { // in the order of the menus
        for (const Entry &e : std::as_const(d_entries))
            if (const QString g = e.path.section(" > ", 0, 0); !groups.contains(g))
                groups << g;
        for (auto &h : hits)
            h.first = int(groups.indexOf(d_entries[h.second].path.section(" > ", 0, 0)));
    } else {
        for (auto &h : hits) {
            const Entry &e = d_entries[h.second];
            if (typed.trimmed().isEmpty()) {
                const int k = int(d_recent.indexOf(e.path));
                h.first = k < 0 ? int(d_recent.size()) : k;
                recent += (k >= 0 && e.needs.isEmpty());
            }
            if (!e.needs.isEmpty())
                h.first += kUnavailable;
        }
    }
    std::stable_sort(hits.begin(), hits.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
    d_list->clear();
    QPixmap blank(16, 16); // keeps the texts of entries without an icon in line with the others
    blank.fill(Qt::transparent);
    QString group;
    for (const auto &h : hits) {
        const Entry &e = d_entries[h.second];
        const bool keyOnly = e.action.isNull() && d_mode == OnlyKeys;
        if (!e.action && !keyOnly)
            continue;
        if (d_mode == OnlyKeys && e.path.section(" > ", 0, 0) != group) {
            group = e.path.section(" > ", 0, 0);
            auto *title = new QListWidgetItem(group, d_list);
            title->setData(GroupRole, true);
            title->setFlags(Qt::NoItemFlags);
        }
        const QIcon icon = keyOnly ? QIcon() : e.action->icon();
        auto *it = new QListWidgetItem(icon.isNull() ? QIcon(blank) : icon, e.path, d_list);
        it->setData(EntryRole, h.second);
        it->setData(NameRole, e.path.section(" > ", -1));
        it->setData(MenuRole, e.path.section(" > ", d_mode == OnlyKeys ? 1 : 0, -2).replace(" > ", QString::fromUtf8(" › ")));
        QStringList native;
        for (const QString &k : e.keys.split(", ", Qt::SkipEmptyParts))
            native << QKeySequence::fromString(k, QKeySequence::PortableText).toString(QKeySequence::NativeText);
        it->setData(KeyRole, native.join(", "));
        it->setData(NeedsRole, e.needs);
        it->setData(LastRecentRole, recent > 0 && d_list->count() == recent);
        if (!keyOnly)
            it->setToolTip(e.action->toolTip());
    }
    d_list->setCurrentRow(d_mode == OnlyKeys && d_list->count() ? 1 : 0); // row 0 is the title of a group
    d_list->scrollToTop();
    fitHeight();
}

void CommandPalette::accept()
{
    if (QListWidgetItem *it = d_list->currentItem()) {
        if (it->data(GroupRole).toBool() || !it->data(NeedsRole).toString().isEmpty())
            return; // the reason stands beside the name
        const Entry &e = d_entries[it->data(EntryRole).toInt()];
        if (!e.action)
            return;
        d_chosen = e.action;
        d_recent.removeAll(e.path);
        d_recent.prepend(e.path);
        d_recent = d_recent.mid(0, 5);
    }
    if (d_chosen)
        QDialog::accept();
}

void CommandPalette::step(int by)
{
    auto isTitle = [this](int row) { return d_list->item(row)->data(GroupRole).toBool(); };
    int row = qBound(0, d_list->currentRow() + by, d_list->count() - 1);
    while (isTitle(row) && row + (by > 0 ? 1 : -1) >= 0) // a title is always followed by an entry
        row += by > 0 ? 1 : -1;
    if (isTitle(row)) { // the first line: show it above the first entry
        row = 1;
        d_list->scrollToTop();
    }
    d_list->setCurrentRow(row);
}

bool CommandPalette::eventFilter(QObject *o, QEvent *e)
{
    if (o == d_edit && e->type() == QEvent::KeyPress) {
        const int key = static_cast<QKeyEvent *>(e)->key();
        int by = 0;
        if (key == Qt::Key_Down)
            by = 1;
        else if (key == Qt::Key_Up)
            by = -1;
        else if (key == Qt::Key_PageDown)
            by = 10;
        else if (key == Qt::Key_PageUp)
            by = -10;
        if (by && d_list->count()) {
            step(by);
            return true;
        }
    }
    return QDialog::eventFilter(o, e);
}
