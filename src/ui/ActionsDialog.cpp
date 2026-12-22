#include "ActionsDialog.h"

#include "net/PeerRelay.h"

#include <QHBoxLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QVBoxLayout>

ActionsDialog::ActionsDialog(PeerRelay& relay, QWidget* parent)
    : QDialog(parent)
    , relay_(relay)
{
    auto* peersTab = new QPushButton(QStringLiteral("Peers"), this);
    peersTab->setFlat(true);
    peersTab->setStyleSheet(QStringLiteral(
        "QPushButton { border: none; border-bottom: 2px solid palette(highlight);"
        " padding: 8px 12px; background: transparent; color: palette(window-text); }"));

    auto* tabs = new QHBoxLayout();
    tabs->setContentsMargins(0, 0, 0, 0);
    tabs->addWidget(peersTab, 0, Qt::AlignLeft);
    tabs->addStretch(1);

    peers_ = new QListWidget(this);
    showPeers(relay_.peers());

    auto* host = new QLineEdit(this);
    host->setPlaceholderText(QStringLiteral("Leave empty for broadcast"));
    auto* add = new QPushButton(QStringLiteral("Add Peer"), this);
    auto* addRow = new QHBoxLayout();
    addRow->addWidget(host, 1);
    addRow->addWidget(add);

    auto* layout = new QVBoxLayout(this);
    layout->addLayout(tabs);
    layout->addWidget(peers_, 1);
    layout->addLayout(addRow);

    setWindowTitle(QStringLiteral("Actions"));
    resize(420, 360);

    connect(&relay_, &PeerRelay::peersChanged, this, [this](const QStringList& peers) {
        showPeers(peers);
    });
    const auto send = [this, host] {
        relay_.sendPingTo(host->text());
    };
    connect(add, &QPushButton::clicked, this, send);
    connect(host, &QLineEdit::returnPressed, this, send);
}

void ActionsDialog::showPeers(const QStringList& peers)
{
    peers_->clear();
    peers_->addItems(peers);
}
