#pragma once
#include "GUI/Tools/Chart drawers/QimageZoomer.h"
#include "GUI/Tools/gui_worker.h"
#include "Units/TileInterface.h"

#include <qelapsedtimer.h>
#ifdef emit
#undef emit
#endif
#include <tbb/spin_mutex.h>
#define emit

using namespace aqua_gui;
//Works synchoniously
class ChartTiler { 

public:
	ChartTiler(const ChartScaleInfo& scale_info);
	void			SetData				(const draw_data& data);
	void			Reset				();
	const QPixmap&	GetRelevantPixmap	(bool is_optimized_mode = false);
	void			UpdateBounds		();
	TileInterface::uptr const & SpgGetTile() const;

	// The SpgRequester worker reads the current tile (bounds / relevant_vec /
	// image size) while the GUI thread may recreate tiles_ (UpdateTileBase /
	// UpdateTileView). Those mutations hold data_mutex_, so the reader must take
	// it too, else it can follow a freed tile -> use-after-free / heap corruption.
	// Callers wrap a scoped lock around every SpgGetTile() use.
	tbb::spin_mutex& DataMutex() const { return data_mutex_; }

	// Waterfall-specific tuning (duration window + scroll direction). Stored here
	// so it survives tile recreation on zoom.
	void			ConfigureWaterfall	(double duration_sec, bool newest_at_top);
protected:
	void			UpdateTileBase		(); 	//Init bounds of base image	
	void			UpdateTileView		();
	const QPixmap&	UpdateQPixmap		();
	bool			NeedUpdateTile		();
	void			ApplyWaterfallConfig();
protected:
	int								 count_of_tiles_{ 3 };
	std::vector<TileInterface::uptr> tiles_;
	std::atomic<int>				 tile_id_;
	bool							 need_update_qimage_{false};
	double							 wf_duration_sec_{ 10. };
	bool							 wf_newest_at_top_{ true };
	const ChartScaleInfo&			scale_info_;
	dynamic_qimage					dyn_qim_; //Структура для работы с QImage в качестве обёртки
	QimageZoomer					zoomer_;
	const double					zoom_step_sqrt_ = 1.5;

	TileKind						tile_kind_{ TileKind::kDpx };
	QElapsedTimer					image_update_timer_;
	mutable tbb::spin_mutex			data_mutex_; //обновлять данные можем из разных потоков
	mutable tbb::spin_mutex			bounds_mutex_; //обновлять границы можем из разных потоков...
	double							fps_default_ = 10;
	double							fps_optimization_ = 1;
	double							life_time_sec_;
};
