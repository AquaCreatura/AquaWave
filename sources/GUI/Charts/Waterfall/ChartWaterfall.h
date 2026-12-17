#pragma once
// ChartWaterfall.h - the live waterfall chart.
//
// A thin ChartInterface that renders through ChartTiler using WaterfallTile
// (domain kWaterfall): frequency on the horizontal axis (zoomable, kept in sync
// with the spectrum), a fixed time window on the vertical axis that scrolls as
// new lines arrive. It mirrors ChartSPG but without the static counts/time
// domain switching, because a waterfall only ever shows live time.

#include "GUI/Charts/ChartInterface.h"
#include "GUI/Tools/Chart tiler/ChartTiler.h"
#include "Utilities/qt_utility.h"

#include <memory>

class QLabel;
class QSlider;
class QSpinBox;

namespace waterfall_core
{
	class ChartWaterfall : public ChartInterface
	{
		Q_OBJECT
	public:
		explicit ChartWaterfall(QWidget* parent = nullptr,
		                        std::shared_ptr<SelectionHolder> selection_holder = {});
		~ChartWaterfall();

		void DrawData(QPainter& painter, const bool need_fast = false) override;
		void PushData(const draw_data& data) override;
		void ClearData() override;

		void SetVerticalMinMaxBounds(const Limits<double>& vert_bounds) override;
		void SetHorizontalMinMaxBounds(const Limits<double>& hor_bounds) override;

		void SetFftOrder(int fft_order);
		// Time depth of the visible window (seconds) and scroll direction.
		// SetDuration is the single source of truth for the period: it updates the
		// tiler for NEW rows only (no reset / no forced repaint) and syncs the panel.
		void SetDuration(double seconds);
		double GetDuration() const { return duration_sec_; }
		void ToggleScrollDirection();
		ChartTiler const& GetTiler() const { return tiler_; }

	protected:
		void keyPressEvent(QKeyEvent* e) override;
		void resizeEvent(QResizeEvent* e) override;

		// The right-margin period control: a label, a vertical slider and a double
		// spin box that together set the total period (all rows' combined lifetime).
		void BuildPeriodPanel();
		void LayoutPeriodPanel();
		void ApplyPeriod(double seconds);

		ChartTiler tiler_;
		bool       newest_at_top_{ true };
		double     duration_sec_{ 10. };

		QWidget*        period_panel_{ nullptr };
		QSlider*        period_slider_{ nullptr };
		QSpinBox*       period_spin_{ nullptr };
		// Debounces the live slider so dragging does not spam the tiler (glitch-free),
		// mirroring the Scope analyzer's fft_delayed_.
		std::unique_ptr<utility_aqua::DelayedCaller> period_delayed_;
	};
}
