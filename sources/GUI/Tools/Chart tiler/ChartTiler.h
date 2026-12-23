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
//Отрисовку кадра (полный кадр + кроп под вид, в рабочем потоке) делает
//TilerPresenter - ChartTiler только говорит ему, что и где рисовать.
class ChartTiler { 

public:
	ChartTiler(const ChartScaleInfo& scale_info);
	void			SetData				(const draw_data& data);
	void			Refresh				(); // перерисовать текущий тайл (сменилась нормировка)
	void			Reset				();
	const QPixmap&	GetRelevantPixmap	();
	void			UpdateBounds		();
	TileInterface::uptr const & SpgGetTile() const;
	// Картинка для мини-карты: обзор базового тайла в границах world_bounds
	// размером size пикселей. Только чтение - потокобезопасно с рендером.
	QImage			RenderOverview		(const HorVerLim<double>& world_bounds, const HV_Info<int>& size);

	// The SpgRequester worker reads the current tile (bounds / relevant_vec /
	// image size) while the GUI thread may recreate tiles_ (UpdateTileBase /
	// UpdateTileView). Those mutations hold the tile lock, so the reader must take
	// it too, else it can follow a freed tile -> use-after-free / heap corruption.
	// Callers wrap a scoped lock around every SpgGetTile() use.
	tbb::spin_mutex& DataMutex() const { return presenter_.TileMutex(); }

	// Waterfall scroll direction. Stored here so it survives tile recreation on zoom.
	void			ConfigureWaterfall	(bool newest_at_top);
protected:
	void			UpdateTileBase		(); 	//Init bounds of base image	
	void			UpdateTileView		();
	bool			IsTileAppropriate	(const TileInterface::uptr& tile) const;
	bool			NeedTileSwitch		() const;
	bool			NeedUpdateTile		() const;
	void			ApplyWaterfallConfig();
	HorVerLim<double> CurrentTileBounds() const;
protected:
	int								 count_of_tiles_{ 3 };
	std::vector<TileInterface::uptr> tiles_;
	std::atomic<int>				 tile_id_;
	bool							 wf_newest_at_top_{ true };
	const ChartScaleInfo&			scale_info_;
	TilerPresenter					presenter_;
	const double					zoom_step_sqrt_ = 1.5;

	TileKind						tile_kind_{ TileKind::kDpx };
	QElapsedTimer					image_update_timer_;
	double							fps_default_ = 10;
};
