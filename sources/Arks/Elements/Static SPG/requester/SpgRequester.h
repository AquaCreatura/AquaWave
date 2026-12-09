#pragma once
#include "Arks/Interfaces/ark_interface.h"
#include "GUI/Tools/Chart tiler/ChartTiler.h"

#include <future>

using namespace aqua;
namespace spg_core
{
//Class, which request data from the file source
class SpgRequester : public QObject
{
    Q_OBJECT
public:
    SpgRequester(const ChartTiler& tiler, const ChartScaleInfo& scale_info);
	~SpgRequester();
    void Initialise	 (const ArkWptr& file_source, const ArkWptr& ark_spg);
	void StartProcess(bool do_start);
	// Requests the worker to finish and waits for it to stop. Always safe to
	// call, even if the worker was never started or is already stopped.
	void Stop();
protected:
	void LoopProcess();
    struct request_params
    {
        double  time_point      = 0.5;
        int64_t data_size       = 1024;
        bool    need_request    = false; 
    };
    bool SendRequestDove(const request_params& req_info);
    request_params GetRequestParams();
protected:
    ArkWptr                     ark_spg_;
    ArkWptr                     ark_file_src_;
	const ChartScaleInfo&		scale_info_;
    const ChartTiler&           tiler_;
    std::vector<int>            base_draw_locations_;
    std::vector<int>            spec_draw_locations_;

	std::atomic_bool	is_running_process_	{false};
	std::future<void>	process_anchor_;

	int 				last_sent_positions_[15];
	int					sent_positions_counter_{ 0 };
};


}
