#include "MainWindow.h"

#include "ActionsDialog.h"
#include "SettingsDialog.h"
#include "WarningLayout.h"
#include "clipboard/ClipboardMonitor.h"
#include "net/LanRoute.h"
#include "net/PeerRelay.h"

#include <algorithm>
#include <utility>

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QIcon>
#include <QIconEngine>
#include <QMenu>
#include <QPainter>
#include <QPaintEvent>
#include <QPlainTextEdit>
#include <QStyle>
#include <QToolButton>
#include <QVariantAnimation>
#include <QVBoxLayout>
#include <QWidget>

class ActiveToggle : public QCheckBox
{
public:
    explicit ActiveToggle(const QString& text, QWidget* parent = nullptr)
        : QCheckBox(text, parent)
        , slide_(new QVariantAnimation(this))
    {
        setObjectName(QStringLiteral("activeToggle"));
        slide_->setDuration(140);
        connect(slide_, &QVariantAnimation::valueChanged, this, [this](const QVariant& value) {
            knob_ = value.toReal();
            update();
        });
        connect(this, &QCheckBox::toggled, this, [this](bool on) {
            slide_->stop();
            slide_->setStartValue(knob_);
            slide_->setEndValue(on ? 1.0 : 0.0);
            slide_->start();
        });
    }

    QSize sizeHint() const override
    {
        const QSize textSize = fontMetrics().size(Qt::TextSingleLine, text());
        const int spacing = style()->pixelMetric(QStyle::PM_CheckBoxLabelSpacing, nullptr, this);
        return QSize(kTrackWidth + spacing + textSize.width(), std::max(kTrackHeight, textSize.height()));
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Qt::NoPen);

        const int y = (height() - kTrackHeight) / 2;
        const QRect track(0, y, kTrackWidth, kTrackHeight);
        painter.setBrush(palette().color(isChecked() ? QPalette::Highlight : QPalette::Mid));
        painter.drawRoundedRect(track, kTrackHeight / 2.0, kTrackHeight / 2.0);

        constexpr int kPad = 3;
        const qreal travel = kTrackWidth - kKnob - kPad * 2;
        const QRectF knob(track.left() + kPad + travel * knob_, track.top() + (kTrackHeight - kKnob) / 2.0, kKnob, kKnob);
        painter.setBrush(knobColor());
        painter.drawEllipse(knob);

        const int spacing = style()->pixelMetric(QStyle::PM_CheckBoxLabelSpacing, nullptr, this);
        painter.setPen(palette().color(QPalette::WindowText));
        painter.drawText(QRect(track.right() + spacing, 0, width() - track.right() - spacing, height()), Qt::AlignVCenter | Qt::AlignLeft, text());
    }

private:
    QColor knobColor() const
    {
        const QColor text = palette().color(QPalette::WindowText);
        if (text.lightness() > 160)
        {
            return text;
        }
        const QColor base = palette().color(QPalette::Base);
        if (base.lightness() > 160)
        {
            return base;
        }
        return QColor(255, 255, 255);
    }

    static constexpr int kTrackWidth = 36;
    static constexpr int kTrackHeight = 20;
    static constexpr int kKnob = 14;

    QVariantAnimation* slide_ = nullptr;
    qreal knob_ = 0;
};

namespace
{

class MenuIconEngine : public QIconEngine
{
public:
    QIconEngine* clone() const override
    {
        return new MenuIconEngine;
    }

    QPixmap pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) override
    {
        const qreal scale = qApp->devicePixelRatio();
        QPixmap image(size * scale);
        image.setDevicePixelRatio(scale);
        image.fill(Qt::transparent);
        QPainter painter(&image);
        paint(&painter, QRect(QPoint(0, 0), size), mode, state);
        return image;
    }

    void paint(QPainter* painter, const QRect& rect, QIcon::Mode, QIcon::State) override
    {
        painter->setRenderHint(QPainter::Antialiasing);
        painter->setPen(Qt::NoPen);
        painter->setBrush(QApplication::palette().color(QPalette::ButtonText));

        const qreal marginX = rect.width() * 0.16;
        const qreal barHeight = rect.height() * 0.14;
        const qreal gap = (rect.height() - barHeight * 3) / 4.0;
        qreal y = rect.top() + gap;
        for (int i = 0; i < 3; ++i)
        {
            painter->drawRoundedRect(QRectF(rect.left() + marginX, y, rect.width() - marginX * 2, barHeight), barHeight / 2.0, barHeight / 2.0);
            y += barHeight + gap;
        }
    }
};

}

MainWindow::MainWindow(ClipboardMonitor& monitor, PeerRelay& relay, Settings settings, QWidget* parent)
    : QMainWindow(parent)
    , relay_(relay)
    , settings_(std::move(settings))
{
    view = new QPlainTextEdit(this);
    view->setReadOnly(true);
    view->setPlainText(monitor.text());

    auto* active = new ActiveToggle(QStringLiteral("active"), this);
    auto* menu = new QMenu(this);
    menu->addAction(QStringLiteral("Actions"), this, [this] {
        openActions();
    });
    menu->addAction(QStringLiteral("Settings"), this, [this] {
        openSettings();
    });
    auto* menuButton = new QToolButton(this);
    menuButton->setIcon(QIcon(new MenuIconEngine));
    menuButton->setIconSize(QSize(22, 22));
    menuButton->setFixedSize(32, 32);
    menuButton->setAutoRaise(true);
    menuButton->setToolButtonStyle(Qt::ToolButtonIconOnly);
    menuButton->setToolTip(QStringLiteral("Menu"));
    connect(menuButton, &QToolButton::clicked, menuButton, [menuButton, menu] {
        menu->popup(menuButton->mapToGlobal(QPoint(0, menuButton->height())));
    });

    auto* top = new QHBoxLayout();
    top->addWidget(active, 0, Qt::AlignVCenter);
    top->addStretch(1);
    top->addWidget(menuButton, 0, Qt::AlignVCenter);

    auto* central = new QWidget(this);
    auto* layout = new QVBoxLayout(central);
    layout->addLayout(top);
    layout->addWidget(view, 1);
    setCentralWidget(central);
    setWindowTitle("NetworkClipboard");
    resize(480, 640);

    connect(&monitor, &ClipboardMonitor::textChanged, this, &MainWindow::onLocalText);
    connect(&relay_, &PeerRelay::clipReceived, this, &MainWindow::onRemoteClip);
    connect(active, &QCheckBox::toggled, this, [this, active](bool on) {
        relay_.setActive(on);
        if (on && !relay_.isActive()) {
            active->setChecked(false);
            return;
        }
        if (on) {
            showActiveWarnings();
        }
    });
    connect(&relay_, &PeerRelay::deactivated, active, [active] {
        active->setChecked(false);
    });

    onLocalText(monitor.text());
}

void MainWindow::openSettings()
{
    SettingsDialog dialog(settings_, relay_, this);
    dialog.exec();
}

void MainWindow::showActiveWarnings()
{
    if (LanRoute::localSubnetCaptured())
    {
        WarningLayout::popup(QStringLiteral("Local network route goes through a tunnel. Neighbors on the local network may be unavailable."), this);
    }
    if (settings_.key.isEmpty())
    {
        WarningLayout::popup(QStringLiteral("Encryption key is not set. Packets are sent unencrypted."), this);
    }
}

void MainWindow::openActions()
{
    if (!actions_)
    {
        actions_ = new ActionsDialog(relay_, this);
    }
    actions_->show();
    actions_->raise();
    actions_->activateWindow();
}

void MainWindow::onLocalText(const QString& text)
{
    view->setPlainText(text);
    if (!relay_.isActive()) {
        return;
    }
    if (text == suppress_) {
        suppress_.clear();
        return;
    }
    relay_.sendClip(text);
}

void MainWindow::onRemoteClip(const QString& text)
{
    if (QGuiApplication::clipboard()->text() == text) {
        view->setPlainText(text);
        return;
    }
    suppress_ = text;
    QGuiApplication::clipboard()->setText(text);
}
