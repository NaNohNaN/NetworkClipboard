#pragma once

#include <QDialog>
#include <QStringList>

class PeerRelay;
class QListWidget;

class ActionsDialog : public QDialog
{
    Q_OBJECT

public:
    explicit ActionsDialog(PeerRelay& relay, QWidget* parent = nullptr);

private:
    void showPeers(const QStringList& peers);

    PeerRelay& relay_;
    QListWidget* peers_ = nullptr;
};
