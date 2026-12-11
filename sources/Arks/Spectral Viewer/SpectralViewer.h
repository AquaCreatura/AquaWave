#pragma once
#include "Arks/Scope Analyzer/ScopeAnalyzer.h"
#include "special_defs/spectral_viewer_defs.h"
#include "Window/spectral_viewer_window.h"
#include "Utilities/QueuedProcessor.h"

#include <qpointer.h>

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
		static aqua::ArkInfo StaticArkInfo();
		static void RegisterArk();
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
	};
}

