#pragma once

#include "MainAquaWindow.h"

class AquaWave : public MainAquaWindow
{
    Q_OBJECT

public:
    explicit AquaWave(QWidget* parent = nullptr, const QString& file_path = QString());
};
