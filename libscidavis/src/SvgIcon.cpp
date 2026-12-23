#include "SvgIcon.h"

#include <QApplication>
#include <QFile>
#include <QIconEngine>
#include <QPainter>
#include <QPalette>
#include <QPixmap>
#include <QPixmapCache>
#include <QSvgRenderer>

namespace {
const char *kPrefix = "scidavis-svg:";

class ThemeSvgEngine : public QIconEngine
{
public:
    explicit ThemeSvgEngine(const QString &name, const QByteArray &svg) : d_name(name), d_svg(svg) { }

    QIconEngine *clone() const override { return new ThemeSvgEngine(d_name, d_svg); }
    QString iconName() override { return QString::fromLatin1(kPrefix) + d_name; }
    QString key() const override { return QStringLiteral("scidavis-svg"); }

    QSize actualSize(const QSize &size, QIcon::Mode, QIcon::State) override { return size; }

    void paint(QPainter *painter, const QRect &rect, QIcon::Mode mode, QIcon::State state) override
    {
        const qreal dpr = painter->device() ? painter->device()->devicePixelRatio() : 1.0;
        const QPixmap pm = render(rect.size(), dpr, mode, state);
        painter->drawPixmap(rect, pm);
    }

    QPixmap pixmap(const QSize &size, QIcon::Mode mode, QIcon::State state) override
    {
        return render(size, 1.0, mode, state);
    }

    QPixmap scaledPixmap(const QSize &size, QIcon::Mode mode, QIcon::State state, qreal scale) override
    {
        return render(size, scale, mode, state);
    }

private:
    static QColor ink(QIcon::Mode mode)
    {
        const QPalette &pal = QApplication::palette();
        if (mode == QIcon::Disabled) {
            QColor c = pal.color(QPalette::Disabled, QPalette::ButtonText);
            return c;
        }
        if (mode == QIcon::Selected)
            return pal.color(QPalette::Active, QPalette::HighlightedText); // on the selection colour
        return pal.color(QPalette::Active, QPalette::ButtonText);
    }

    QPixmap render(const QSize &size, qreal dpr, QIcon::Mode mode, QIcon::State) const
    {
        const QColor c = ink(mode);
        const QSize px(qMax(1, qRound(size.width() * dpr)), qMax(1, qRound(size.height() * dpr)));
        const QString key = QString("scisvg/%1/%2x%3/%4/%5")
                                    .arg(d_name).arg(px.width()).arg(px.height())
                                    .arg(c.name(QColor::HexArgb)).arg(int(mode));
        QPixmap pm;
        if (QPixmapCache::find(key, &pm))
            return pm;
        QByteArray svg = d_svg;
        svg.replace("currentColor", c.name(QColor::HexRgb).toLatin1());
        QSvgRenderer r(svg);
        pm = QPixmap(px);
        pm.fill(Qt::transparent);
        {
            QPainter p(&pm);
            p.setRenderHint(QPainter::Antialiasing);
            p.setRenderHint(QPainter::SmoothPixmapTransform);
            if (mode == QIcon::Disabled)
                p.setOpacity(0.55);
            r.render(&p, QRectF(QPointF(0, 0), QSizeF(px)));
        }
        pm.setDevicePixelRatio(dpr);
        QPixmapCache::insert(key, pm);
        return pm;
    }

    QString d_name;
    QByteArray d_svg;
};
} // namespace

QIcon themeIcon(const QString &name, const QString &fallback)
{
    static QHash<QString, QByteArray> cache;
    auto it = cache.find(name);
    if (it == cache.end()) {
        QFile f(":/svg/" + name + ".svg");
        it = cache.insert(name, f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray());
    }
    if (it.value().isEmpty())
        return fallback.isEmpty() ? QIcon() : QIcon(QPixmap(fallback));
    return QIcon(new ThemeSvgEngine(name, it.value()));
}

bool isThemeIcon(const QIcon &icon)
{
    return icon.name().startsWith(QLatin1String(kPrefix));
}
