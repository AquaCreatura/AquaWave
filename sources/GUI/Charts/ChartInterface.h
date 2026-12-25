#pragma once
#include "GUI/Tools/Chart drawers/AxisPainter.h"
#include "GUI/Tools/Chart drawers/ImageBackGround.h"
#include "GUI/Tools/Chart drawers/SelectionDrawer.h"
#include "GUI/Tools/PowerManager.h"

#include <qevent.h>
#include <qlayout.h>
#include <qtimer.h>
#include <QWidget>

using namespace aqua_gui;
class ChartMinimap;
class ChartTiler;
class ChartInterface : public QWidget
{
    Q_OBJECT
public: 
    ChartInterface(QWidget* parrent, std::shared_ptr<SelectionHolder> selection_holder, ChartDomainType passed_domain = ChartDomainType::kFreqDomain);
    ~ChartInterface();
    bool                            SetBackgroundImage  (const QString& image_path);
    virtual void                    SetVerticalMinMaxBounds(const Limits<double>& vertical_bounds);

    virtual void                    SetHorizontalMinMaxBounds (const Limits<double>& hor_bounds);
    virtual void                    SetHorizontalSuffix (const QString& suffix);
    virtual void                    SetVerticalSuffix   (const QString& suffix);
    virtual void                    PushData            (const draw_data& draw_data ) = 0 ;
    virtual void                    DrawData            (QPainter& painter, const bool need_fast = false) = 0;

    /*
        Reset data from the kBaseSpectrum
    */
    virtual void                    ClearData           () = 0;

	virtual void					SetSelectionHolder	(std::shared_ptr<SelectionHolder> selection_holder);

	virtual void					ActivateChart		(bool do_activate);

	aqua_gui::ChartScaleInfo const& GetScaleInfo		();

	void SetControlButtons(QWidget* passed);

	// Мини-карта в правом верхнем углу графика (у DPX-спектра и StaticSpg).
	void EnableMinimap(ChartTiler& tiler);

	// Frequency-axis view range in MHz, regardless of which physical axis holds
	// frequency for this chart's domain (spectrum/waterfall: horizontal; static
	// spectrogram: vertical). Used to keep the frequency zoom identical across
	// the spectrum and the spectrogram/waterfall (main-prompt point 6).
	Limits<double> GetFreqViewBoundsMhz() const;
	// Apply a frequency range (MHz) coming from a sibling chart. Does not re-emit
	// FreqViewChanged (loop-guarded).
	void SetFreqViewBoundsMhz(const Limits<double>& freq_mhz);
	// Adopt a sibling's scan-range change (Enter pushes, Back pops). Loop-guarded.
	void ApplyScanRangeMhz(const Limits<double>& freq_mhz, bool is_enter);
	// When true (SDR sources) Enter freezes the selection as a hard scan range that
	// also clamps wheel zoom-out. When false (file sources) Enter only zooms the view,
	// so the wheel can still reach the full band.
	void SetHardScanRange(bool on) { hard_scan_range_ = on; scale_info_.val_info_.map_bounds = scale_info_.val_info_.min_max_bounds; }
signals:
	void					SelectionIsReady();
	// Emitted after a user zoom that changed the frequency axis.
	void					FreqViewChanged(const Limits<double>& freq_mhz);
	// Emitted when Enter/Back changes the hard scan range (min_max_bounds.hor) so the
	// linked charts adopt the same boundary. is_enter=true pushes a level, false pops.
	void					ScanRangeChanged(const Limits<double>& freq_mhz, bool is_enter);
protected slots:
    virtual void mousePressEvent    (QMouseEvent* mouse_event) override;

    virtual void mouseMoveEvent     (QMouseEvent* mouse_event) override;
    virtual void mouseReleaseEvent  (QMouseEvent* mouse_event) override;
    virtual void wheelEvent(QWheelEvent* wheel_event) override;

    virtual void resizeEvent(QResizeEvent *event) override;

    virtual void paintEvent(QPaintEvent* paint_event) override;

	void leaveEvent(QEvent *event) override;

	void enterEvent(QEvent *event) override;
	
	// Enter/Back scan-range handling: Enter freezes the current selection as a
	// new hard minimum/maximum (which also clamps wheel zoom-out); Back first
	// snaps the view to that boundary, then destroys it and rolls back to the
	// previous range.
	void ApplyScanRangeFromSelection();
	void RollbackScanRange();
	bool ViewAtBoundary() const;

	void keyPressEvent(QKeyEvent* e) override;
protected:
    void UpdateWidgetSizeInfo();
    // Кадр тайлера: готовый pixmap под прошлый вид сдвигаем/масштабируем под текущий вид
    // (fast transform), чтобы drag/zoom отзывался сразу до прихода нового кадра.
    void DrawTilerPixmap(QPainter& painter, ChartTiler& tiler);
    // Put an overlay widget (e.g. the range control) into the right margin strip.
    void LayoutRightMarginPanel(QWidget* panel);
    bool CheckChartValidation(QPainter& painter);
    virtual void OnTimeoutRedraw();
    
    // Toggle dark/light mode for all chart components
    void EnableDarkMode(const bool is_dark);
    
    void SetBackgroundImages(const QString& dark_path, const QString& light_path);
protected: 
	void UpdateControlButtonPositions();
protected:
    aqua_gui::ChartScaleInfo scale_info_;
    
    aqua_gui::AxisManager axis_man_;
    
    
    aqua_gui::ImageBG bg_image_;
    
    // Current mouse position
	MouseDrawer mouse_man_;
    
    QTimer redraw_timer_;
    
    PowerLimitMan power_man_;
	
	// Manages selections ot the kBaseSpectrum
	SelectionDrawer selection_drawer_;
	// Shared selection holder + our observer token (for instant sibling repaint).
	std::shared_ptr<aqua_gui::SelectionHolder> sel_holder_;
	int sel_observer_id_{ -1 };
	QVBoxLayout*	layout_;
	HV_Info<double, double> max_scale_koeff_ = { 2 ,2 };
	QWidget* ctrl_frame_ = nullptr;
	ChartMinimap* minimap_ = nullptr;
	// Guard: set while applying a sibling chart's frequency zoom, so we do not
	// re-emit FreqViewChanged and recurse.
	bool syncing_freq_{ false };
	// Guard for the scan-range sync (ApplyScanRangeMhz must not re-emit).
	bool syncing_scan_{ false };
	// File sources keep the wheel free (Enter = soft zoom only); SDR = hard range.
	bool hard_scan_range_{ true };
};
