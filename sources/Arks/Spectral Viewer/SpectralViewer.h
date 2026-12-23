#pragma once
#include "Arks/Scope Analyzer/ScopeAnalyzer.h"
#include "Scheme/ArkRegistry.h"
#include "special_defs/spectral_viewer_defs.h"
#include "Window/spectral_viewer_window.h"
#include "Utilities/QueuedProcessor.h"
#include "DSP Tools/Pipelines/PipeInterface.h"

#include <qpointer.h>
#include <vector>

class ChartInterface;

namespace spectral_viewer {
	class SpectralViewer : public aqua::ArkBase
	{
		Q_OBJECT
	public:
		SpectralViewer();
		~SpectralViewer();
		virtual bool SendData(aqua::DataInfo const& data_info) override;
		virtual bool PostDove(aqua::DoveSptr const & sent_dove) override;
		aqua::ArkTypeDescr GetType() const override;
		aqua::ArkInfo GetArkInfo() const override;
		QJsonObject GetSettings() const override;
		void SetSettings(const QJsonObject& settings) override;
		static aqua::ArkInfo StaticArkInfo();
		static void RegisterArk(std::vector<scheme::ArkRegistration>& out);
	protected:
		bool Reload();
		void SetNewFftOrder(int n_fft_order);
		void StartSelectionRecord();
		void OnSelectionIsReady();

	protected:
		SourceArk									src_info_;
		QPointer<SpectralViewerWindow>				window_;
		std::shared_ptr<aqua::ArkInterface>      spectrum_;
		std::shared_ptr<aqua::ArkInterface>		spg_;
		std::shared_ptr<aqua::ArkInterface>		waterfall_;
		std::shared_ptr<aqua::ArkInterface>		scoper_;
		std::shared_ptr<aqua_gui::SelectionHolder>  selection_holder_;
		std::atomic_int64_t							n_fft_{ -1 };
		// Decouples DPX rendering from the source reader thread.
		aqua::QueuedProcessor						data_queue_;
		// The waterfall only needs data while an SDR source is connected; gating on
		// this avoids computing FFTs for a hidden chart in plain file mode.
		std::atomic_bool							waterfall_active_{ false };
		// The single shared FFT -> dB pipeline. The spectrum is computed ONCE here
		// (on the worker thread) and the ready result is handed to the spectrum and
		// waterfall elements, which then skip their own FFT (no duplicate compute).
		pipes::SimplePipeLine						fft_pipe_line_;
		// Inter-chart frequency-sync connections. Explicitly disconnected in the
		// tear them down as sibling widgets are destroyed in arbitrary order.
		QVector<QMetaObject::Connection>			freq_sync_connections_;
		// The chart widgets, kept to set their Enter/hard-scan-range policy per source
		// type (file -> soft zoom, SDR -> hard range) on reload.
		QPointer<ChartInterface>					dpx_chart_;
		QPointer<ChartInterface>					spg_chart_;
		QPointer<ChartInterface>					waterfall_chart_;
	};
}

