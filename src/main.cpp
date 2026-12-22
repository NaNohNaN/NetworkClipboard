#include <QApplication>
#include <QColor>
#include <QFont>
#include <QFontMetrics>
#include <QIcon>
#include <QPainter>
#include <QPalette>
#include <QPixmap>
#include <QStyle>
#include <QStyleHints>

#include "clipboard/ClipboardMonitor.h"
#include "net/PeerRelay.h"
#include "settings/Settings.h"
#include "ui/MainWindow.h"

namespace
{

QPixmap letterIcon(int size)
{
    QFont font(QStringLiteral("Arial"));
    font.setBold(true);
    font.setPixelSize(100);
    const QRect bounds = QFontMetrics(font).tightBoundingRect(QStringLiteral("NCB"));

    QPixmap pixmap(size, size);
    pixmap.fill(Qt::black);
    if (bounds.width() <= 0 || bounds.height() <= 0)
    {
        return pixmap;
    }

    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::TextAntialiasing);
    painter.setPen(QColor(50, 255, 25));
    painter.setFont(font);
    const qreal scale = static_cast<qreal>(size) / bounds.width();
    const qreal top = (size - bounds.height() * scale) / 2.0;
    painter.translate(0, top);
    painter.scale(scale, scale);
    painter.drawText(-bounds.x(), -bounds.y(), QStringLiteral("NCB"));
    return pixmap;
}

QIcon applicationIcon()
{
    QIcon icon;
    const int sizes[] = {16, 32, 48, 256};
    for (int size : sizes)
    {
        icon.addPixmap(letterIcon(size));
    }
    return icon;
}

QPalette darkPalette(const QColor& accent)
{
    QPalette palette;
    const QColor window(53, 53, 53);
    const QColor text(255, 255, 255);
    const QColor disabled(127, 127, 127);
    palette.setColor(QPalette::Window, window);
    palette.setColor(QPalette::WindowText, text);
    palette.setColor(QPalette::Base, QColor(35, 35, 35));
    palette.setColor(QPalette::AlternateBase, window);
    palette.setColor(QPalette::ToolTipBase, text);
    palette.setColor(QPalette::ToolTipText, window);
    palette.setColor(QPalette::Text, text);
    palette.setColor(QPalette::Button, window);
    palette.setColor(QPalette::ButtonText, text);
    palette.setColor(QPalette::BrightText, QColor(255, 0, 0));
    palette.setColor(QPalette::Link, accent);
    palette.setColor(QPalette::Highlight, accent);
    palette.setColor(QPalette::HighlightedText, accent.lightness() > 128 ? Qt::black : Qt::white);
    palette.setColor(QPalette::Mid, QColor(110, 110, 110));
    palette.setColor(QPalette::Disabled, QPalette::WindowText, disabled);
    palette.setColor(QPalette::Disabled, QPalette::Text, disabled);
    palette.setColor(QPalette::Disabled, QPalette::ButtonText, disabled);
    palette.setColor(QPalette::Disabled, QPalette::Highlight, QColor(80, 80, 80));
    palette.setColor(QPalette::Disabled, QPalette::HighlightedText, disabled);
    return palette;
}

void applySystemPalette(QApplication& app, const QColor& accent)
{
    if (app.style()->objectName() != QLatin1String("fusion"))
    {
        app.setStyle(QStringLiteral("Fusion"));
    }

    if (app.styleHints()->colorScheme() == Qt::ColorScheme::Dark)
    {
        app.setPalette(darkPalette(accent));
        return;
    }

    QPalette palette = app.style()->standardPalette();
    palette.setColor(QPalette::Highlight, accent);
    palette.setColor(QPalette::HighlightedText, accent.lightness() > 128 ? Qt::black : Qt::white);
    app.setPalette(palette);
}

}

int main(int argc, char* argv[])
{
    QApplication app(argc, argv);
    app.setWindowIcon(applicationIcon());
    const QColor accent = app.palette().color(QPalette::Active, QPalette::Highlight);
    applySystemPalette(app, accent);
    QObject::connect(app.styleHints(), &QStyleHints::colorSchemeChanged, &app, [&app, accent](Qt::ColorScheme) {
        applySystemPalette(app, accent);
    });

    Settings settings;
    settings.load();

    ClipboardMonitor monitor;
    PeerRelay relay(settings.port);
    relay.setKey(settings.key);
    MainWindow window(monitor, relay, settings);
    window.show();

    return app.exec();
}
