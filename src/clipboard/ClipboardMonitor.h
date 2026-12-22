#pragma once

#include <QObject>
#include <QString>

class ClipboardMonitor : public QObject
{
    Q_OBJECT

public:
    explicit ClipboardMonitor(QObject* parent = nullptr);

    QString text() const;

signals:
    void textChanged(const QString& text);

private slots:
    void onClipboardChanged();
};
