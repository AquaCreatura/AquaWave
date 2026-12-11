#pragma once
#ifndef FILE_SRC_DEFINES
#define FILE_SRC_DEFINES
#include "Arks/Interfaces/special_defs/sdr_source_defs.h"

#include <ipps.h>
#include <qstring.h>

#include <stdint.h>

using namespace utility_aqua;
namespace file_source
{
    // File-source description: the interface-level description plus everything
    // that is specific to a file. Assigning it to aqua::SourceDescription slices
    // it down to the interface part, so nodes never see file specifics.
    struct FileSourceDescription : public aqua::SourceDescription
    {
        int64_t     count_of_samples{ 0 };
        IppDataType data_type_{ ipp16sc };
        QString     file_name_;
        bool        is_signal{ true };
        size_t      first_sample_offset{ 0 };

        // SDR-imitation configuration (persisted in the scheme). Turning it on
        // makes the node behave like an SDR *receiver*: the whole file bandwidth
        // is the tunable RF span. `sdr_samplerate_hz` is the receiver's output
        // rate per channel; its maximum is the file sample rate. When it equals
        // (or exceeds) the file rate the receiver is locked on the full band;
        // when the user lowers it the receiver *sweeps* the span, hopping from
        // channel to channel. No separate sweep flag or frequency offset is
        // needed - the rate alone selects lock vs sweep.
        bool        sdr_imitation{ false };
        int64_t     sdr_samplerate_hz{ 0 }; // 0 => whole file band (locked)
        int         sweep_pause_msec{ 200 }; // dwell per channel while sweeping (visibility)
    };

    // File-source flavour of the generic request. Everything file-specific lives
    // here: positions, ranges and the file description. Only the spectrogram
    // (SpgRequester) and the file sink (SelectionWriter) use it for fine-grained
    // reads; every other node talks to the file source through
    // sdr_source::SdrDove and lets it resolve the range itself.
    struct FileSrcDove : public sdr_source::SdrDove
    {
        enum SpecThought : int64_t
        {
            kAskChunkAround     = 1 << 12, // one chunk around `position`
            kAskChunksInRange   = 1 << 13, // one pass over `time_bounds`
            kSetFileName        = 1 << 20, // set file from command line
            kGetFileDescription = 1 << 21, // fill `file_descr`
        };
        FileSrcDove() = default;
        FileSrcDove(thoughts_list passed_thought) { special_thought = passed_thought; };

        // Explicit file-relative range [0, 1] used by kAskChunksInRange.
        aqua::Limits<double> time_bounds{ 0., 1. };
        // Normalised [0, 1] position used by kAskChunkAround.
        double position{ 0. };
        // Full file description, filled by the file source on kGetFileDescription.
        aqua_opt<FileSourceDescription> file_descr;
    };

    inline size_t GetSampleSize(IppDataType type)
    {
        switch (type) 
        {
            case ipp1u:    return 1;
            case ipp8u:    return 1;
            case ipp8uc:   return 2; // комплексный: 2 * 1 байт
            case ipp8s:    return 1;
            case ipp8sc:   return 2; // комплексный: 2 * 1 байт
            case ipp16u:   return 2;
            case ipp16uc:  return 4; // комплексный: 2 * 2 байта
            case ipp16s:   return 2;
            case ipp16sc:  return 4; // комплексный: 2 * 2 байта
            case ipp32u:   return 4;
            case ipp32uc:  return 8; // комплексный: 2 * 4 байта
            case ipp32s:   return 4;
            case ipp32sc:  return 8; // комплексный: 2 * 4 байта
            case ipp32f:   return 4;
            case ipp32fc:  return 8; // комплексный: 2 * 4 байта
            case ipp64u:   return 8;
            case ipp64uc:  return 16; // комплексный: 2 * 8 байт
            case ipp64s:   return 8;
            case ipp64sc:  return 16; // комплексный: 2 * 8 байт
            case ipp64f:   return 8;
            case ipp64fc:  return 16; // комплексный: 2 * 8 байт
            default:       return 0; // неопределенный или неподдерживаемый тип
        };
    };
}

#endif // FILE_SRC_DEFINES
