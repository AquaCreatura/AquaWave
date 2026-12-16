#pragma once
#include "Arks/Interfaces/ark_interface.h"
#include "GUI/Tools/Chart drawers/SelectionDrawer.h"

#include <stdint.h>

using namespace utility_aqua;
namespace dpx_core {
	enum class kDpxChartType {
		kFFT = 0,
		kACF = 1,
		kEnvelope = 2,
		kPhasor = 3,
		kPower4x = 4,
		kHarmonic = 5
	};
}
namespace spectral_viewer
{
    // Smallest FFT size the viewer offers, as a power of two (1 << kMinFftOrder).
    // Kept low so even a tiny recording (a few dozen samples) still gets a spectrum.
    constexpr int kMinFftOrder = 2; // n_fft = 4


    struct SpectralDove : public aqua::DoveParrent
    {
		SpectralDove() = default;
		SpectralDove(int passed_thought) { special_thought = passed_thought; };
        enum SpecThought : int64_t
        {
            kUnknown = 0, 
            kSetFFtOrder = 1,
			kSetSelectionHolder = 2,
			kAskSelection = 4, //File source asks for the current time selection [0,1]

        };
        aqua_opt<int> fft_order_;
		aqua_opt<std::shared_ptr<aqua_gui::SelectionHolder>> sel_holder;
		// Current time selection as a file-relative [0,1] range. Filled by the
		// Spectral Viewer when it receives kAskSelection.
		aqua_opt<aqua::Limits<double>> selection_ratio;
    };

}
