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

        // Band setup, IN/OUT. On the way in it is the consumer's request: carrier,
        // sample rate, bandwidth, block size and the SDR working mode
        // (InitParams::sweep_mode - lock vs sweep). On kInitiate the receiver
        // OVERWRITES it with the parameters it actually established, which may
        // differ from the request: a real receiver often only decimates relative
        // to its master clock (output rate = clock/N) or tunes the carrier to a
        // grid rather than Hz-exact. After PostDove(kInitiate) the consumer MUST
        // configure itself from this setup (now the established values), not from
        // the values it originally sent. This is the debugging seam for real SDR
        // integration. The viewer asks to sweep the whole span; recording and
        // demodulation leave sweep_mode false and get a fixed tuning.
        aqua_opt<aqua::InitParams> setup;
    };
}

#endif // SDR_SRC_DEFINES
