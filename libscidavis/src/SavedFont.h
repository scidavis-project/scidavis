#ifndef SAVEDFONT_H
#define SAVEDFONT_H

#include <QFont>
#include <QString>

//! A font as it is written in projects and settings
/**
 * SciDAVis with Qt 4 and Qt 5 (up to 2.9) wrote the weights 0 to 99 (50 normal, 75 bold), with Qt 6 they
 * are 100 to 900 (400 normal, 700 bold). A bold font of an old project would become the thinnest one.
 */
inline QFont savedFont(const QString &family, const QString &size, const QString &weight,
                       const QString &italic)
{
    QFont f(family, size.toInt());
    const int w = weight.toInt();
    if (w >= 100)
        f.setWeight(QFont::Weight(qMin(w, 1000)));
    else if (w > 0)
        f.setLegacyWeight(w);
    f.setItalic(italic.toInt());
    return f;
}

#endif
