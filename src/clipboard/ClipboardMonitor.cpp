#include "ClipboardMonitor.h"

#include <QClipboard>
#include <QGuiApplication>

ClipboardMonitor::ClipboardMonitor(QObject* parent)
    : QObject(parent)
{
    auto* clipboard = QGuiApplication::clipboard();
    connect(clipboard, &QClipboard::dataChanged,
            this, &ClipboardMonitor::onClipboardChanged);
    onClipboardChanged();
}

QString ClipboardMonitor::text() const
{
    return QGuiApplication::clipboard()->text();
}

void ClipboardMonitor::onClipboardChanged()
{
    emit textChanged(text());
}
