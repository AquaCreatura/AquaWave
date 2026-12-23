#include "spectral_viewer_window.h"

#include "GUI/Charts/ChartInterface.h"
#include "Arks/Interfaces/special_defs/spectral_viewer_defs.h"
#include "Utilities/parse_tools.h"
#include "Utilities/ThemeManager.h"

#include <qshortcut.h>
#include <qtimer.h>
#include <QPointer>
#include <QPushButton>

using namespace spectral_viewer;

SpectralViewerWindow::SpectralViewerWindow()
{
    ui_.setupUi(this);
    SetupSideMenu();
    SetupButtons();

    connect(ui_.fft_order_combobox, QOverload<int>::of(&QComboBox::currentIndexChanged),
        this, [this](int index) {
            requested_fft_order_ = -1;
            emit FftChangeNeed(ui_.fft_order_combobox->itemData(index).toInt());
        });

    // Смена активной нижней вкладки — рассылаем PostDove.
    connect(ui_.main_down_part, &QStackedWidget::currentChanged, this, [this](int) {
        QWidget* curr = ui_.main_down_part->currentWidget();
        if (curr == active_down_widget_)
            return;

        for (auto& [type, entry] : chart_entries_) {
            if (!entry.ark)
                continue;
            if (entry.widget == curr)
                entry.ark->PostDove(std::make_shared<aqua::DoveParrent>(
                    aqua::DoveParrent::kActivate));
            else if (entry.widget == active_down_widget_)
                entry.ark->PostDove(std::make_shared<aqua::DoveParrent>(
                    aqua::DoveParrent::kDeactivate));
        }
        active_down_widget_ = curr;
        });

    auto* saveShortcut = new QShortcut(QKeySequence(Qt::CTRL + Qt::Key_S), this);
    connect(saveShortcut, &QShortcut::activated, this, &SpectralViewerWindow::RecordSelectionNeed);

    UpdateFFtCombobox(21, 10);
    {
        const int totalHeight = ui_.main_splitter->height();
        ui_.main_splitter->setSizes({ totalHeight / 2, totalHeight / 2 });
    }
}

void SpectralViewerWindow::SetupButtons()
{
    side_buttons_ = new QButtonGroup(this);
    side_buttons_->setExclusive(true);

    buttons_[kStaticSpg] = ui_.spectrgoram_side_pushbutton;
    buttons_[kAnalyzer] = ui_.analysis_side_pushbutton;

    for (auto& [type, button] : buttons_)
        side_buttons_->addButton(button);

    connect(side_buttons_, QOverload<int>::of(&QButtonGroup::buttonClicked), this, [this](int id) {
            ChartType type = static_cast<ChartType>(id);
            // The band button is registered under kStaticSpg but follows the source
            // kind: it opens the Waterfall for an SDR source, the Spectrogram for a
            // file source (mutually exclusive).
            if (type == kStaticSpg)
                type = band_chart_;
            SwitchTo(type);
    });

    // id в группе = значение ChartType — так проще связать клик с типом.
    for (auto& [type, button] : buttons_)
        side_buttons_->setId(button, static_cast<int>(type));

    ui_.spectrgoram_side_pushbutton->setChecked(true);
}

void SpectralViewerWindow::SwitchTo(ChartType type)
{
    auto it = chart_entries_.find(type);
    if (it == chart_entries_.end() || !it->second.widget)
        return;

    ui_.main_down_part->setCurrentWidget(it->second.widget);

    // The single band button covers both the static spectrogram and the waterfall.
    const ChartType btn_type = (type == kWaterfall || type == kStaticSpg) ? kStaticSpg : type;
    if (auto bit = buttons_.find(btn_type); bit != buttons_.end())
        bit->second->setChecked(true);
}

QString SpectralViewerWindow::BandChartLabel() const
{
    return band_chart_ == kWaterfall ? tr("Waterfall") : tr("Spectrogram");
}

void SpectralViewerWindow::SetSdrMode(bool is_sdr)
{
    band_chart_ = is_sdr ? kWaterfall : kStaticSpg;

    // Re-purpose the single band button: only one of Spectrogram / Waterfall is
    // ever visible, matching the connected source kind.
    auto* btn = ui_.spectrgoram_side_pushbutton;
    btn->setText(side_menu_expanded_ ? BandChartLabel() : QString());
    btn->setToolTip(BandChartLabel());

    SwitchTo(band_chart_);
}

void SpectralViewerWindow::SetupSideMenu()
{
    // Theme-aware side icons; re-applied live on theme change (guarded against
    // this window being destroyed first).
    ApplySideThemeIcons();

    ui_.extend_frame_button->setIconSize(QSize(20, 20));
    ui_.spectrgoram_side_pushbutton->setIconSize(QSize(20, 20));
    ui_.analysis_side_pushbutton->setIconSize(QSize(20, 20));

    QPointer<SpectralViewerWindow> self(this);
    aqua::ThemeManager::instance().addListener(this, [self](aqua::Theme) { if (self) self->ApplySideThemeIcons(); });

    ui_.verticalFrame->installEventFilter(this);

    hover_timer_ = new QTimer(this);
    hover_timer_->setSingleShot(true);
    hover_timer_->setInterval(300);
    connect(hover_timer_, &QTimer::timeout, this, [this]() {
        if (!side_menu_expanded_) {
            hover_expand_active_ = true;
            SetMenuExpanded(true);
        }
        });

    connect(ui_.extend_frame_button, &QPushButton::clicked, this, [this]() {
        hover_expand_active_ = false;
        SetMenuExpanded(ui_.extend_frame_button->isChecked());
        });

    // Стартуем свёрнутыми без анимации.
    ui_.verticalFrame->setMinimumWidth(kCollapsedWidth);
    ui_.verticalFrame->setMaximumWidth(kCollapsedWidth);
    ui_.spectrgoram_side_pushbutton->setText(QString());
    ui_.analysis_side_pushbutton->setText(QString());
}

void SpectralViewerWindow::ApplySideThemeIcons()
{
    auto& tm = aqua::ThemeManager::instance();
    ui_.extend_frame_button->setIcon(QIcon(tm.themedIcon(":/buttons/button_images/horizontal_extended.png")));
    ui_.spectrgoram_side_pushbutton->setIcon(QIcon(tm.themedIcon(":/buttons/button_images/waterfall.png")));
    ui_.analysis_side_pushbutton->setIcon(QIcon(tm.themedIcon(":/buttons/button_images/graph.png")));
}

void SpectralViewerWindow::SetMenuExpanded(bool expanded)
{
    side_menu_expanded_ = expanded;
    AnimateWidth(expanded ? kExpandedWidth : kCollapsedWidth);
    ui_.extend_frame_button->setText(expanded ? tr("Menu") : QString());
    ui_.spectrgoram_side_pushbutton->setText(expanded ? BandChartLabel() : QString());
    ui_.analysis_side_pushbutton->setText(expanded ? tr("Analysis") : QString());
}

void SpectralViewerWindow::AnimateWidth(int target_width)
{
    if (!max_width_anim_) {
        max_width_anim_ = new QPropertyAnimation(ui_.verticalFrame, "maximumWidth", this);
        max_width_anim_->setDuration(200);

        min_width_anim_ = new QPropertyAnimation(ui_.verticalFrame, "minimumWidth", this);
        min_width_anim_->setDuration(200);
    }

    auto restart = [](QPropertyAnimation* anim, int from, int to) {
        anim->stop();
        anim->setStartValue(from);
        anim->setEndValue(to);
        anim->start();
    };

    restart(max_width_anim_, ui_.verticalFrame->maximumWidth(), target_width);
    restart(min_width_anim_, ui_.verticalFrame->minimumWidth(), target_width);
}

void spectral_viewer::SpectralViewerWindow::resizeEvent(QResizeEvent* event)
{
    QDialog::resizeEvent(event);

    static bool firstResize = true;
    if (firstResize && ui_.main_splitter->height() > 50) {
        firstResize = false;
        const int totalHeight = ui_.main_splitter->height();
        ui_.main_splitter->setSizes({ totalHeight / 2, totalHeight / 2 });
    }
}

bool SpectralViewerWindow::eventFilter(QObject* obj, QEvent* event)
{
    if (obj == ui_.verticalFrame) {
        if (event->type() == QEvent::Enter) {
            if (!side_menu_expanded_ && !hover_expand_active_ &&
                !ui_.extend_frame_button->isChecked()) {
                hover_timer_->start();
            }
            return true;
        }
        if (event->type() == QEvent::Leave) {
            hover_timer_->stop();
            if (hover_expand_active_ && !ui_.extend_frame_button->isChecked()) {
                hover_expand_active_ = false;
                SetMenuExpanded(false);
            }
            return true;
        }
    }
    return QDialog::eventFilter(obj, event);
}


void SpectralViewerWindow::AddWindow(ChartType window_type, QWidget* widget_ptr, ArkInterface* ark_ptr)
{
    chart_entries_[window_type] = WidgetEntry{ widget_ptr, ark_ptr };

    switch (window_type) {
    case kDpxSpectrum:
        ui_.main_up_part->layout()->addWidget(widget_ptr);
        qobject_cast<ChartInterface*>(widget_ptr)->SetControlButtons(ui_.ctrl_buttons_frame);
        break;

    case kStaticSpg:
    case kAnalyzer:
        ui_.main_down_part->addWidget(widget_ptr);
        break;

    case kWaterfall:
        // The waterfall shares the single band button with the static spectrogram
        // (mutually exclusive, see SetSdrMode); no separate side button is created.
        ui_.main_down_part->addWidget(widget_ptr);
        break;

    default:
        break;
    }
}

void SpectralViewerWindow::ShowChart(ChartType type)
{
    SwitchTo(type);
}

void SpectralViewerWindow::SetFftOrder(int fft_order)
{
    if (fft_order < 0 || fft_order > 30)
        return;
    requested_fft_order_ = fft_order;
    const int index = ui_.fft_order_combobox->findData(fft_order);
    if (index >= 0)
    {
        const QSignalBlocker blocker(ui_.fft_order_combobox);
        ui_.fft_order_combobox->setCurrentIndex(index);
    }
}

int SpectralViewerWindow::GetFftOrder() const
{
    if (requested_fft_order_ >= 0)
        return requested_fft_order_;
    return ui_.fft_order_combobox->currentData().toInt();
}

void SpectralViewerWindow::SetMaxFFtOrder(int max_fft_order)
{
    const int cur_fft = (requested_fft_order_ >= 0)
        ? requested_fft_order_ : ui_.fft_order_combobox->currentData().toInt();
    requested_fft_order_ = -1;
    UpdateFFtCombobox(max_fft_order, cur_fft);
}
void SpectralViewerWindow::ActivateCur(bool do_activate)
{
    const auto action = do_activate ? aqua::DoveParrent::kActivate
        : aqua::DoveParrent::kDeactivate;

    QWidget* cur_down = ui_.main_down_part->currentWidget();

    for (auto& [type, entry] : chart_entries_) {
        if (!entry.ark || !entry.widget)
            continue;

        // верхняя панель (kDpxSpectrum) активна всегда,
        // нижняя — только если это текущий виджет стека
        const bool is_visible = (type == kDpxSpectrum) || (entry.widget == cur_down);
        if (is_visible)
            entry.ark->PostDove(std::make_shared<aqua::DoveParrent>(action));
    }
}

void SpectralViewerWindow::UpdateFFtCombobox(const int max_order, const int cur_fft_order)
{
    // Upper bound is capped by the file size (max_order). Keep the historical lower
    // bound (order 4) for normal files; only when the file is small enough that fewer
    // than ~7 sizes would be offered, extend the lower bound down (never below
    // kMinFftOrder) so the user still gets a useful choice.
    const int default_min_order = 4;
    int top_order = std::max(kMinFftOrder, max_order);
    int bottom_order = std::max(kMinFftOrder, std::min(default_min_order, top_order - 6));
    top_order = std::max(top_order, bottom_order);
    {
        QSignalBlocker blocker(ui_.fft_order_combobox);
        ui_.fft_order_combobox->clear();
        for (int fft_counter = bottom_order; fft_counter <= top_order; ++fft_counter) {
            const QString text = QString(
                aqua_parse_tools::ValueToString(1 << fft_counter, 0, " ").c_str());
            ui_.fft_order_combobox->addItem(text, fft_counter);
        }
    }

    // Pick the requested order, clamped to what's available (a small file may not
    // allow the previously chosen order); emit so the FFT size actually updates.
    int index = ui_.fft_order_combobox->findData(cur_fft_order);
    if (index < 0)
        index = ui_.fft_order_combobox->count() - 1;
    if (index >= 0) {
        {
            QSignalBlocker blocker(ui_.fft_order_combobox);
            ui_.fft_order_combobox->setCurrentIndex(index);
        }
        emit ui_.fft_order_combobox->currentIndexChanged(index);
    }
}
