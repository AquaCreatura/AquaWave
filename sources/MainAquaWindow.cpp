#include "MainAquaWindow.h"

#include <QtWidgets/qapplication.h>
#include <QtCore/qdir.h>
#include <QtCore/qfile.h>
#include <QtWidgets/qlabel.h>
#include <QtWidgets/qgridlayout.h>
#include <QtWidgets/qboxlayout.h>
#include <QtWidgets/qplaintextedit.h>
#include <QtWidgets/qscrollbar.h>
#include <QtWidgets/qdialog.h>
#include <QtWidgets/qdialogbuttonbox.h>
#include <QtWidgets/qpushbutton.h>

#include "GUI/External/Window/QMainMenuHelper.h"
#include "GUI/External/Window/image_shower.h"
#include "Utilities/qt_utility.h"
#include "Utilities/ThemeManager.h"
#include "Utilities/ImageQualityManager.h"
#include "Utilities/StatusCenter.h"
#include "Utilities/Logger.h"
#include "Arks/Interfaces/ark_interface.h"

MainAquaWindow::MainAquaWindow(QWidget* parent, const QString& file_path)
    : QMainWindow(parent)
    , m_scheme(&m_storage, this)
{
    ui.setupUi(this);

    auto* m_splash_ = new PreviewLogoShower(this,
        ":/AquaWave/sources/GUI/External/BaseImages/AquaWaveBG.jpg",
        0, 3000);

    m_splash_->show();
    QApplication::processEvents();

    setWindowIcon(QIcon(":/AquaWave/sources/GUI/External/icons/AquaWave.ico"));

    m_menuHelper = new QMainMenuHelper(this);
    m_menuHelper->createMenuBar(this);

    // Global theme (persisted user choice) is owned by ThemeManager. Passing
    // `this` makes ThemeManager drop the listener when this window is destroyed.
    aqua::ThemeManager::instance().addListener(this, [this](aqua::Theme) { RefreshTabIcons(); });
    aqua::ThemeManager::instance().applySaved();
    aqua::ImageQualityManager::instance().applySaved();

    connect(ui.main_tab_widget, &QTabWidget::currentChanged, this, [this](int) {
        ApplyTabState();
    });

    connect(&m_scheme, &scheme::AquaScheme::NodeAdded, this, &MainAquaWindow::OnNodeAdded);
    connect(&m_scheme, &scheme::AquaScheme::NodeRemoved, this, &MainAquaWindow::OnNodeRemoved);
    connect(&m_scheme, &scheme::AquaScheme::NodeActivationRequested,
            this, &MainAquaWindow::OnNodeActivationRequested);
    connect(&m_scheme, &scheme::AquaScheme::NodeInfoChanged,
            this, &MainAquaWindow::OnNodeInfoChanged);

    connect(m_menuHelper, &QMainMenuHelper::openFileRequested,
            this, &MainAquaWindow::OnOpenFileRequested);
    connect(m_menuHelper, &QMainMenuHelper::saveSchemeRequested,
            this, &MainAquaWindow::OnSaveSchemeRequested);
    connect(m_menuHelper, &QMainMenuHelper::schemeRequested,
            this, &MainAquaWindow::OnSchemeRequested);

    // Opening a file from the command line must not touch the scheme the user
    // was working with: build a fresh, unsaved one instead of restoring the
    // remembered scheme.
    if (file_path.isEmpty())
        m_scheme.Initialize();
    else
        m_scheme.NewFileScheme();

    SetSourceFileName(file_path);

    SetupStatusBar();
    aqua::StatusCenter::Instance().Status("app", "AquaWave started");

    this->show();
    m_splash_->hideWhenReady();
}

MainAquaWindow::~MainAquaWindow()
{
}

void MainAquaWindow::closeEvent(QCloseEvent* event)
{
    // Закрытие главного окна не отдаём Qt: его штатный путь (закрыть окно,
    // затем каскадом закрыть детей) портит кучу при открытом втором окне -
    // процесс падал на выходе с 0xC0000374, причём стабильно и только если
    // окно логов вообще открывалось. Прячем окно и выходим явно: тогда все
    // виджеты доживают до обычного разрушения.
    event->ignore();
    hide();
    QCoreApplication::quit();
}

// A right-aligned, clickable status line docked at the bottom of the central
// grid. It reflects the live StatusCenter summary and opens the full history.
static QString FormatStatusLink(const QString& summary);

void MainAquaWindow::SetupStatusBar()
{
    auto* grid = qobject_cast<QGridLayout*>(ui.centralWidget->layout());
    if (!grid)
        return;

    m_status_label = new QLabel(ui.centralWidget);
	m_status_label->setMaximumHeight(24);
    m_status_label->setTextFormat(Qt::RichText);
    m_status_label->setText(FormatStatusLink(aqua::StatusCenter::Instance().Summary()));
    m_status_label->setCursor(Qt::PointingHandCursor);
	
    m_status_label->setStyleSheet("padding: 2px 8px; background: transparent;");
    // Bottom row, right-aligned. Row 1 holds the tab widget.
    grid->addWidget(m_status_label, 2, 0, Qt::AlignRight | Qt::AlignVCenter);

    // A rich-text link makes the whole label clickable via linkActivated.
    connect(m_status_label, &QLabel::linkActivated, this, &MainAquaWindow::OnStatusClicked);

    connect(&aqua::StatusCenter::Instance(), &aqua::StatusCenter::SummaryChanged,
            this, &MainAquaWindow::OnStatusSummary);
}

// Wrap the plain summary in an underline-free link so a click opens the window.
static QString FormatStatusLink(const QString& summary)
{
    if (summary.isEmpty())
        return QString();
    return QString("<a href=\"open\" style=\"color:#9aa0a6;text-decoration:none;\">%1</a>")
        .arg(summary.toHtmlEscaped());
}

void MainAquaWindow::OnStatusSummary(const QString& summary)
{
    // Only the corner line is driven by the summary signal; the status window is
    // fed directly by StatusAppended (see OnStatusClicked), so we must not touch
    // the view here or every entry would be appended twice.
    if (m_status_label)
        m_status_label->setText(FormatStatusLink(summary));
}

void MainAquaWindow::OnStatusClicked()
{
    // A single reusable, NON-MODAL window (prompt 10.4): opening it must not block
    // the main application. Re-clicking the status line reuses (and raises) the
    // existing window instead of stacking duplicates. A hidden window is shown
    // again; the window itself lives until the application shuts down.
    //
    // Раньше окно удалялось на закрытие (WA_DeleteOnClose) - и это тоже валило
    // выход порчей кучи: окно с содержимым, умершее отдельно от главного, Qt
    // переживает плохо. Теперь закрытие - только hide(), а удаление одно, в
    // деструкторе главного окна, вместе со всеми детьми.
    if (m_status_dialog)
    {
        m_status_dialog->show();
        m_status_dialog->raise();
        m_status_dialog->activateWindow();
        return;
    }

    auto* dlg = new QDialog(this);
    dlg->setWindowTitle(tr("Status log"));
    dlg->resize(640, 420);
    m_status_dialog = dlg;

    auto* view = new QPlainTextEdit(dlg);
    view->setReadOnly(true);
    view->setLineWrapMode(QPlainTextEdit::NoWrap);
    for (const auto& e : aqua::StatusCenter::Instance().History())
        view->appendPlainText(e.ToString());

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, dlg);
    auto* layout = new QVBoxLayout(dlg);
    layout->addWidget(view);
    layout->addWidget(buttons);

    // Live tail: the window appends each new status directly. `view` is the
    // connection receiver, so it auto-disconnects when the dialog is destroyed.
    connect(&aqua::StatusCenter::Instance(), &aqua::StatusCenter::StatusAppended,
            view, [view](const aqua::StatusEntry& e) {
                view->appendPlainText(e.ToString());
                view->verticalScrollBar()->setValue(view->verticalScrollBar()->maximum());
            });
    connect(buttons, &QDialogButtonBox::rejected, dlg, &QWidget::hide);
    dlg->show();
}

void MainAquaWindow::OnNodeAdded(const QString& node_id)
{
    const ShipEntry* entry = m_storage.Get(scheme::ToStdString(node_id));
    if (!entry || !entry->ark)
        return;

    QPointer<QWidget> widget_pointer = ShipBuilder::GetWindow(entry->ark);
    if (!widget_pointer)
        return;

    QWidget* widget = widget_pointer.data();

    const scheme::SchemeNode* node = m_scheme.GetGraph().FindNode(scheme::ToStdString(node_id));
    const QString title = node
            ? scheme::ToQString(node->title)
            : node_id;
    const QString icon_path = node ? scheme::ToQString(node->icon_path) : QString();

    switch (entry->presentation)
    {
    case scheme::ShipPresentation::kWindow:
        AddPage(node_id, widget,
            { widget, [ark = entry->ark](auto dove) { ark->PostDove(dove); }, title, icon_path });
        break;
    case scheme::ShipPresentation::kDialog:
        m_dialog_widget = widget;
        m_dialog_node_id = node_id;
        break;
    default:
        break;
    }
}

void MainAquaWindow::OnNodeRemoved(const QString& node_id)
{
    RemovePage(node_id);

    if (!m_dialog_node_id.isEmpty() && m_dialog_node_id == node_id)
    {
        m_dialog_widget = nullptr;
        m_dialog_node_id.clear();
    }
}

void MainAquaWindow::OnNodeInfoChanged(const QString& node_id)
{
    // Node identity changed at runtime (e.g. File Source -> SDR Immitator):
    // retitle/re-icon the hosting tab from the live graph state.
    auto it = m_pages.find(node_id);
    if (it == m_pages.end() || !it->second.widget)
        return;

    const scheme::SchemeNode* node = m_scheme.GetGraph().FindNode(scheme::ToStdString(node_id));
    if (!node)
        return;

    it->second.title = scheme::ToQString(node->title);
    it->second.icon_path = scheme::ToQString(node->icon_path);

    const int index = ui.main_tab_widget->indexOf(it->second.widget);
    if (index >= 0)
    {
        ui.main_tab_widget->setTabText(index, it->second.title);
        RefreshTabIcons();
    }
}

void MainAquaWindow::OnNodeActivationRequested(const QString& node_id)
{
    auto it = m_pages.find(node_id);
    if (it == m_pages.end() || !it->second.widget)
        return;

    ui.main_tab_widget->setCurrentWidget(it->second.widget);
    it->second.widget->raise();
    it->second.widget->activateWindow();
}

void MainAquaWindow::OnOpenFileRequested()
{
    // Prompt 8.1: reuse a suitable File Source that already exists in the CURRENT
    // scheme instead of rebuilding it, so its settings and every connection
    // survive. Only when the current scheme has no file source do we fall back to
    // the standard "build a fresh file scheme" scenario.
    const QString existing = m_scheme.FindFileSourceNodeId();
    if (!existing.isEmpty())
    {
        aqua::StatusCenter::Instance().Status("FileOpen",
            QStringLiteral("Reusing existing File Source '%1'").arg(existing));
        // ConfigureNode opens the File Source dialog (the existing load path); on
        // OK the node re-reads the file, re-negotiates its DSP + SweepManager and
        // keeps all connections (prompt 8.3).
        m_scheme.ConfigureNode(existing);
        return;
    }

    // No file source in the current scheme: build the standard (transient) file
    // scheme and open its source dialog.
    aqua::StatusCenter::Instance().Status("FileOpen",
        "No File Source in scheme - building the default file scheme");
    m_scheme.NewFileScheme();

    for (const auto& node_id : m_storage.GetAllIds())
    {
        const ShipEntry* entry = m_storage.Get(node_id);
        if (entry && entry->type == aqua::kFileSource)
        {
            m_scheme.ConfigureNode(scheme::ToQString(node_id));
            break;
        }
    }
}

void MainAquaWindow::OnSchemeRequested()
{
    m_scheme.ShowWindow();
}

// File -> Save: same action as the scheme window's Save button. Persists the current
// scheme to its path, or (when it has none yet) asks for a path and creates the file.
void MainAquaWindow::OnSaveSchemeRequested()
{
    m_scheme.SaveInteractive();
}

void MainAquaWindow::AddPage(const QString& node_id, QWidget* widget, const Page& page)
{
    if (!page.widget || m_pages.count(node_id))
        return;

    m_pages[node_id] = page;

    const QString themed = aqua::ThemeManager::instance().themedIcon(page.icon_path);
    QIcon icon = buildButtonIcon(themed, themed, themed, themed, themed);
    ui.main_tab_widget->addTab(widget, icon, page.title);

    ApplyTabState();
}

void MainAquaWindow::RemovePage(const QString& node_id)
{
    auto it = m_pages.find(node_id);
    if (it == m_pages.end())
        return;

    const int index = ui.main_tab_widget->indexOf(it->second.widget);
    if (index >= 0)
        ui.main_tab_widget->removeTab(index);

    m_pages.erase(it);
    ApplyTabState();
}

void MainAquaWindow::ApplyTabState()
{
    QWidget* current = ui.main_tab_widget->currentWidget();
    for (auto& page : m_pages)
    {
        auto dove = std::make_shared<aqua::DoveParrent>(
            (page.second.widget == current) ? aqua::DoveParrent::kActivate
                                           : aqua::DoveParrent::kDeactivate);
        if (page.second.post_dove)
            page.second.post_dove(dove);
    }
}

void MainAquaWindow::RefreshTabIcons()
{
    for (auto& node_page : m_pages)
    {
        Page& page = node_page.second;
        const int index = ui.main_tab_widget->indexOf(page.widget);
        if (index < 0)
            continue;
        const QString themed = aqua::ThemeManager::instance().themedIcon(page.icon_path);
        ui.main_tab_widget->setTabIcon(index, buildButtonIcon(themed, themed, themed, themed, themed));
    }
}

void MainAquaWindow::SetSourceFileName(const QString& file_path)
{
    if (file_path.isEmpty())
        return;

    // Reuse the scheme's file source (found deterministically by the graph, so an
    // SDR-mode node is matched too), feeding it the command-line file.
    const QString fs_id = m_scheme.FindFileSourceNodeId();
    if (!fs_id.isEmpty())
    {
        const ShipEntry* entry = m_storage.Get(scheme::ToStdString(fs_id));
        if (entry && entry->ark)
        {
            QJsonObject settings;
            settings.insert(QStringLiteral("file_name"), file_path);
            entry->ark->SetSettings(settings);
            aqua::StatusCenter::Instance().Status("FileOpen",
                QStringLiteral("Loaded command-line file into '%1'").arg(fs_id));
        }
    }

    // Intentionally not saved: the scheme built for this file stays unsaved
    // until the user explicitly saves it from the scheme window.
}

