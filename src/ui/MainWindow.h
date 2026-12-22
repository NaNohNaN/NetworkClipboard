#pragma once

#include "settings/Settings.h"

#include <QMainWindow>
#include <QString>

class ActionsDialog;
class ClipboardMonitor;
class PeerRelay;
class QPlainTextEdit;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(ClipboardMonitor& monitor, PeerRelay& relay, Settings settings, QWidget* parent = nullptr);

private:
    void onLocalText(const QString& text);
    void onRemoteClip(const QString& text);
    void openSettings();
    void openActions();
    void showActiveWarnings();

    PeerRelay& relay_;
    Settings settings_;
    ActionsDialog* actions_ = nullptr;
    QPlainTextEdit* view = nullptr;
    QString suppress_;
};
