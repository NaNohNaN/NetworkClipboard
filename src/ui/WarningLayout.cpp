#include "WarningLayout.h"

#include <algorithm>

#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QPainter>
#include <QPixmap>
#include <QPushButton>
#include <QVBoxLayout>

namespace
{

QPixmap warningIcon(int size)
{
    QPixmap pixmap(size, size);
    pixmap.fill(Qt::transparent);

    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);

    QPolygonF triangle;
    triangle << QPointF(size * 0.50, size * 0.08)
             << QPointF(size * 0.94, size * 0.90)
             << QPointF(size * 0.06, size * 0.90);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(242, 184, 0));
    painter.drawPolygon(triangle);

    painter.setPen(QPen(Qt::white, std::max(2.0, size * 0.10), Qt::SolidLine, Qt::RoundCap));
    painter.drawLine(QPointF(size * 0.50, size * 0.34), QPointF(size * 0.50, size * 0.62));
    painter.setPen(Qt::NoPen);
    painter.setBrush(Qt::white);
    const qreal dot = std::max(2.0, size * 0.10);
    painter.drawEllipse(QPointF(size * 0.50, size * 0.76), dot / 2.0, dot / 2.0);
    return pixmap;
}

} // namespace

WarningLayout::WarningLayout(const QString& text, QWidget* parent)
    : QDialog(parent)
{
    const QPixmap icon = warningIcon(32);
    setWindowIcon(QIcon(icon));
    setWindowTitle(QStringLiteral("Warning"));
    setModal(true);

    auto* iconLabel = new QLabel(this);
    iconLabel->setPixmap(icon);
    iconLabel->setFixedSize(32, 32);
    iconLabel->setAlignment(Qt::AlignTop | Qt::AlignLeft);

    auto* textLabel = new QLabel(text, this);
    textLabel->setWordWrap(true);
    textLabel->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);

    auto* body = new QHBoxLayout();
    body->addWidget(iconLabel, 0, Qt::AlignTop);
    body->addWidget(textLabel, 1);

    auto* ok = new QPushButton(QStringLiteral("OK"), this);
    ok->setDefault(true);
    auto* buttons = new QHBoxLayout();
    buttons->addStretch(1);
    buttons->addWidget(ok);

    auto* layout = new QVBoxLayout(this);
    layout->addLayout(body);
    layout->addLayout(buttons);

    connect(ok, &QPushButton::clicked, this, &QDialog::accept);

    const QSize hint = sizeHint().expandedTo(QSize(360, 0));
    setMinimumWidth(hint.width());
    resize(hint);
}

void WarningLayout::popup(const QString& text, QWidget* parent)
{
    WarningLayout dialog(text, parent);
    dialog.exec();
}
