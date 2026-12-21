#pragma once

#include <QtWidgets/qmainwindow.h>
#include <QtCore/qpointer.h>
#include <QtCore/qpointer.h>

#include "ui_AquaWave.h"
#include "Scheme/AquaScheme.h"
#include "Scheme/ShipStorage.h"

#include <functional>
#include <unordered_map>

class QCloseEvent;
class QWindowKitHelper;
class QMainMenuHelper;
class QLabel;
class QPlainTextEdit;
class QDialog;

class MainAquaWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainAquaWindow(QWidget* parent = nullptr, const QString& file_path = QString());
    ~MainAquaWindow() override;

public slots:
    void OnNodeAdded(const QString& node_id);
    void OnNodeRemoved(const QString& node_id);
    void OnNodeActivationRequested(const QString& node_id);
    void OnNodeInfoChanged(const QString& node_id);
    void OnOpenFileRequested();
    void OnSaveSchemeRequested();
    void OnSchemeRequested();

protected:
    QMainMenuHelper* m_menuHelper = nullptr;

    // Закрытие главного окна: прячем окно и выходим явно (штатный путь Qt
    // портит кучу, если открыто второе окно вроде лога статуса).
    void closeEvent(QCloseEvent* event) override;

private:
    struct Page {
        QWidget* widget = nullptr;
        std::function<void(std::shared_ptr<aqua::DoveParrent>)> post_dove;
        QString title;
        QString icon_path;
    };

    void AddPage(const QString& node_id, QWidget* widget, const Page& page);
    void RemovePage(const QString& node_id);
    void ApplyTabState();
    void RefreshTabIcons();
    void SetSourceFileName(const QString& file_path);

    // Bottom-right live status line + the window it opens.
    void SetupStatusBar();
    void OnStatusSummary(const QString& summary);
    void OnStatusClicked();

    ShipStorage m_storage;
    scheme::AquaScheme m_scheme;
    Ui::AquaWaveWindow  ui;

    QWidget*  m_dialog_widget = nullptr;
    QString   m_dialog_node_id;
    std::unordered_map<QString, Page> m_pages;

    QLabel*        m_status_label = nullptr;
    // Non-modal status window; reused while open, self-destructs on close.
    QPointer<QDialog> m_status_dialog;
};
