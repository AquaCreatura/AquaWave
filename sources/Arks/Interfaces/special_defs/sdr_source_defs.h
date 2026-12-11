#pragma once
#ifndef SDR_SRC_DEFINES
#define SDR_SRC_DEFINES

#include "Arks/Interfaces/ark_interface.h"

#include <stdint.h>

using namespace utility_aqua;

namespace sdr_source
{
    // Generic request addressed to any signal source (a file source, an SDR
    // receiver, ...). It knows nothing about files, ranges or positions: it only
    // asks the source to (re)start with a band setup, or to change the block
    // size. `kInitiate` means "start streaming the source's active range" and a
    // concrete source decides what that range is. Concrete sources derive from
    // this dove and add their own specifics (see file_source::FileSrcDove).
    struct SdrDove : public aqua::DoveParrent
    {
        enum SpecThought : int64_t
        {
            kUnknown      = 0,
            kInitiate     = 1 << 0, // (re)initialise the reader with setup and stream
            kSetChunkSize = 1 << 1, // change the block size
        };

        SdrDove() = default;
        SdrDove(thoughts_list passed_thought) { special_thought = passed_thought; }

        // Band request: carrier, sample rate, bandwidth and block size.
        aqua_opt<aqua::InitParams> setup;

        // When true (and the source is an SDR imitator) the source sweeps the
        // whole span - hopping channel to channel - instead of streaming a single
        // fixed tuning. The Spectral Viewer sets this; recording and demodulation
        // leave it false and get steady blocks at their requested carrier.
        bool sweep_mode{ false };
    };
}

#endif // SDR_SRC_DEFINES
