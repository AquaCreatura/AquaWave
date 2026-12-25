#include "Utilities/aqua_log.h"
#include "Utilities/ImageQualityManager.h"
#include "ChartTiler.h"

#include "Units/TileDPX.h"
#include "Units/TileSPG.h"
#include "Units/WaterfallTile.h"

#include <qdebug.h>

ChartTiler::ChartTiler(const ChartScaleInfo & scale_info) : scale_info_(scale_info), presenter_(scale_info, this)
{
	const auto domain = scale_info_.val_info_.domain_type;
	if (domain == aqua_gui::ChartDomainType::kTimeFrequency)      tile_kind_ = TileKind::kSpg;
	else if (domain == aqua_gui::ChartDomainType::kWaterfall)     tile_kind_ = TileKind::kWaterfall;
	else                                                        tile_kind_ = TileKind::kDpx;

	presenter_.EnableMaxPoolingMode(domain == aqua_gui::ChartDomainType::kAnalyzeDomain);
	CreateTiles();
	image_update_timer_.start(); //интервал проверки тайла считается от старта
	quality_listener_id_ = aqua::ImageQualityManager::instance().addListener(nullptr, [this](aqua::ImageQuality) {
		OnImageQualityChanged();
	});
}

ChartTiler::~ChartTiler()
{
	aqua::ImageQualityManager::instance().removeListener(quality_listener_id_);
}

void ChartTiler::CreateTiles()
{
	tiles_.clear();
	// DPX-style charts decay; the SPG and waterfall keep their history.
	const bool need_decay = (tile_kind_ == TileKind::kDpx)
		&& (scale_info_.val_info_.domain_type != aqua_gui::ChartDomainType::kAnalyzeDomain);
	const QSize image_size = aqua::ImageQualityManager::instance().tileImageSize();
	AQUA_LOG_INFO(gui) << "tile image size: " << image_size.width() << "x" << image_size.height();
	for (int i = 0; i < count_of_tiles_; i++) {
		switch (tile_kind_) {
		case TileKind::kWaterfall: tiles_.push_back(std::make_unique<WaterfallTile>()); break;
		case TileKind::kSpg:       tiles_.push_back(std::make_unique<TileSPG>());       break;
		default:                   tiles_.push_back(std::make_unique<TileDPX>(need_decay)); break;
		}
		tiles_.back()->SetImageSize({ static_cast<size_t>(image_size.width()), static_cast<size_t>(image_size.height()) });
		tiles_.back()->is_data_updated_ = true;
	}
	ApplyWaterfallConfig();
	tile_id_ = 0;
	presenter_.SetTarget(tiles_[0].get());
}

void ChartTiler::OnImageQualityChanged()
{
	// Размер тайлов другой - старые данные не переносим, просто пересоздаём тайлы.
	AQUA_LOG_INFO(gui) << "image quality changed: recreating tiles";
	presenter_.WaitIdle();
	tbb::spin_mutex::scoped_lock tile_locker(presenter_.TileMutex());
	CreateTiles();
	presenter_.Clear();
}

void ChartTiler::ConfigureWaterfall(bool newest_at_top)
{
	wf_newest_at_top_ = newest_at_top;
	tbb::spin_mutex::scoped_lock tile_locker(presenter_.TileMutex());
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

void ChartTiler::UpdateTileBase(const HorVerLim<double>& base_bounds)
{
	if (tiles_[0]->GetValBounds() != base_bounds) {
		tiles_[0] = tiles_[0]->RecreateWithBounds(base_bounds);
	}
		
}

//Подходит ли тайл под текущий вид: вид внутри его границ и не слишком мелкий
bool ChartTiler::IsTileAppropriate(const TileInterface::uptr& tile, const HorVerLim<double>& view_bounds, const HorVerLim<double>& base_bounds) const
{
	auto view = view_bounds;
	if (tile_kind_ != TileKind::kSpg) view.vert = base_bounds.vert;

	const auto& cur_tile_bounds = tile->GetValBounds();
	const bool is_out_of_cur_tile = (view.hor.low < cur_tile_bounds.hor.low) || (view.hor.high > cur_tile_bounds.hor.high) ||
									(view.vert.low < cur_tile_bounds.vert.low) || (view.vert.high > cur_tile_bounds.vert.high);
	//Если в результате зумминга мы всё ещё находимся в пределах текущего тайла
	if (is_out_of_cur_tile)
		return false;
	HV_Info<double> view_ratio = { cur_tile_bounds.hor.delta() / view.hor.delta(),
								   cur_tile_bounds.vert.delta() / view.vert.delta() };
	return (view_ratio.hor < zoom_step_sqrt_ * zoom_step_sqrt_) && (view_ratio.vert < zoom_step_sqrt_ * zoom_step_sqrt_);
}

//Нужно ли пересоздавать/переключать тайл. Границы читаем без замка тайла: их
//меняет только пересоздание тайла в рабочем потоке.
bool ChartTiler::NeedTileSwitch(const HorVerLim<double>& view_bounds, const HorVerLim<double>& base_bounds) const
{
	return (tiles_[0]->GetValBounds() != base_bounds) || !IsTileAppropriate(tiles_[tile_id_], view_bounds, base_bounds);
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
void ChartTiler::UpdateTileView(const HorVerLim<double>& view_bounds, const HorVerLim<double>& base_bounds)
{
	auto view = view_bounds;
	if (tile_kind_ != TileKind::kSpg) view.vert = base_bounds.vert;
	if (IsTileAppropriate(tiles_[tile_id_], view, base_bounds)) //Если текущий тайл подходит - выходим! (лучший вариант)
		return;

	auto calculate_new_bounds = [&](const Limits<double>& passed, const Limits<double>& base) -> Limits<double> {
		const double supposed_side_delta = passed.delta() * (zoom_step_sqrt_) / 2; //На сколько должно увеличиться с каждой стороны
		Limits<double> new_bounds = { std::max((passed.mid() - supposed_side_delta), base.low),
			std::min((passed.mid() + supposed_side_delta), base.high) };
		return new_bounds;
	};
	HorVerLim<double> new_bounds = { calculate_new_bounds(view.hor, base_bounds.hor),
										calculate_new_bounds(view.vert, base_bounds.vert) };

	if (new_bounds == base_bounds) { // Нулевой тайл у нас под базу
		tiles_[0]->UpdateFromTile(tiles_[1].get());
		tiles_[0]->is_data_updated_ = true;
		AQUA_LOG_INFO(gui) << "new tile id: " << 0;
		tile_id_ = 0;
		return;
	}

	// Тайлов всего два (базовый + текущий), поэтому новый текущий тайл собираем
	// из старого текущего (если он был не базовым) и добиваем из базы.
	const int old_tile_id = tile_id_;
	auto new_tile = tiles_[old_tile_id]->RecreateWithBounds(new_bounds);
	if (old_tile_id != 0)
		new_tile->UpdateFromTile(tiles_[0].get());
	tiles_[1] = std::move(new_tile);
	tiles_[1]->is_data_updated_ = true;
	AQUA_LOG_INFO(gui) << "new tile id: " << 1;
	tile_id_ = 1;
}

void ChartTiler::UpdateBounds(const HorVerLim<double>& view_bounds, const HorVerLim<double>& base_bounds)
{
	//Обычный темп: тайл не меняется - не берём замок тайла, чтобы не ждать отрисовку
	if (!NeedTileSwitch(view_bounds, base_bounds))
		return;
	tbb::spin_mutex::scoped_lock tile_locker(presenter_.TileMutex());
	UpdateTileBase(base_bounds);
	UpdateTileView(view_bounds, base_bounds);
	ApplyWaterfallConfig(); // recreated tiles (on zoom) must keep the waterfall config
	presenter_.SetTarget(tiles_[tile_id_].get());
	presenter_.Invalidate(); //кадр прошлого тайла уже не тот, но экран не гасим - поток дорисует
}

const QPixmap& ChartTiler::GetRelevantPixmap()
{
	//1. Обычный темп: раз в тик заказываем поток кадр (и проверку тайла). Заказываем
	//   всегда - данные обновляются и без смены вида (иначе картинка замирает).
	if (image_update_timer_.elapsed() > 1000 / fps_default_)
	{
		image_update_timer_.restart();
		presenter_.Request();
	}
	//2. В GUI не рисуем: на экран идёт готовый кадр из кэша, а Present закажет
	//   новый кадр рабочему потоку (он же переключит тайл под вид).
	return presenter_.Present();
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
	presenter_.Request();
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