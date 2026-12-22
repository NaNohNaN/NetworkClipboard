#pragma once

#include <QDialog>

#include "settings/Settings.h"

class PeerRelay;
class QCloseEvent;
class QLineEdit;
class QSpinBox;
class QToolButton;

class SettingsDialog : public QDialog
{
    Q_OBJECT

public:
    SettingsDialog(Settings& settings, PeerRelay& relay, QWidget* parent = nullptr);

protected:
    void closeEvent(QCloseEvent* event) override;
    void reject() override;

private:
    enum class CloseChoice
    {
        Stay,
        Save,
        Discard,
    };

    bool dirty() const;
    bool saveToFile();
    bool confirmClose();
    CloseChoice askClose();
    void toggleKeyVisible();

    Settings& settings_;
    PeerRelay& relay_;
    QLineEdit* keyEdit = nullptr;
    QSpinBox* portEdit = nullptr;
    QToolButton* eyeButton = nullptr;
    QString savedKey_;
    quint16 savedPort_ = Settings::kDefaultPort;
    bool closing_ = false;
};
