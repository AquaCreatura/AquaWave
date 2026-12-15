#pragma once

#include <QAction>
#include <QActionGroup>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QObject>

class QMainMenuHelper : public QObject
{
    Q_OBJECT

public:
    explicit QMainMenuHelper(QMainWindow* mainWindow);
    ~QMainMenuHelper() override = default;

    QMenuBar* createMenuBar(QWidget* parent = nullptr);
    QMenuBar* menuBar() const { return m_menuBar; }

signals:
    void openFileRequested();
    void saveSchemeRequested();
    void schemeRequested();

private:
    QMainWindow* m_mainWindow = nullptr;
    QMenuBar* m_menuBar = nullptr;
    QMenu* m_fileMenu = nullptr;
    QMenu* m_settingsMenu = nullptr;
    QMenu* m_themeMenu = nullptr;
    QMenu* m_helpMenu = nullptr;
    QAction* m_openAction = nullptr;
    QAction* m_saveAction = nullptr;
    QAction* m_schemeAction = nullptr;
    QAction* m_lightThemeAction = nullptr;
    QAction* m_darkThemeAction = nullptr;
    QActionGroup* m_themeGroup = nullptr;
    QAction* m_hotKeysAction = nullptr;
    QAction* m_contactUsAction = nullptr;

    void createActions();
    void connectActions();
    void syncThemeChecks();

    void showHotKeys();
    void showContactUs();
};
