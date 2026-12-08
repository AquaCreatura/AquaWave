#include "SpgRequester.h"

#include "special_defs/file_souce_defs.h"

#include <thread>

using namespace spg_core; // Используем пространство имён dpx_core

spg_core::SpgRequester::SpgRequester(const ChartTiler& tiler, const ChartScaleInfo& scale_info) :
    tiler_(tiler), scale_info_(scale_info)
{
}

spg_core::SpgRequester::~SpgRequester()
{
	Stop();
}



void spg_core::SpgRequester::Initialise(const ArkWptr & file_source, const ArkWptr & ark_spg)
{
	Stop();
    ark_file_src_   = file_source;
    ark_spg_        = ark_spg;
	StartProcess(true);
}



void spg_core::SpgRequester::StartProcess(bool do_start)
{
	if (do_start) {
		if (is_running_process_) return; // уже работает
		// Освобождаем предыдущую (уже завершённую) задачу перед переиспользованием якоря.
		if (process_anchor_.valid())
			process_anchor_.wait();
		is_running_process_ = true;
		process_anchor_ = std::async(std::launch::async, [this] {
			this->LoopProcess();
		});
	}
	else {
		Stop();
	}
}

void spg_core::SpgRequester::Stop()
{
	// Просим поток завершиться и ВСЕГДА дожидаемся его. Реквестер держит ссылки
	// на график (tiler/scale info), поэтому он не должен работать после того,
	// как график будет уничтожен.
	is_running_process_ = false;
	if (process_anchor_.valid())
		process_anchor_.wait();

	for (auto &it : last_sent_positions_) it = -1;
	sent_positions_counter_ = 0;
	base_draw_locations_.clear();
}

void spg_core::SpgRequester::LoopProcess()
{
	while (is_running_process_) {
		// Исключение из рабочего потока не должно убивать поток/ломать состояние:
		// во время закрытия арки и тайлы могут быть уже уничтожены.
		try {
			const auto request_info = GetRequestParams();

			if (!SendRequestDove(request_info)) {
				std::this_thread::sleep_for(std::chrono::milliseconds(100));
			}
		}
		catch (...) {
			std::this_thread::sleep_for(std::chrono::milliseconds(100));
		}
	}
}




bool spg_core::SpgRequester::SendRequestDove(const request_params & req_info)
{
	using namespace file_source;

    if(!req_info.need_request) return false;
    const auto file_src = ark_file_src_.lock();
    const auto base_ark = ark_spg_.lock();
    if(!file_src || !base_ark) return false;

    auto req_dove = std::make_shared<FileSrcDove>(FileSrcDove::kInitiate | FileSrcDove::kAskChunkAround);
    req_dove->target_ark        = base_ark;
	req_dove->time_bounds = { req_info.time_point, req_info.time_point };
	
	auto freq_bounds = scale_info_.val_info_.min_max_bounds.vert * 1.e6;
	auto &setup = *req_dove->setup.emplace();
	setup.chunk_size = req_info.data_size;
	setup.carrier_hz = freq_bounds.mid();
	setup.samplerate_hz = freq_bounds.delta();
    if (!file_src->PostDove(req_dove))
    {
        return false;
    }
    return true;
}

SpgRequester::request_params SpgRequester::GetRequestParams() {
    request_params req_info; // Initialize request parameters structure

	// The tiler lives on the GUI thread; it may already be gone (or its tile may
	// be recreated) while the worker is finishing, so validate before using it.
	const auto &cur_tile = tiler_.SpgGetTile();
	if (!cur_tile)
		return req_info;

	// GetValBounds() returns by value, so it must be stored (binding a reference
	// to a member of the temporary used to dangle).
	const HorVerLim<double> tile_bounds = cur_tile->GetValBounds();
	const Limits<double> &hor_bounds = tile_bounds.hor; // Horizontal value bounds
    const Limits<double> &src_bounds = scale_info_.val_info_.min_max_bounds.hor; // Source time bounds

    if (src_bounds.delta() <= 0.)
        return req_info;

    // Calculate normalized request bounds relative to source time bounds
    const Limits<double> req_bounds = {
        (hor_bounds.low		- src_bounds.low) / src_bounds.delta(),
        (hor_bounds.high	- src_bounds.low) / src_bounds.delta()
    };


	req_info.data_size = scale_info_.n_fft_;
	
    const int hor_size = static_cast<int>(cur_tile->GetImageSize().hor); // Horizontal data size
    const auto &relevant_vec = cur_tile->relevant_vec_; // Vector indicating relevant data points

    if (hor_size <= 0 || static_cast<int>(relevant_vec.size()) < hor_size)
        return req_info;

    // Generate pixel locations if not already computed for hor size
    if (static_cast<int>(base_draw_locations_.size()) != hor_size) {
        base_draw_locations_ = GetAssimLocationsVec(hor_size);
    }

    int res_draw_location = -1; // Initialize result pixel location as not defined

	auto IsLocationUsed = [&](int location) -> bool {
		for (auto it : last_sent_positions_)
			if (it == location) return true;
		return false;

	};
    // Find first non-relevant pixel location
	
    for (const auto location : base_draw_locations_) {
        if (location < 0 || location >= hor_size)
            continue;
        if (!relevant_vec[location]) {
            res_draw_location = location;
			if(!IsLocationUsed(location))
				break; 
        }
    }
	last_sent_positions_[sent_positions_counter_] = res_draw_location;
	sent_positions_counter_ = (sent_positions_counter_ + 1) % (sizeof(last_sent_positions_) / sizeof(last_sent_positions_[0]));

    // If all data is relevant, no request needed
    if (res_draw_location < 0) {
        return req_info;
    }

    // Calculate time point for request based on pixel position
    const double draw_pos_ratio = static_cast<double>(res_draw_location + 0.5) / hor_size;
	req_info.time_point = (req_bounds.low + draw_pos_ratio * req_bounds.delta()); // src_bounds.delta();

	req_info.need_request = true;
    return req_info; // Return completed request parameters
}

