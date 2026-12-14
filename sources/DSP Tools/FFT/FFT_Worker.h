#pragma once

#include <ipps.h>

#include <bit>
#include <vector>

// Возвращает ближайшую степень двойки, не меньшую n (0 для n <= 0).
inline int GetPow2Closest(int n) {
    if (n <= 0) return 0;
    return static_cast<int>(std::bit_ceil(static_cast<unsigned>(n)));
}

// Требуется только после прямого БПФ для центрирования спектра
void SwapHalfes(const Ipp32fc* input_data, Ipp32fc* output_data, int data_size);
void SwapHalfes(const std::vector<Ipp32fc>& input_data, std::vector<Ipp32fc>& output_data);
void SwapHalfes_I(std::vector<Ipp32fc>& input_data); // In-place swap

class FFT_Worker {
public:
    FFT_Worker();

    ~FFT_Worker();

    // initial_data_size: Предполагаемый размер данных для БПФ.
    //      Класс найдет ближайшую степень двойки для этого размера.
    // swap_output_on_forward: Если true, выполняется обмен половинами после прямого БПФ.
    bool Init(int initial_data_size, const bool swap_output_on_forward = true);

    bool EnableSwapOnForward(const bool do_enable);
    void Reset();

    // При несовпадении размера с инициализированным — повторная инициализация.
    bool ForwardFFT(const std::vector<Ipp32fc>& input_data, std::vector<Ipp32fc>& output_data);
    bool ForwardFFT(const Ipp32fc* input_data, int input_data_size, Ipp32fc* output_data, int output_data_size);

    // При несовпадении размера с инициализированным — повторная инициализация.
    bool InverseFFT(const std::vector<Ipp32fc>& input_data, std::vector<Ipp32fc>& output_data);
    bool InverseFFT(const Ipp32fc* input_data, int input_data_size, Ipp32fc* output_data, int output_data_size);

private:
    // Common preamble for the vector-based FFT entry points: (re)initialise for
    // the input size and make sure the output buffer is large enough.
    bool PrepareBuffers(const std::vector<Ipp32fc>& input_data, std::vector<Ipp32fc>& output_data);

    int fft_size_;                      // Размер БПФ (ближайшая степень 2)
    int fft_order_;                     // Порядок БПФ (log2(fft_size_))
    bool swap_output_on_forward_;       // Флаг: выполнять ли обмен половинами после прямого БПФ

    // Указывает на данные внутри p_fft_spec_mem_.
    IppsFFTSpec_C_32fc* pFFTSpec_;      
    
    std::vector<Ipp8u> p_fft_spec_mem_;     // Память для структуры спецификации FFT
    std::vector<Ipp8u> temp_init_buffer_;   // Временный буфер для ippsFFTInit_C_32fc
    std::vector<Ipp8u> fft_work_buf_;       // Рабочий буфер для ippsFFTForw/Inv_CToC_32fc
    
    // Выделяется один раз при инициализации, чтобы избежать постоянных аллокаций.
    std::vector<Ipp32fc> temp_swap_buffer_; 
};
