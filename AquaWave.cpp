#include "AquaWave.h"

#include <QtWidgets/qmainwindow.h>
#include <QtWidgets/qmenubar.h>

#include "GUI/External/Window/QMainMenuHelper.h"
#include "GUI/External/Window/QWindowKitHelper.h"

AquaWave::AquaWave(QWidget* parent, const QString& file_path)
    : MainAquaWindow(parent, file_path)
{
    setWindowTitle(tr("AquaWave v.3.0.2"));

    QMenuBar* menu_bar = m_menuHelper->menuBar();

    auto* window_kit_helper = new QWindowKitHelper(this);
    window_kit_helper->setupTitleBar(menu_bar);
}
