#pragma once
#include "Arks/Interfaces/base_impl/ark_base.h"
#include "Scheme/ArkRegistry.h"
#include "DSP Tools/Localiser/HarmonicEstimator.h"
#include "DSP Tools/Resampler/ResamplersImpl/MR Resampler/MultiRateResampler.h"
#include "Utilities/file_helpers.h"
#include "Utilities/QueuedProcessor.h"
#include "window/scope_analyzer_window.h"

#include <qpointer.h>
#include <atomic>
#include <vector>

using namespace aqua;
using namespace analyzer;
namespace scope_analyzer
{
class ScopeAnalyzer : public aqua::ArkBase
{
	Q_OBJECT
public:
	ScopeAnalyzer();
	~ScopeAnalyzer();
		virtual bool		SendData(aqua::DataInfo const& data_info) override;
		virtual bool		PostDove(aqua::DoveSptr const & sent_dove) override;
		aqua::ArkTypeDescr GetType() const override;
		aqua::ArkInfo GetArkInfo() const override;
		static aqua::ArkInfo StaticArkInfo();
		static void RegisterArk(std::vector<scheme::ArkRegistration>& out);
protected:
	void ActivateNode(const bool do_activate);
	void UpdateHarmonicInfo();
	// Передаёт встроенному демодулятору (и CCM-демодуляторам командной связи)
	// выделение и текущие оценки (сообщением kInitialise).
	void SendDemodInitialise();
	bool Reload();
	bool Restart();
	void SetNewFftOrder(int n_fft_order);
protected:
	struct chart_info : ArkInterface::sptr{
		chart_info& operator=(const ArkInterface::sptr& other) {
			ArkInterface::sptr::operator=(other);
			return *this;
		}
		bool				need_resampler = true;
		// График сам управляет источником (демодулятор со своей кнопкой
		// Start/Stop): ScopeAnalyser не кормит его данными и не биндит на себя.
		bool				self_driven = false;
	};
	SourceArk						source_info_;
	Limits<double>					selection_time_bounds_;
	Limits<double>					selection_freq_bounds_;
	SourceDescription				selection_descr_;
	// Sample count of the underlying source, fetched from the file source on
	// demand (the interface description no longer carries it).
	int64_t							source_count_of_samples_{ 0 };
	int64_t							resampled_samplerate_;
	QTimer							info_timer_;
	bool							is_active_{ false };

	QPointer<ScopeAnalyzerWindow>	window_;
	HarmonicEstimator				estimator_;
	// Read by the data worker thread, written from the GUI (FFT order change).
	std::atomic<int64_t>			n_fft_{ 1024 * 2 };
	std::map<analz_chart_type, chart_info> charts_;
	FileWriter						cur_writer_;

	aqua_resampler::MultiRateResampler	resampler_;
	aqua::DataInfo					resampled_unit_;
	std::vector<Ipp32fc>				resampled_buff_;
	// Decouples analysis from the source reader thread.
	aqua::QueuedProcessor			data_queue_;
	bool							inner_attached_{ false };
	bool							demod_attached_{ false };
};



}
