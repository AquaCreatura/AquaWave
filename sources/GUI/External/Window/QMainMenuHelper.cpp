#include "QMainMenuHelper.h"

#include "Utilities/ThemeManager.h"

#include <QMessageBox>

QMainMenuHelper::QMainMenuHelper(QMainWindow* mainWindow)
    : QObject(mainWindow)
    , m_mainWindow(mainWindow)
{
}

QMenuBar* QMainMenuHelper::createMenuBar(QWidget* parent)
{
    m_menuBar = new QMenuBar(parent);
    createActions();
    connectActions();
    return m_menuBar;
}

void QMainMenuHelper::createActions()
{
    m_fileMenu = m_menuBar->addMenu(tr("&File"));
    m_openAction = m_fileMenu->addAction(tr("&Open"));
    m_openAction->setShortcut(QKeySequence::Open);
    // No shortcut: Ctrl+S is already owned by the Spectral Viewer ("Save Precise
    // Selection"), so a menu shortcut here would fight it.
    m_saveAction = m_fileMenu->addAction(tr("&Save"));

    m_schemeAction = m_menuBar->addAction(QString::fromUtf8("\xD0\xA1\xD1\x85\xD0\xB5\xD0\xBC\xD0\xB0"));

    // Settings -> Theme (Light / Dark), mutually exclusive, reflects current theme.
    m_settingsMenu = m_menuBar->addMenu(tr("&Settings"));
    m_themeMenu = m_settingsMenu->addMenu(tr("&Theme"));
    m_themeGroup = new QActionGroup(this);
    m_lightThemeAction = m_themeMenu->addAction(tr("&Light"));
    m_darkThemeAction = m_themeMenu->addAction(tr("&Dark"));
    m_lightThemeAction->setCheckable(true);
    m_darkThemeAction->setCheckable(true);
    m_themeGroup->addAction(m_lightThemeAction);
    m_themeGroup->addAction(m_darkThemeAction);
    syncThemeChecks();

    m_helpMenu = m_menuBar->addMenu(tr("&Help"));
    m_hotKeysAction = m_helpMenu->addAction(tr("&Hot keys"));
    m_hotKeysAction->setShortcut(QKeySequence(Qt::Key_F1));
    m_contactUsAction = m_helpMenu->addAction(tr("&Contact us"));
}

void QMainMenuHelper::syncThemeChecks()
{
    const bool dark = aqua::ThemeManager::instance().isDark();
    m_darkThemeAction->setChecked(dark);
    m_lightThemeAction->setChecked(!dark);
}

void QMainMenuHelper::connectActions()
{
    connect(m_openAction, &QAction::triggered, this, &QMainMenuHelper::openFileRequested);
    connect(m_saveAction, &QAction::triggered, this, &QMainMenuHelper::saveSchemeRequested);
    connect(m_schemeAction, &QAction::triggered, this, &QMainMenuHelper::schemeRequested);
    connect(m_hotKeysAction, &QAction::triggered, this, &QMainMenuHelper::showHotKeys);
    connect(m_contactUsAction, &QAction::triggered, this, &QMainMenuHelper::showContactUs);

    connect(m_lightThemeAction, &QAction::triggered, this, []() {
        aqua::ThemeManager::instance().apply(aqua::Theme::Light);
    });
    connect(m_darkThemeAction, &QAction::triggered, this, []() {
        aqua::ThemeManager::instance().apply(aqua::Theme::Dark);
    });
}

void QMainMenuHelper::showHotKeys()
{
    QMessageBox::information(
        m_mainWindow,
        tr("Hot Keys"),
        tr(
            "<pre>"
            "Enter      - Zoom In\n"
            "Backspace  - Zoom Out\n"
            "Ctrl+T     - Change Time Domain\n"
            "Ctrl+S     - Save Precise Selection"
            "</pre>"
        )
    );
}

void QMainMenuHelper::showContactUs()
{
    QMessageBox::information(
        m_mainWindow,
        tr("Contact us"),
        tr(
            "<pre>"
            "e-mail : AquaCreatura@gmail.com\n"
            "tg     : @AquaCreatura\n"
            "Phone  : +7 (921) - 6453 - 763\n"
            "If you have any problems or ideas\n - send request in text view"
            "</pre>"
        )
    );
}
