#pragma once
#include "GUI/gui_defs.h"

#include <memory>

using namespace aqua_gui;

// Which flavour of tile this is. Replaces the old is_spg_/is_waterfall_ flags and
// drives both tile construction (RecreateWithBounds) and the tiler's per-axis
// behaviour (e.g. whether the vertical axis is zoomable).
enum class TileKind { kDpx, kSpg, kWaterfall };


class TileInterface {
public:
	using uptr = std::unique_ptr<TileInterface>;
	// Polymorphic base stored/destroyed through std::unique_ptr<TileInterface>
	// (ChartTiler::tiles_, RecreateWithBounds). Without a virtual destructor the
	// derived tile's destructor is never run and delete uses the base size ->
	// undefined behaviour / heap corruption at teardown.
	virtual ~TileInterface() = default;
	void					SetValBounds			( HorVerLim<double> bounds );
	HorVerLim<double>		GetValBounds			() const;
	void					SetImageSize			(const HV_Info<size_t> size);
	const HV_Info<size_t>	GetImageSize			() const;
	std::unique_ptr<TileInterface>	RecreateWithBounds(const HorVerLim<double>& bounds) const;

	virtual void			SetData					( const draw_data& data							   ) = 0;
	virtual void			UpdateFromTile			(const TileInterface* passed_data) = 0; 	// + Update From current?...
	virtual void			UpdateQimage			( dynamic_qimage& dyn_qimage, const Limits<double> &power_bounds) = 0;
	virtual void			Reset					() = 0;
	// Маленькая картинка для мини-карты: сэмплирует данные тайла по мировым
	// границам world_bounds в image. Только чтение, без побочных эффектов.
	// false - актуальных данных в тайле нет, картинка невалидна.
	virtual bool			DrawOverview			( QImage& image, const HorVerLim<double>& world_bounds, const Limits<double>& power_bounds ) const { return false; }

protected:
	// Map a dB value to colour over the explicit normalization range [low, high].
	// Shared by the static spectrogram and the waterfall.
	argb_t					NormValueToColor		( double value_db, const Limits<double>& range ) const;

public:
	std::atomic_bool	is_data_updated_;
	HorVerLim<double>	val_bounds_; 
	double last_average_density_{ 0.0 };
	float  max_density_{ 0.0 };

	std::vector<bool>	relevant_vec_;	// Актуальна ли колонка
protected:
	HV_Info<size_t>		data_size_;
	bool				is_rotated_{ false };
	TileKind			tile_kind_{ TileKind::kDpx };
	bool				need_decay_ = true;
};
