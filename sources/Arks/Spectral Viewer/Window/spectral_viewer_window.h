#pragma once
#include "Arks/Interfaces/ark_interface.h"

#include <qbuttongroup.h>
#include <qdialog.h>
#include <qpropertyanimation.h>
#include "ui_spectral_viewer_window.h"

using namespace aqua;

namespace spectral_viewer {
    class SpectralViewerWindow : public QDialog
    {
        Q_OBJECT
    public:
        enum ChartType {
            kDpxSpectrum,
            kStaticSpg,
            kAnalyzer,
            kWaterfall,
        };

        SpectralViewerWindow();
        void AddWindow(ChartType window_type, QWidget* widget_ptr, ArkInterface* ark_ptr);
        void SetMaxFFtOrder(int n_fft_order);
        // Saved scheme value: desired FFT order (clamped to the file's range on Apply).
        void SetFftOrder(int fft_order);
        int  GetFftOrder() const;
        void ActivateCur(bool do_activate);
        // Switch the bottom stack to the given chart (used to show the waterfall
        // automatically when an SDR source is connected).
        void ShowChart(ChartType type);
        // Select the band chart by source kind: SDR -> live Waterfall, file ->
        // Static Spectrogram. The two are mutually exclusive: a single side button
        // re-purposes itself (label + target) so only one is ever visible.
        void SetSdrMode(bool is_sdr);

    signals:
        void FftChangeNeed(int new_fft);
        void RecordSelectionNeed();

    protected:
        bool eventFilter(QObject* obj, QEvent* event) override;
        void UpdateFFtCombobox(int max_order, int cur_fft_order);
        void SetupSideMenu();
        void ApplySideThemeIcons();
        void AnimateWidth(int target_width);
        void resizeEvent(QResizeEvent* event) override;
    private:
        struct WidgetEntry {
            QWidget* widget = nullptr;
            ArkInterface* ark = nullptr;
        };

        void SetupButtons();
        void SetMenuExpanded(bool expanded);
        void SwitchTo(ChartType type);
        // Label of the current band chart (Spectrogram for file, Waterfall for SDR).
        QString BandChartLabel() const;

        static constexpr int kCollapsedWidth = 40;
        static constexpr int kExpandedWidth = 120;

        Ui::spectral_viewer_window ui_;

        std::map<ChartType, WidgetEntry> chart_entries_;

        QButtonGroup* side_buttons_ = nullptr;
        // Какая кнопка соответствует какому типу — нужно для SwitchTo() и
        // чтобы подсветить активную вкладку.
        std::map<ChartType, QPushButton*> buttons_;

        // The band chart currently selected by the source kind. The single
        // "spectrogram" side button targets this (kStaticSpg or kWaterfall).
        ChartType band_chart_ = kStaticSpg;

        QWidget* active_down_widget_ = nullptr;
        int requested_fft_order_{ -1 };

        bool side_menu_expanded_ = false;
        bool hover_expand_active_ = false;

        QTimer* hover_timer_ = nullptr;
        QPropertyAnimation* max_width_anim_ = nullptr;
        QPropertyAnimation* min_width_anim_ = nullptr;
    };
}
