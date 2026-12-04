#pragma once

#include <QAction>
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
    void schemeRequested();

private:
    QMainWindow* m_mainWindow = nullptr;
    QMenuBar* m_menuBar = nullptr;
    QMenu* m_fileMenu = nullptr;
    QMenu* m_helpMenu = nullptr;
    QAction* m_openAction = nullptr;
    QAction* m_schemeAction = nullptr;
    QAction* m_hotKeysAction = nullptr;
    QAction* m_contactUsAction = nullptr;

    void createActions();
    void connectActions();

    void showHotKeys();
    void showContactUs();
};
