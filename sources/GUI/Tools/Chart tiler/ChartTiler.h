#pragma once
#include "GUI/Tools/gui_worker.h"
#include "TilerPresenter.h"
#include "Units/TileInterface.h"

#include <qelapsedtimer.h>
#ifdef emit
#undef emit
#endif
#include <tbb/spin_mutex.h>
#define emit

using namespace aqua_gui;
//Жонглирование тайлами: какой тайл подходит под вид, когда его пересоздать.
//Отрисовку кадра (переключение тайлов, полный кадр + кроп под вид) делает
//TilerPresenter в рабочем потоке - ChartTiler только говорит ему, что и где рисовать.
class ChartTiler { 

public:
	ChartTiler(const ChartScaleInfo& scale_info);
	~ChartTiler();
	void			SetData				(const draw_data& data);
	void			Refresh				(); // перерисовать текущий тайл (сменилась нормировка)
	void			Reset				();
	const QPixmap&	GetRelevantPixmap	();
	bool			GetFrameView		(HorVerLim<double>& view) const { return presenter_.CachedView(view); }
	// Переключение тайлов под снимок вида: вызывается из рабочего потока отрисовки.
	void			UpdateBounds		(const HorVerLim<double>& view_bounds, const HorVerLim<double>& base_bounds);
	TileInterface::uptr const & SpgGetTile() const;
	// Базовый тайл (обзор мини-карты). Как и SpgGetTile, использовать под DataMutex().
	TileInterface::uptr const & BaseGetTile() const { return tiles_[0]; }

	// The SpgRequester worker reads the current tile (bounds / relevant_vec /
	// image size) while the render worker may recreate tiles_ (UpdateTileBase /
	// UpdateTileView). Those mutations hold the tile lock, so the reader must take
	// it too, else it can follow a freed tile -> use-after-free / heap corruption.
	// Callers wrap a scoped lock around every SpgGetTile() use.
	tbb::spin_mutex& DataMutex() const { return presenter_.TileMutex(); }

	// Waterfall scroll direction. Stored here so it survives tile recreation on zoom.
	void			ConfigureWaterfall	(bool newest_at_top);
protected:
	void			UpdateTileBase		(const HorVerLim<double>& base_bounds); 	//Init bounds of base image	
	void			UpdateTileView		(const HorVerLim<double>& view_bounds, const HorVerLim<double>& base_bounds);
	bool			IsTileAppropriate	(const TileInterface::uptr& tile, const HorVerLim<double>& view_bounds, const HorVerLim<double>& base_bounds) const;
	bool			NeedTileSwitch		(const HorVerLim<double>& view_bounds, const HorVerLim<double>& base_bounds) const;
	void			ApplyWaterfallConfig();
	void			CreateTiles			();
	void			OnImageQualityChanged();
protected:
	int								 count_of_tiles_{ 2 };
	std::vector<TileInterface::uptr> tiles_;
	std::atomic<int>				 tile_id_;
	bool							 wf_newest_at_top_{ true };
	const ChartScaleInfo&			scale_info_;
	TilerPresenter					presenter_;
	const double					zoom_step_sqrt_ = 1.5;

	TileKind						tile_kind_{ TileKind::kDpx };
	QElapsedTimer					image_update_timer_;
	double							fps_default_ = 10;
	int								quality_listener_id_{ -1 };
};
