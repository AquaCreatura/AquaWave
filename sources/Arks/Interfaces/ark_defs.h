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
    };




    struct DataInfo
    {
    public:
        aqua::freq_params    freq_info_;
        std::vector<uint8_t>    data_vec;
        double                  time_point;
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
