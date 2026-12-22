#include "SettingsDialog.h"

#include "net/PacketCipher.h"
#include "net/PeerRelay.h"

#include <QApplication>
#include <QCloseEvent>
#include <QFormLayout>
#include <QIcon>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPainter>
#include <QPen>
#include <QPixmap>
#include <QPushButton>
#include <QSpinBox>
#include <QToolButton>
#include <QVBoxLayout>

#include <cmath>

namespace
{

    QIcon curvedArrowIcon()
    {
        QPixmap pixmap(24, 24);
        pixmap.fill(Qt::transparent);
        QPainter painter(&pixmap);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(QApplication::palette().color(QPalette::ButtonText), 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        const QRectF arc(4, 4, 16, 16);
        painter.drawArc(arc, 40 * 16, 280 * 16);
        const qreal rad = 320.0 * 3.14159265358979323846 / 180.0;
        const QPointF center = arc.center();
        const QPointF tip(center.x() + arc.width() / 2.0 * std::cos(rad), center.y() - arc.height() / 2.0 * std::sin(rad));
        const QPointF tangent(-std::sin(rad), -std::cos(rad));
        const QPointF normal(-tangent.y(), tangent.x());
        const QPointF back = tip - tangent * 6.0;
        painter.drawLine(tip, back + normal * 4.0);
        painter.drawLine(tip, back - normal * 4.0);
        return QIcon(pixmap);
    }

    QIcon eyeIcon(bool concealed)
    {
        QPixmap pixmap(24, 24);
        pixmap.fill(Qt::transparent);
        QPainter painter(&pixmap);
        painter.setRenderHint(QPainter::Antialiasing);
        const QColor color = QApplication::palette().color(QPalette::ButtonText);
        painter.setPen(QPen(color, 2));
        painter.drawEllipse(QRectF(3, 7, 18, 10));
        painter.setBrush(color);
        painter.drawEllipse(QRectF(10, 10, 4, 4));
        if (!concealed)
        {
            painter.setBrush(Qt::NoBrush);
            painter.drawLine(QPointF(5, 18), QPointF(19, 6));
        }
        return QIcon(pixmap);
    }

    QToolButton *iconButton(QWidget *parent)
    {
        auto *button = new QToolButton(parent);
        button->setAutoRaise(true);
        button->setFixedSize(28, 28);
        button->setIconSize(QSize(18, 18));
        return button;
    }

}

SettingsDialog::SettingsDialog(Settings &settings, PeerRelay &relay, QWidget *parent)
    : QDialog(parent), settings_(settings), relay_(relay), savedKey_(settings.key), savedPort_(settings.port)
{
    keyEdit = new QLineEdit(settings.key, this);
    keyEdit->setEchoMode(QLineEdit::Password);

    eyeButton = iconButton(this);
    eyeButton->setIcon(eyeIcon(true));
    eyeButton->setToolTip(QStringLiteral("Show key"));

    auto *generateButton = iconButton(this);
    generateButton->setIcon(curvedArrowIcon());
    generateButton->setToolTip(QStringLiteral("Generate"));

    portEdit = new QSpinBox(this);
    portEdit->setRange(1, 65535);
    portEdit->setValue(settings.port);

    auto *saveButton = new QPushButton(QStringLiteral("Save"), this);
    saveButton->setDefault(true);

    auto *keyRow = new QWidget(this);
    auto *keyLayout = new QHBoxLayout(keyRow);
    keyLayout->setContentsMargins(0, 0, 0, 0);
    keyLayout->addWidget(keyEdit, 1);
    keyLayout->addWidget(eyeButton);
    keyLayout->addWidget(generateButton);

    auto *form = new QFormLayout();
    form->addRow(QStringLiteral("Encrypt Key"), keyRow);
    form->addRow(QStringLiteral("Port"), portEdit);

    auto *buttons = new QHBoxLayout();
    buttons->addStretch(1);
    buttons->addWidget(saveButton);

    auto *layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addLayout(buttons);

    setWindowTitle(QStringLiteral("Settings"));
    const QSize hint = sizeHint().expandedTo(QSize(420, 0));
    setMinimumSize(hint);
    resize(hint);

    connect(eyeButton, &QToolButton::clicked, this, &SettingsDialog::toggleKeyVisible);
    connect(generateButton, &QToolButton::clicked, this, [this]
            { keyEdit->setText(PacketCipher::randomPassphrase()); });
    connect(saveButton, &QPushButton::clicked, this, [this]
            {
                if (saveToFile()) {
                    accept();
                } });
}

void SettingsDialog::closeEvent(QCloseEvent *event)
{
    if (!confirmClose())
    {
        event->ignore();
        return;
    }
    closing_ = true;
    event->accept();
}

void SettingsDialog::reject()
{
    if (closing_)
    {
        QDialog::reject();
        return;
    }
    if (!confirmClose())
    {
        return;
    }
    closing_ = true;
    QDialog::reject();
}

bool SettingsDialog::dirty() const
{
    return keyEdit->text() != savedKey_ || static_cast<quint16>(portEdit->value()) != savedPort_;
}

bool SettingsDialog::saveToFile()
{
    Settings next = settings_;
    next.port = static_cast<quint16>(portEdit->value());
    next.key = keyEdit->text();
    if (!next.save())
    {
        QMessageBox::warning(this, QStringLiteral("Settings"), QStringLiteral("Couldn't store the key."));
        return false;
    }
    settings_ = next;
    relay_.apply(next.port, next.key);
    savedKey_ = next.key;
    savedPort_ = next.port;
    return true;
}

bool SettingsDialog::confirmClose()
{
    if (closing_ || !dirty())
    {
        return true;
    }
    switch (askClose())
    {
    case CloseChoice::Stay:
        return false;
    case CloseChoice::Save:
        return saveToFile();
    case CloseChoice::Discard:
        return true;
    }
    return false;
}

SettingsDialog::CloseChoice SettingsDialog::askClose()
{
    QDialog box(this);
    box.setWindowTitle(QStringLiteral("Settings"));
    auto *layout = new QVBoxLayout(&box);
    layout->addWidget(new QLabel(QStringLiteral("Settings were changed"), &box));
    auto *buttons = new QHBoxLayout();
    auto *cancel = new QPushButton(QStringLiteral("Cancel"), &box);
    auto *save = new QPushButton(QStringLiteral("Save changes"), &box);
    auto *ok = new QPushButton(QStringLiteral("Ok"), &box);
    buttons->addWidget(cancel);
    buttons->addWidget(save);
    buttons->addWidget(ok);
    layout->addLayout(buttons);

    CloseChoice choice = CloseChoice::Stay;
    connect(cancel, &QPushButton::clicked, &box, [&box]
            { box.reject(); });
    connect(save, &QPushButton::clicked, &box, [&box, &choice]
            {
        choice = CloseChoice::Save;
        box.accept(); });
    connect(ok, &QPushButton::clicked, &box, [&box, &choice]
            {
        choice = CloseChoice::Discard;
        box.accept(); });
    const QSize hint = box.sizeHint();
    box.setMinimumSize(hint);
    box.resize(hint);
    box.exec();
    return choice;
}

void SettingsDialog::toggleKeyVisible()
{
    const bool concealed = keyEdit->echoMode() == QLineEdit::Password;
    keyEdit->setEchoMode(concealed ? QLineEdit::Normal : QLineEdit::Password);
    eyeButton->setIcon(eyeIcon(!concealed));
    eyeButton->setToolTip(concealed ? QStringLiteral("Hide key") : QStringLiteral("Show key"));
}
