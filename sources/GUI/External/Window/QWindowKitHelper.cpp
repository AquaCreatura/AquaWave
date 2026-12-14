#include "QWindowKitHelper.h"

#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>

QWindowKitHelper::QWindowKitHelper(QMainWindow* window)
    : QObject(window)
    , m_window(window)
{
    m_windowAgent = new QWK::WidgetWindowAgent(window);
    m_windowAgent->setup(window);
}

void QWindowKitHelper::setupTitleBar(QWidget* passed_bar)
{
    auto* titleBar = new QWidget(m_window);
    titleBar->setFixedHeight(40);

    auto* iconButton = new QPushButton((""), m_window);
    QIcon top_left_logo(":/buttons/button_images/AquaWave.png");
    iconButton->setIcon(top_left_logo);
    iconButton->setIconSize(QSize(25, 25));
    iconButton->setFixedSize(35, 35);


    auto* titleLabel = new QLabel(m_window->windowTitle(), m_window);
    titleLabel->setAlignment(Qt::AlignCenter);

    auto makeBtn = [&](const QString& text) {
        auto* btn = new QPushButton(text, m_window);
        btn->setMinimumSize(35, 35);
        btn->setStyleSheet("text-align: center;");
        return btn;
    };

    m_minButton = makeBtn(QStringLiteral("-"));
    m_maxButton = makeBtn(QStringLiteral("O"));
    m_closeButton = makeBtn(QStringLiteral("X"));

    auto* layout = new QHBoxLayout(titleBar);
    layout->setContentsMargins(8, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(iconButton);
    layout->addWidget(passed_bar);
    layout->addWidget(titleLabel, 1); // 1 означает, что лейбл будет растягиваться
    layout->addWidget(m_minButton);
    layout->addWidget(m_maxButton);
    layout->addWidget(m_closeButton);

    m_window->setMenuWidget(titleBar);

    m_windowAgent->setTitleBar(titleBar);
    m_windowAgent->setSystemButton(QWK::WindowAgentBase::WindowIcon, iconButton);
    m_windowAgent->setSystemButton(QWK::WindowAgentBase::Minimize, m_minButton);
    m_windowAgent->setSystemButton(QWK::WindowAgentBase::Maximize, m_maxButton);
    m_windowAgent->setSystemButton(QWK::WindowAgentBase::Close, m_closeButton);

    // Разрешаем клики и перетаскивание через менюбар
    m_windowAgent->setHitTestVisible(passed_bar, true);

    connect(m_minButton, &QPushButton::clicked, m_window, &QWidget::showMinimized);

    connect(m_maxButton, &QPushButton::clicked, m_window, [this]() {
        if (m_window->isMaximized()) {
            m_window->showNormal();
        }
        else {
            m_window->showMaximized();
        }
        });

    connect(m_closeButton, &QPushButton::clicked, m_window, &QWidget::close);
}
