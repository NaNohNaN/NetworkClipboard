#pragma once

#include <QDialog>
#include <QString>

class WarningLayout : public QDialog
{
    Q_OBJECT

public:
    explicit WarningLayout(const QString& text, QWidget* parent = nullptr);

    static void popup(const QString& text, QWidget* parent);
};
