#pragma once
#include "GUI/Charts/ChartInterface.h"
#include "GUI/Tools/Chart tiler/ChartTiler.h"

class RangePanel;

namespace spg_core
{
class ChartSPG : public ChartInterface
{
    Q_OBJECT 
public:
	ChartSPG(QWidget* parrent = nullptr, std::shared_ptr<SelectionHolder> selection_holder = {});
    ~ChartSPG();
    virtual void DrawData                   (QPainter& painter, const bool need_fast = false) override;
    virtual void PushData                   (const draw_data& draw_data ) override;
    virtual void ClearData                  ()                            override;
    virtual void SetVerticalMinMaxBounds	(const Limits<double>& vert_bounds) override;
    virtual void SetHorizontalMinMaxBounds  (const Limits<double>& hor_bounds) override;

//Requests for core
	void			 SetFftOrder(int fft_order);
	ChartTiler const &GetTiler() const;
	// Normalization range (dB) shown on the right-side double slider.
	void			 SetNormRange(const Limits<double>& range);
	Limits<double>	 GetNormRange() const;

protected:
	void ChangeTimeDomain();
	void resizeEvent(QResizeEvent* e) override;
	void ApplyNormRange(const Limits<double>& range);
	void OnRangeChanged(double low, double high);
protected:
	bool				is_counts_mode_{ true };
	ChartTiler			tiler_;
	RangePanel*			range_panel_{ nullptr };
    
};

}
