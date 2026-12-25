#include "QMainMenuHelper.h"

#include "Utilities/ThemeManager.h"
#include "Utilities/ImageQualityManager.h"

#include <QButtonGroup>
#include <QComboBox>
#include <QDialog>
#include <QFont>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QRadioButton>
#include <QStackedWidget>
#include <QVBoxLayout>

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

    m_settingsAction = m_menuBar->addAction(tr("&Settings"));

    m_helpMenu = m_menuBar->addMenu(tr("&Help"));
    m_hotKeysAction = m_helpMenu->addAction(tr("&Hot keys"));
    m_hotKeysAction->setShortcut(QKeySequence(Qt::Key_F1));
    m_contactUsAction = m_helpMenu->addAction(tr("&Contact us"));
}

void QMainMenuHelper::connectActions()
{
    connect(m_openAction, &QAction::triggered, this, &QMainMenuHelper::openFileRequested);
    connect(m_saveAction, &QAction::triggered, this, &QMainMenuHelper::saveSchemeRequested);
    connect(m_schemeAction, &QAction::triggered, this, &QMainMenuHelper::schemeRequested);
    connect(m_settingsAction, &QAction::triggered, this, &QMainMenuHelper::showSettings);
    connect(m_hotKeysAction, &QAction::triggered, this, &QMainMenuHelper::showHotKeys);
    connect(m_contactUsAction, &QAction::triggered, this, &QMainMenuHelper::showContactUs);
}

void QMainMenuHelper::showSettings()
{
    if (m_settingsDialog)
    {
        m_settingsDialog->show();
        m_settingsDialog->raise();
        m_settingsDialog->activateWindow();
        return;
    }

    auto* dlg = new QDialog(m_mainWindow);
    dlg->setWindowTitle(tr("Settings"));
    // Диалог живёт до конца приложения и просто скрывается при закрытии:
    // пересоздание с WA_DeleteOnClose + QPointer падало при повторном открытии.
    dlg->resize(560, 360);
    m_settingsDialog = dlg;

    auto* root = new QHBoxLayout(dlg);
    auto* sections = new QListWidget(dlg);
    sections->setFixedWidth(150);
    sections->addItem(tr("Visualising"));
    auto* stack = new QStackedWidget(dlg);
    root->addWidget(sections);
    root->addWidget(stack, 1);

    auto* page = new QWidget(stack);
    auto* page_layout = new QVBoxLayout(page);
    auto* title = new QLabel(tr("Visualising"), page);
    QFont title_font = title->font();
    title_font.setBold(true);
    title->setFont(title_font);
    page_layout->addWidget(title);

    auto* form = new QFormLayout();

    auto* theme_row = new QWidget(page);
    auto* theme_layout = new QHBoxLayout(theme_row);
    theme_layout->setContentsMargins(0, 0, 0, 0);
    auto* dark_button = new QRadioButton(tr("Dark"), theme_row);
    auto* light_button = new QRadioButton(tr("Light"), theme_row);
    auto* theme_group = new QButtonGroup(theme_row);
    theme_group->addButton(dark_button);
    theme_group->addButton(light_button);
    theme_layout->addWidget(dark_button);
    theme_layout->addWidget(light_button);
    theme_layout->addStretch();
    form->addRow(tr("Theme"), theme_row);

    auto* quality_box = new QComboBox(page);
    quality_box->addItem(tr("Very low (512 x 128)"), int(aqua::ImageQuality::VeryLow));
    quality_box->addItem(tr("Low (1024 x 256)"), int(aqua::ImageQuality::Low));
    quality_box->addItem(tr("Medium (2048 x 512)"), int(aqua::ImageQuality::Medium));
    quality_box->addItem(tr("High (4096 x 1024)"), int(aqua::ImageQuality::High));
    quality_box->addItem(tr("Ultra (8192 x 2048)"), int(aqua::ImageQuality::Ultra));
    form->addRow(tr("Image quality"), quality_box);

    page_layout->addLayout(form);
    page_layout->addStretch();
    stack->addWidget(page);
    connect(sections, &QListWidget::currentRowChanged, stack, &QStackedWidget::setCurrentIndex);
    sections->setCurrentRow(0);

    const bool dark = aqua::ThemeManager::instance().isDark();
    dark_button->setChecked(dark);
    light_button->setChecked(!dark);
    const int quality_index = quality_box->findData(int(aqua::ImageQualityManager::instance().current()));
    if (quality_index >= 0)
        quality_box->setCurrentIndex(quality_index);

    connect(dark_button, &QRadioButton::toggled, dlg, [](bool checked) {
        if (checked) aqua::ThemeManager::instance().apply(aqua::Theme::Dark);
    });
    connect(light_button, &QRadioButton::toggled, dlg, [](bool checked) {
        if (checked) aqua::ThemeManager::instance().apply(aqua::Theme::Light);
    });
    connect(quality_box, QOverload<int>::of(&QComboBox::currentIndexChanged), dlg, [quality_box](int index) {
        aqua::ImageQualityManager::instance().apply(static_cast<aqua::ImageQuality>(quality_box->itemData(index).toInt()));
    });

    dlg->show();
    dlg->raise();
    dlg->activateWindow();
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
