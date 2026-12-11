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
		void SetDuration(double seconds);
		void ToggleScrollDirection();
		ChartTiler const& GetTiler() const { return tiler_; }

	protected:
		void keyPressEvent(QKeyEvent* e) override;

		ChartTiler tiler_;
		bool       newest_at_top_{ true };
	};
}
