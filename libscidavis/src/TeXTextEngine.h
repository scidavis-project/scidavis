/***************************************************************************
    File                 : TeXTextEngine.h
    Description          : Qwt text engine: LaTeX formulas ($...$) in plot labels (via MicroTeX)

    Text outside $...$ is drawn by Qt with the label's own font (so Cyrillic, the user's font
    and all existing behaviour are kept); each $...$ part is typeset by MicroTeX. The pieces
    share one baseline. Free software, GPL v2 or later, like the rest of SciDAVis.
 ***************************************************************************/
#ifndef TEXTEXTENGINE_H
#define TEXTEXTENGINE_H

#include <qwt_text_engine.h>
#include <QString>

class TeXTextEngine : public QwtTextEngine
{
public:
    // Registers the engine for QwtText::TeXText (used automatically for texts with $...$).
    // Needs the "res" folder (MicroTeX fonts) next to the executable; without it nothing is
    // registered and labels stay plain text.
    static void install();

    int heightForWidth(const QFont &font, int flags, const QString &text,
                       int width) const override;
    QSize textSize(const QFont &font, int flags, const QString &text) const override;
    bool mightRender(const QString &text) const override;
    void textMargins(const QFont &font, const QString &text, int &left, int &right, int &top,
                     int &bottom) const override;
    void draw(QPainter *painter, const QRect &rect, int flags, const QString &text) const override;
};

#endif
