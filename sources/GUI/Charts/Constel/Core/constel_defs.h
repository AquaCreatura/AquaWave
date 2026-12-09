#pragma once
#include "GUI/gui_defs.h"

#include <ipps.h>
#ifdef emit
#undef emit
#endif
#include <tbb/spin_mutex.h>
#define emit

#include <vector>

using namespace aqua;
using namespace aqua_gui;
namespace constel {


struct constellation_data
{
	typedef int DataType;
	int side_amplitude = 0; //Амплитуда в одну из сторону 2A + 1 = width = height
	int side_size = 0; //Длина одной стороны = 2 * side_amplitude + 1
	std::vector<DataType>   data;            // (Плотность) Хранилище данных (size = высота * ширина) (values can not be negative)
	// Доступ к строкам данных
	DataType* operator[](size_t row) {
		const int mid_row = side_amplitude + row;
		const int mid_column = side_amplitude;
		return &data[mid_row * side_size + mid_column];
	}
	int64_t count_of_points{0i64};
	tbb::spin_mutex redraw_mutex;
	float max_power {0.f}; //Реальная амплитуды, соответствущее амплитуде стороны.
	float averaged_amplitude{ 1.1f };

	// Опорные точки созвездия. Если заданы, масштаб берётся по ним (а не по
	// входящим данным) и они дорисовываются поверх данных.
	std::vector<Ipp32fc> pivots;
	bool has_pivots{ false };
	int  pivots_revision{ 0 }; // Меняется при SetPivots/ClearPivots (для кэша отрисовки).
};

}
