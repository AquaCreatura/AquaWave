#pragma once
#include "ChartColorScheme.h"
#include "GUI/gui_defs.h"

#include <qelapsedtimer.h>
#include <qpainter.h>

#include <functional>
#include <vector>

namespace aqua_gui
{

//Class, which hold selections
class SelectionHolder {

public:
	selection_info GetSelection();
	void		   ClearSelection();
	void		   UpdateSelection(selection_info sel_info);
	HorVerLim<double> GetHorVert(const ChartScaleInfo& scale_info);

	// Observers (sibling charts) are notified whenever the selection changes, so
	// a selection drawn on the spectrum repaints the spectrogram/waterfall
	// instantly (and vice versa). Returns a token for RemoveObserver.
	using Observer = std::function<void()>;
	int  AddObserver(Observer cb);
	void RemoveObserver(int id);

protected:
	void Notify();

	selection_info	cur_sel_;
	std::vector<std::pair<int, Observer>> observers_;
	int             next_observer_id_{ 0 };


};
/*
Class, which works with selections
     _____________
	|			  |
	| 4.924MHz 	  |
	|   QPSK	  |
	|_____________|
*/
enum class mouse_event_type {
	kMove,
	kPressedLeft,
	kPressedRight,
	kReleasedLeft,
	kReleasedRight
};
class SelectionDrawer 
{
	
public:
	SelectionDrawer		(const ChartScaleInfo& base_scale_info);
	void SetHolder(std::shared_ptr<SelectionHolder> holder);
	std::shared_ptr<SelectionHolder> GetHolder();
	bool DrawSelections	(QPainter& painter);
	void EditableEvent	(const QPoint& mouse_location, const mouse_event_type event_type);
	void EnableDarkMode(const bool is_dark);
	bool IsDarkMode() const { return is_dark_mode_; }
protected:
	void ChangeCurSelection();
protected:
	bool DrawRectangles	(QPainter& painter, const HorVerLim<int>& user_rect);
	bool DrawSizes		(QPainter& painter, const HorVerLim<int>& user_rect, const HorVerLim<double> &hv_val);
	bool DrawMarks		(QPainter& painter, const HorVerLim<int>& user_rect, const HorVerLim<double> &hv_val);
private:
	void ApplyColorScheme(const ChartColorScheme& scheme);
	
	const ChartScaleInfo&			 scale_info_;
	std::shared_ptr<SelectionHolder> sel_holder_;
	HorVerLim<double>				 cur_hv_;
	bool							 is_pressed_{ false };
	bool							 is_dark_mode_{ true };
	
	ChartColorScheme				 colors_;
};



class MouseDrawer
{
public:
	MouseDrawer(ChartScaleInfo& base_scale_info);

	void MouseEvent(const QPoint& mouse_location, mouse_event_type event_type);
	void SetWidgetInsideState(bool is_enter);
	bool Draw(QPainter& painter);
	void EnableDarkMode(const bool is_dark);
	bool IsDarkMode() const		{ return is_dark_mode_; }
	bool IsMovingMouse() const	{ return is_mouse_moving_; };
	Qt::CursorShape GetCursor() const;

protected:
	void ApplyColorScheme(const ChartColorScheme& scheme);
	
	QPoint pos_;
	bool is_inside_widget_{ false };
	ChartScaleInfo& scale_info_;

	bool is_panning_ = false;
	QPoint pan_start_pos_;
	HV_Info<double, double> pan_world_pos_;
	bool is_dark_mode_{ true };
	ChartColorScheme colors_;

	bool is_mouse_moving_{ false };
	QElapsedTimer mouse_move_timer_;
	int mouse_move_hysteresis_msec_ = 100;
};
}
