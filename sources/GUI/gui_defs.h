#pragma once
#include "aqua_defines.h"

#include <qimage.h>

#include <atomic>
#include <vector>

using namespace aqua;
namespace aqua_gui
{
typedef uint32_t argb_t;
//Height / Width descr
template <typename W, typename H = W>
struct HV_Info
{
    HV_Info& operator=(const HV_Info<W, H>& right) 
    {
        hor = right.hor;
        vert   = right.vert;
        return *this;
    }
    const bool operator==(const HV_Info<W, H>& right) const
    {
        return (hor == right.hor) && (vert == right.vert);
    }
    bool operator!=(const HV_Info<W, H>& right) const
    {
        return !((*this) == right);
    }
    HV_Info<W, H> operator-(const HV_Info<W, H>& right)
    {
        HV_Info<W> res;
        res.hor  = {hor - right.hor};
        res.vert    = {vert   - right.vert};
        return res;
    }
    HV_Info<W, H> operator+(const HV_Info<W, H>& right)
    {
        HV_Info<W> res;
        res.hor  = {hor + right.hor};
        res.vert    = {vert   + right.vert};
        return res;
    }
    W hor = W();
    H vert   = H();
};
template <typename T>
using HorVerLim = HV_Info<Limits<T>>;

enum class ChartDomainType
{
	kFreqDomain,    // Default АЧХ
	kTimeFrequency, // Частотно временная область
	kTimeDomain,    // Амплитудно временная область
	kAnalyzeDomain, // График для анализа
	kWaterfall,     // Live time-scrolling spectrogram: frequency on X, time on Y
};


struct ChartScaleInfo
{   
	ChartScaleInfo(ChartDomainType passed_domain) { val_info_.domain_type = passed_domain; }
	ChartScaleInfo() = default;
    struct PixelScale
    {
        HV_Info<int> widget_size_px;
        //chart area size, excluding margin
        HV_Info<int> chart_size_px ;
		HV_Info<int> margin_px{ 0, 0 };
    };
    struct ValueScale
    {
        //if bounds are changed
        HorVerLim<double>                    min_max_bounds;
		HorVerLim<double>                    work_bounds;
        HorVerLim<double>                    view_bounds;
		bool								 need_reset_scale{false};
		HV_Info<double>						 max_zoom_koeffs{20., 20.};
		ChartDomainType						 domain_type;
		// History of the outer ranges replaced by Enter (scan-range boundaries).
		std::vector<HorVerLim<double>>		 bound_history;
		// Minimap area: scale of the last ENTER zoom (falls back to min_max_bounds).
		HorVerLim<double>					 map_bounds{ { 0., 0. }, { 0., 0. } };
    };
    PixelScale pix_info_;
    ValueScale val_info_;
	int64_t	   n_fft_;
	// Vertical power bounds for DPX / normalization range in dB for SPG and
	// waterfall; atomic because charts update it while tiles render.
	std::atomic<Limits<double>> power_bounds_{ { 0., 0. } };
};
/*
Когда qimage выступает в роли обёртки
*/
struct dynamic_qimage
{
    // Members are destroyed in reverse declaration order. The QImage wraps the
    // vector's pixel buffer (non-owning); Qt requires that buffer to stay valid
    // for the whole life of the QImage. Declaring `data` FIRST makes `qimage`
    // destroyed BEFORE `data`, so the buffer is alive when the QImage is torn
    // down. The old order freed the buffer first -> use-after-free / heap
    // corruption at teardown.
    std::vector<argb_t>     data;
    QImage                  qimage;
	HV_Info<size_t>         size;
};

struct draw_data
{
    std::vector<float>  data;           //Данные, которые планируем отрисовать 
    Limits<double>      freq_bounds;    //Границы в частотной области наших данных
    double              time_pos;       //Временная метка наших данных
    int64_t             carrier_hz{ 0 }; //Несущая блока (для сбороки строки водопада)
    int64_t             samplerate_hz{ 0 }; //Полоса блока в Гц (дорожки несущих в DataUnitMetaHolder)
};

struct selection_info {
	Limits<double> freq_bounds;
	Limits<double> time_bounds;
	Limits<double> power_bounds;

	bool is_finished = true;
};


}
