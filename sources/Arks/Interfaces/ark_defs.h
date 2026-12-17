#pragma once
#ifndef ARK_DEFINES
#define ARK_DEFINES




#include "aqua_defines.h"
#include "Utilities/utility_aqua.h"

#include <ipps.h>
#include <qpointer.h>
#include <qwidget.h>

#include <list>
#include <memory>
#include <vector>

namespace aqua
{
    class ArkInterface;

    template <typename W>
    struct WeakPtrHash {
        std::size_t operator()(const std::weak_ptr<W>& wp) const {
            auto sp = wp.lock();
            return std::hash<W*>()(sp.get());
        }
    };
    template <typename W>
    struct WeakPtrEqual {
        bool operator()(const std::weak_ptr<W>& lhs, const std::weak_ptr<W>& rhs) const {
            return !lhs.owner_before(rhs) && !rhs.owner_before(lhs);
        }
    };



    typedef  std::shared_ptr<ArkInterface> ArkSptr;
    typedef  std::weak_ptr  <ArkInterface> ArkWptr;
    typedef  std::list<ArkSptr>            StrongFleet;
    typedef  std::list<ArkWptr>            WeakFleet;
 
    enum ArkType
    {
        kUnknown		= 0,
        kSpectrumDpx	= 1,
        kFileSource		= 2,
        kStaticSpg		= 3,
        kSpectralViewer	= 4,
        kScopeAnalyser	= 5,
        kConstellation  = 6,
        kSelectionWriter = 7,
        kCcmDemodulator = 8,
        kSdrImmitator	= 9,   // FileSource with the SDR-imitation mode enabled
        kWaterfall		= 10,  // streaming (live) spectrogram element
    };

    // Coarse functional family of an ark. Schemes (and, in the future, DLL
    // plugins) use it to reason about nodes generically ("any source may feed
    // any analyzer") instead of hard-coding ArkType comparisons.
    //
    // Category and concrete type are independent axes (prompt 2.2): adding a new
    // node never requires inventing a new category if its role already exists.
    // kSdr is its own category precisely so that consumers (the Spectral Viewer's
    // chart choice, the File Sink's continuous-record mode) can recognise *any*
    // SDR receiver - built-in imitator or third-party DLL - by category alone,
    // without knowing its type identifier (prompt 5.1 / 3.1).
    enum class ArkCategory
    {
        kUnknown = 0,
        kSource,        // produces a signal stream from a finite file source
        kSdr,           // produces a continuous RF stream (receiver / imitator)
        kAnalyzer,      // visualizes / analyzes a stream
        kDemodulator,   // extracts modulation from a stream
        kSink,          // stores / writes a stream out
        kElement,       // internal element, not placeable on a scheme
    };

    // Number of connection points an ark exposes. Counts may be zero: a file
    // sink has no outputs, a pure source has no inputs.
    struct ArkPortCounts
    {
        int inputs{ 0 };
        int outputs{ 0 };
        int commands{ 0 };
    };

    // Result of ArkInterface::GetType(): the category plus the concrete type
    // identifier. The identifier is known inside this project; everything
    // beyond it is the plugin author's problem.
    struct ArkTypeDescr
    {
        ArkCategory category{ ArkCategory::kUnknown };
        ArkType     type{ kUnknown };
    };

    // Static, instance-independent description of an ark. Every node must be
    // able to produce it without being wired into a scheme: this is what a
    // future DLL entry point will export (see Scheme/ArkRegistry.h).
    struct ArkInfo
    {
        ArkTypeDescr    type;
        const char*     key{ "" };          // stable persistence id ("file_source")
        const char*     title{ "Node" };    // user-visible name
        const char*     icon_path{ "" };    // qrc resource path, may be empty
        ArkPortCounts   ports;
    };

    // A stream source, in the category sense: file sources, SDR receivers and
    // their imitators all qualify. Nodes use this instead of comparing against
    // concrete ArkTypes, so new source kinds plug in without touching sinks.
    inline bool IsSignalSource(const ArkTypeDescr& descr)
    {
        return descr.category == ArkCategory::kSource
            || descr.category == ArkCategory::kSdr;
    }

    // True only for continuous RF sources (real receivers and the SDR imitator),
    // i.e. a source whose stream has no finite file end. Consumers key their
    // SDR-specific behaviour (live waterfall, open-ended recording) on this so a
    // new SDR node needs no change to them (prompt 5.1 / 9).
    inline bool IsSdrSource(const ArkTypeDescr& descr)
    {
        return descr.category == ArkCategory::kSdr;
    }




    // Describes what data_vec of a DataInfo actually holds, so every consumer
    // interprets the bytes correctly. Replaces the old boolean `spectrum_ready`.
    //   kBinary   - opaque raw bytes (no DSP interpretation available)
    //   k16sc     - signed 16-bit complex IQ (Ipp16sc)
    //   k32fc     - 32-bit float complex IQ (Ipp32fc)
    //   kReadyFFT - already-computed dB spectrum (float bins), no FFT needed
    enum class DataCategory
    {
        kBinary = 0,
        k16sc   = 1,
        k32fc   = 2,
        kReadyFFT = 3,
    };

    struct DataInfo
    {
    public:
        aqua::freq_params    freq_info_;
        std::vector<uint8_t>    data_vec;
        double                  time_point{ 0. };
        DataCategory            data_category{ DataCategory::k32fc };
    };


    struct WorkBounds
    {
		Limits<double>  source {0.,1.};
        Limits<double>  scaled {0.,1.};
    };

	// Interface-level description of a signal source. It is deliberately free
	// of any file-source specifics (file name, sample count/offset, ...): those
	// live in file_source::FileSourceDescription and are fetched on demand with
	// file_source::FileSrcDove::kGetFileDescription.
	struct SourceDescription
	{
		int64_t     carrier_hz{ 0 };
		int64_t     samplerate_hz{ 100'000 };
		double		bw_ratio_{ 0.9 };
	};
    struct SourceArk
    {
        ArkWptr ark;
		SourceDescription descr;
    };
	struct InitParams
	{
		int64_t     carrier_hz		{ 0 };
		int64_t     samplerate_hz	{ 1'000 };
		int64_t		banwidth_hz		{ 1'000 };
		int			chunk_size		{ 1024 };
		// SDR-imitator working mode (prompt 3.2). When the source is an SDR
		// receiver: false = lock on one carrier and stream it; true = sweep the
		// whole span channel by channel. It travels with the request's setup, so
		// a viewer asks for sweep while recording / demodulation ask for a fixed
		// tuning. No separate user checkbox - the SDR-imitation mode itself makes
		// sweeping available.
		bool        sweep_mode		{ false };
	};

	struct DoveParrent
	{
		//thoughts can be implemented with (|) ~ (OR)
		typedef int64_t thoughts_list;

		ArkSptr sender; //who sent a dove
		enum DoveThought : int64_t
		{
			kNothing = 0,                                //Ignore thought
			kAddSource = 1 << 0, kAddSink = 1 << 1, kRemoveSink = 1 << 2, kRemoveSource = 1 << 3,   
			kAddCmd	   = 1 << 4, kRemoveCmd = 1 << 5, kGetWindow = 1 << 6, kReset = 1 << 7, 
			kGetDescription = 1 << 8, kActivate = 1 << 9, kDeactivate = 1 << 10, kStart = 1 << 11,
			kStop = 1 << 12,
			kSpecialThought = 1i64 << 60
		};

		DoveParrent() {
			base_thought = kSpecialThought;
		}
		DoveParrent(DoveThought thought) {
			base_thought = thought;
		}

		thoughts_list                                   base_thought = kSpecialThought; //Basic 
		thoughts_list                                   special_thought{ 0 }; //Child
		ArkSptr                                         target_ark; //To operate with another ark
		QPointer<QWidget>								show_widget; //Pointer to the dialog
		utility_aqua::aqua_opt<SourceDescription>		description;
		virtual ~DoveParrent() = default;  // virtual destructor to make polymorphic inheritance
	};

	using DoveSptr = std::shared_ptr<DoveParrent>;

}

#endif // ARK_DEFINES
