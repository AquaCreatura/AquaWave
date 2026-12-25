#pragma once

#include <QAction>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QObject>
#include <QPointer>

class QDialog;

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
    QMenu* m_helpMenu = nullptr;
    QAction* m_openAction = nullptr;
    QAction* m_saveAction = nullptr;
    QAction* m_schemeAction = nullptr;
    QAction* m_settingsAction = nullptr;
    QAction* m_hotKeysAction = nullptr;
    QAction* m_contactUsAction = nullptr;
    QPointer<QDialog> m_settingsDialog;

    void createActions();
    void connectActions();

    void showSettings();
    void showHotKeys();
    void showContactUs();
};
