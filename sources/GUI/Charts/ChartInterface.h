#pragma once
#include "GUI/Tools/Chart drawers/AxisPainter.h"
#include "GUI/Tools/Chart drawers/ImageBackGround.h"
#include "GUI/Tools/Chart drawers/SelectionDrawer.h"
#include "GUI/Tools/PowerManager.h"

#include <qevent.h>
#include <qlayout.h>
#include <qtimer.h>
#include <QWidget>
#include <vector>

using namespace aqua_gui;
class ChartInterface : public QWidget
{
    Q_OBJECT
public: 
    //We pass 
    ChartInterface(QWidget* parrent, std::shared_ptr<SelectionHolder> selection_holder, ChartDomainType passed_domain = ChartDomainType::kFreqDomain);
    ~ChartInterface();
    /*
        Set an image from the precised path on background
    */
    bool                            SetBackgroundImage  (const QString& image_path);
    /*
        Set start and end values for verical
    
    */
    virtual void                    SetVerticalMinMaxBounds(const Limits<double>& vertical_bounds);

    /*
        Set start and end values for hor axis 
    */
    virtual void                    SetHorizontalMinMaxBounds (const Limits<double>& hor_bounds);
    /*
        Set hor axis suffix
    */
    virtual void                    SetHorizontalSuffix (const QString& suffix);
    /*
        Set hor axis suffix
    */
    virtual void                    SetVerticalSuffix   (const QString& suffix);
    /*
        Pushing new portion of data
    */
    virtual void                    PushData            (const draw_data& draw_data ) = 0 ;
    /*
        Draw values
    */
    virtual void                    DrawData            (QPainter& painter, const bool need_fast = false) = 0;

    /*
        Reset data from the kBaseSpectrum
    */
    virtual void                    ClearData           () = 0;

	virtual void					SetSelectionHolder	(std::shared_ptr<SelectionHolder> selection_holder);

	virtual void					ActivateChart		(bool do_activate);

	aqua_gui::ChartScaleInfo const& GetScaleInfo		();

	void SetControlButtons(QWidget* passed);

	// Frequency-axis view range in MHz, regardless of which physical axis holds
	// frequency for this chart's domain (spectrum/waterfall: horizontal; static
	// spectrogram: vertical). Used to keep the frequency zoom identical across
	// the spectrum and the spectrogram/waterfall (main-prompt point 6).
	Limits<double> GetFreqViewBoundsMhz() const;
	// Apply a frequency range (MHz) coming from a sibling chart. Does not re-emit
	// FreqViewChanged (loop-guarded).
	void SetFreqViewBoundsMhz(const Limits<double>& freq_mhz);
signals:
	void					SelectionIsReady();
	// Emitted after a user zoom that changed the frequency axis.
	void					FreqViewChanged(const Limits<double>& freq_mhz);
protected slots:
    /*
        Reaction on mouse clicking. 
    */
    virtual void mousePressEvent    (QMouseEvent* mouse_event) override;

    /*
        Reaction on mouse moving. 
    */
    virtual void mouseMoveEvent     (QMouseEvent* mouse_event) override;
    /*
        Reaction on mouse release. 
    */
    virtual void mouseReleaseEvent  (QMouseEvent* mouse_event) override;
    // Handle mouse wheel events for zooming or scrolling
    virtual void wheelEvent(QWheelEvent* wheel_event) override;

    /*
        Handle widget resize events
    */
    virtual void resizeEvent(QResizeEvent *event) override;

    // Handle widget repaint requests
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
    // Update widget size information
    void UpdateWidgetSizeInfo();
    bool CheckChartValidation(QPainter& painter);
    // Redraw widget on timer timeout
    virtual void OnTimeoutRedraw();
    
    // Toggle dark/light mode for all chart components
    void EnableDarkMode(const bool is_dark);
    
    // Set background images for dark and light modes
    void SetBackgroundImages(const QString& dark_path, const QString& light_path);
protected: 
	void UpdateControlButtonPositions();
protected:
    // Chart scaling information
    aqua_gui::ChartScaleInfo scale_info_;
    
    // Manages axis rendering
    aqua_gui::AxisManager axis_man_;
    
    
    // Background image for chart
    aqua_gui::ImageBG bg_image_;
    
    // Current mouse position
	MouseDrawer mouse_man_;
    
    // Timer for periodic redraws
    QTimer redraw_timer_;
    
    // Manages power limits for chart
    PowerLimitMan power_man_;
	
	// Manages selections ot the kBaseSpectrum
	SelectionDrawer selection_drawer_;
	// Shared selection holder + our observer token (for instant sibling repaint).
	std::shared_ptr<aqua_gui::SelectionHolder> sel_holder_;
	int sel_observer_id_{ -1 };
	QVBoxLayout*	layout_;
	HV_Info<double, double> max_scale_koeff_ = { 2 ,2 };
	QWidget* ctrl_frame_ = nullptr;
	// History of the outer ranges replaced by Enter (scan-range boundaries).
	std::vector<HorVerLim<double>> bound_history_;
	// Guard: set while applying a sibling chart's frequency zoom, so we do not
	// re-emit FreqViewChanged and recurse.
	bool syncing_freq_{ false };
};
