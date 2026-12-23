#include "Utilities/aqua_log.h"
#include "ChartTiler.h"

#include "Units/TileDPX.h"
#include "Units/TileSPG.h"
#include "Units/WaterfallTile.h"

#include <qdebug.h>

ChartTiler::ChartTiler(const ChartScaleInfo & scale_info) : scale_info_(scale_info), presenter_(scale_info)
{
	const auto domain = scale_info_.val_info_.domain_type;
	if (domain == aqua_gui::ChartDomainType::kTimeFrequency)      tile_kind_ = TileKind::kSpg;
	else if (domain == aqua_gui::ChartDomainType::kWaterfall)     tile_kind_ = TileKind::kWaterfall;
	else                                                        tile_kind_ = TileKind::kDpx;

	// DPX-style charts decay; the SPG and waterfall keep their history.
	bool need_decay = (tile_kind_ == TileKind::kDpx)
		&& (domain != aqua_gui::ChartDomainType::kAnalyzeDomain);
	presenter_.EnableMaxPoolingMode(domain == aqua_gui::ChartDomainType::kAnalyzeDomain);
	for (int i = 0; i < count_of_tiles_; i++) {
		switch (tile_kind_) {
		case TileKind::kWaterfall: tiles_.push_back(std::make_unique<WaterfallTile>()); break;
		case TileKind::kSpg:       tiles_.push_back(std::make_unique<TileSPG>());       break;
		default:                   tiles_.push_back(std::make_unique<TileDPX>(need_decay)); break;
		}
		// Waterfall wants a taller time axis; the others keep the wide/short map.
		if (tile_kind_ == TileKind::kWaterfall)
			tiles_.back()->SetImageSize({ 1024ui64 * 2, 512ui64 });
		else
			tiles_.back()->SetImageSize({ 1024ui64 * 2, 256ui64 * 2 });
	}
	ApplyWaterfallConfig();
	tile_id_ = 0;
	presenter_.SetTarget(tiles_[tile_id_].get());
	image_update_timer_.start(); //интервал проверки тайла считается от старта
}

void ChartTiler::ConfigureWaterfall(bool newest_at_top)
{
	wf_newest_at_top_ = newest_at_top;
	ApplyWaterfallConfig();
}

void ChartTiler::ApplyWaterfallConfig()
{
	if (tile_kind_ != TileKind::kWaterfall)
		return;
	for (auto& tile : tiles_)
		if (auto* wf = dynamic_cast<WaterfallTile*>(tile.get()))
			wf->SetScrollDown(wf_newest_at_top_);
}

void ChartTiler::UpdateTileBase()
{
	const auto &base_bounds = scale_info_.val_info_.min_max_bounds;
	if (tiles_[0]->GetValBounds() != base_bounds) {
		tiles_[0] = tiles_[0]->RecreateWithBounds(base_bounds);
	}
		
}

//Подходит ли тайл под текущий вид: вид внутри его границ и не слишком мелкий
bool ChartTiler::IsTileAppropriate(const TileInterface::uptr& tile) const
{
	auto view_bounds = scale_info_.val_info_.view_bounds;
	const auto& base_bounds = scale_info_.val_info_.min_max_bounds;
	if (tile_kind_ != TileKind::kSpg) view_bounds.vert = base_bounds.vert;

	const auto& cur_tile_bounds = tile->GetValBounds();
	const bool is_out_of_cur_tile = (view_bounds.hor.low < cur_tile_bounds.hor.low) || (view_bounds.hor.high > cur_tile_bounds.hor.high) ||
									(view_bounds.vert.low < cur_tile_bounds.vert.low) || (view_bounds.vert.high > cur_tile_bounds.vert.high);
	//Если в результате зумминга мы всё ещё находимся в пределах текущего тайла
	if (is_out_of_cur_tile)
		return false;
	HV_Info<double> view_ratio = { cur_tile_bounds.hor.delta() / view_bounds.hor.delta(),
								   cur_tile_bounds.vert.delta() / view_bounds.vert.delta() };
	return (view_ratio.hor < zoom_step_sqrt_ * zoom_step_sqrt_) && (view_ratio.vert < zoom_step_sqrt_ * zoom_step_sqrt_);
}

//Нужно ли пересоздавать/переключать тайл. Границы читаем без замка тайла: их
//меняет только пересоздание тайла, а оно идёт под bounds_mutex_ + замком тайла.
bool ChartTiler::NeedTileSwitch() const
{
	const auto& base_bounds = scale_info_.val_info_.min_max_bounds;
	return (tiles_[0]->GetValBounds() != base_bounds) || !IsTileAppropriate(tiles_[tile_id_]);
}

/*
	1.1) Вышли за границу вверх:
			с определённым порогом (1.5) пересоздаём картинку выше.
			переносим наши данные в картинку выше - relevant - копируем как relevant,
			а всё, что осталось добиваем из base.
	1.2) Вышли за границу вниз:
			С определённым порогом (1.5) пересоздаём картинку ниже.
			переносим наши данные в картинку ниже - relevant копируем соотвествующим образом. Будет прореженная картинка, но потом дозапрашиваем данные
*/
void ChartTiler::UpdateTileView()
{
	auto view_bounds = scale_info_.val_info_.view_bounds;
	const auto &base_bounds = scale_info_.val_info_.min_max_bounds;
	if (tile_kind_ != TileKind::kSpg) view_bounds.vert = base_bounds.vert;
	if (IsTileAppropriate(tiles_[tile_id_])) //Если текущий тайл подходит - выходим! (лучший вариант)
		return;

	int new_tile_id = -1;
	for (int tile_counter = 0; tile_counter < count_of_tiles_; tile_counter++) {
		//Не, ну а смысл проверять текущий тайл второй раз?)
		if ((tile_counter != tile_id_) && IsTileAppropriate(tiles_[tile_counter])) {
			new_tile_id = tile_counter;
			break;
		}
	}
	new_tile_id = -1;
	//Если нет подходящего тайла - создаём его...
	if (new_tile_id == -1) {
		auto calculate_new_bounds = [&](const Limits<double>& passed, const Limits<double>& base) -> Limits<double> {
			const double supposed_side_delta = passed.delta() * (zoom_step_sqrt_) / 2; //На сколько должно увеличиться с каждой стороны
			Limits<double> new_bounds = { std::max((passed.mid() - supposed_side_delta), base.low),
				std::min((passed.mid() + supposed_side_delta), base.high) };
			return new_bounds;
		};
		HorVerLim<double> new_bounds = { calculate_new_bounds(view_bounds.hor, base_bounds.hor),
											calculate_new_bounds(view_bounds.vert, base_bounds.vert) };

		if (new_bounds == base_bounds) { // Нулевой тайл у нас под базу
			new_tile_id = 0;
		}
		else {
			new_tile_id = 1 + (tile_id_) % (count_of_tiles_ - 1); //Выделяем элемент не под базу
			tiles_[new_tile_id]->SetValBounds(new_bounds);
		}
	}
	auto &new_use_tile = tiles_[new_tile_id];
	for (int tile_counter = count_of_tiles_; tile_counter-- > 0;) {
		if (tile_counter == new_tile_id) continue;
		new_use_tile->UpdateFromTile(tiles_[tile_counter].get());
	}
	new_use_tile->is_data_updated_ = true;
	AQUA_LOG_INFO(gui) << "new tile id: " << new_tile_id;
	tile_id_ = new_tile_id;
}

void ChartTiler::UpdateBounds()
{
	//Обычный темп: тайл не меняется - не берём замок тайла, чтобы не ждать отрисовку
	if (!NeedTileSwitch())
		return;

	tbb::spin_mutex::scoped_lock tile_locker(presenter_.TileMutex());
	UpdateTileBase();
	UpdateTileView();
	ApplyWaterfallConfig(); // recreated tiles (on zoom) must keep the waterfall config
	presenter_.SetTarget(tiles_[tile_id_].get());
	presenter_.Invalidate(); //кадр прошлого тайла уже не тот, но экран не гасим - поток дорисует
}

HorVerLim<double> ChartTiler::CurrentTileBounds() const
{
	return tiles_[tile_id_]->GetValBounds();
}

bool ChartTiler::NeedUpdateTile() const
{
	const auto &view_bounds = scale_info_.val_info_.view_bounds;
	const auto &cur_tile_bounds = CurrentTileBounds();
	bool is_out_of_cur_tile = (view_bounds.hor.low < cur_tile_bounds.hor.low) || (view_bounds.hor.high > cur_tile_bounds.hor.high) ||
								(view_bounds.vert.low < cur_tile_bounds.vert.low) || (view_bounds.vert.high > cur_tile_bounds.vert.high);
	return is_out_of_cur_tile;
}

const QPixmap& ChartTiler::GetRelevantPixmap()
{
	//1. Тайл не покрывает вид (или кадра ещё нет) - картинка нужна сейчас:
	//   UpdateBounds дождётся потока под замком тайла, RenderNow дорисует на месте
	if (NeedUpdateTile() || !presenter_.HasFrame())
	{
		UpdateBounds();
		return presenter_.RenderNow(CurrentTileBounds(), true);
	}

	//2. Обычный темп: раз в тик проверяем тайл и заказываем поток кадр. Заказываем
	//   всегда - данные обновляются и без смены вида (иначе картинка замирает).
	if (image_update_timer_.elapsed() > 1000 / fps_default_)
	{
		image_update_timer_.restart();
		UpdateBounds();
		presenter_.Request(CurrentTileBounds());
	}
	return presenter_.Present(CurrentTileBounds());
}

void ChartTiler::SetData(const draw_data & data)
{
	tbb::spin_mutex::scoped_lock scoped_locker(presenter_.TileMutex());
	tiles_[tile_id_]->SetData(data);
}

void ChartTiler::Refresh()
{
	{
		tbb::spin_mutex::scoped_lock tile_locker(presenter_.TileMutex());
		if (tiles_[tile_id_])
			tiles_[tile_id_]->is_data_updated_ = true;
	}
	presenter_.Request(CurrentTileBounds());
}

void ChartTiler::Reset()
{
	presenter_.WaitIdle(); //кадр прошлого состояния не должен всплыть после сброса
	{
		tbb::spin_mutex::scoped_lock tile_locker(presenter_.TileMutex());
		for (auto &it : tiles_)
			it->Reset();
	}
	presenter_.Clear();
}

TileInterface::uptr const & ChartTiler::SpgGetTile() const
{
	return tiles_[tile_id_];
}

QImage ChartTiler::RenderOverview(const HorVerLim<double>& world_bounds, const HV_Info<int>& size)
{
	if (size.hor <= 0 || size.vert <= 0 ||
		!(world_bounds.hor.delta() > 0.) || !(world_bounds.vert.delta() > 0.))
		return QImage();
	QImage image(size.hor, size.vert, QImage::Format_ARGB32);
	if (image.isNull())
		return image;
	image.fill(0);
	{
		tbb::spin_mutex::scoped_lock tile_locker(presenter_.TileMutex());
		if (tiles_.empty() || !tiles_[0])
			return QImage();
		if (!tiles_[0]->DrawOverview(image, world_bounds, scale_info_.power_bounds_.load()))
			return QImage();
	}
	return image;
}