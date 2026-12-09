#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <iomanip>
#include <limits>
#include <regex>
#include <sstream>
#include <string>

namespace aqua_parse_tools
{
//AMOS 5_17E_LinkWay-S2_1137.01MHz 23312.5KHz.pcm 
    //CarrierID_synth_224kBd_host_oqpsk_896kBd_offs_0KHz_non_inv 3584.000KHz.pcm
//CarrierID_synth_224kBd_host_oqpsk_896kBd_offs_0KHz_non_inv 3584,000kHz.pcm
    inline bool get_samplerate_from_filename(const std::string& filename, int64_t& samplerate_hz)
    {
        // Ищем ВСЕ вхождения числа перед kHz
        static const std::regex symbol_rate_regex(
            R"((\d+[.,]?\d*)\s*kHz)",
            std::regex_constants::icase
        );

        auto begin = std::sregex_iterator(filename.begin(), filename.end(), symbol_rate_regex);
        auto end = std::sregex_iterator();

        if (begin == end) {
            return false;
        }

        // Берём ПОСЛЕДНЕЕ совпадение (символьная скорость всегда в конце перед расширением)
        std::smatch last_match;
        for (auto it = begin; it != end; ++it) {
            last_match = *it;
        }

        if (last_match.size() > 1) {
            std::string number_str = last_match[1].str();
            // Заменяем запятую на точку для корректного парсинга
            std::replace(number_str.begin(), number_str.end(), ',', '.');

            double khz = std::stod(number_str);
            samplerate_hz = static_cast<int64_t>(khz * 1e3);
            return true;
        }

        return false;
    }

inline bool get_carrier_from_filename(const std::string& filename, int64_t &carrier_hz)
{
    static const std::regex carrier_regex(
		R"(([+-]?\d+(?:\.\d+)?)\s*MHz)",
        std::regex_constants::icase
    );
    std::smatch match;
    if (std::regex_search(filename, match, carrier_regex) && match.size() > 1) {
        double mhz = std::stod(match[1].str());
        carrier_hz = static_cast<int64_t>(mhz * 1e6);
        return true;
    }
    return false;
}


inline void parse_filename(const std::string& filename, int64_t &carrier_hz, int64_t &samplerate_hz) 
{
    get_samplerate_from_filename(filename, samplerate_hz);
    get_carrier_from_filename(filename, carrier_hz);
}

inline std::string generate_filename(const int64_t carrier_hz,
                              const int64_t symbol_rate_hz,
                              const std::string& comment,
                              const std::string& extension = "pcm") 
{
    std::ostringstream oss;
    oss << comment;
    {
        oss << ' ' << std::fixed << std::setprecision(6) 
            << (carrier_hz / 1.e6) << "MHz";
    }
    {
        oss << ' ' << std::fixed << std::setprecision(3) 
            << (symbol_rate_hz / 1.e3) << "KHz";
    }
    oss << '.' << extension;
    return oss.str();
}



// Функция генерирует имя файла с датой, временем и комментариями
// Формат: "dd.mm.yyyy hh_mm_ss comment"
inline std::string gen_time_string(const std::string& comment = "") {
    // Получаем текущее время
    std::time_t t = std::time(nullptr);

    // Преобразуем время в локальное представление
    struct tm local_tm;
#if defined(_WIN32) || defined(_WIN64)
    localtime_s(&local_tm, &t);  // Безопасная версия для Windows
#else
    localtime_r(&t, &local_tm);  // Потокобезопасная версия для POSIX-систем
#endif

    // Буфер для формирования строки имени файла
    char buffer[64] = {0};
    // Форматирование: dd.mm.yyyy hh_mm_ss comment
    // Обратите внимание: local_tm.tm_mon хранит месяц от 0 до 11, tm_year – количество лет с 1900
    std::snprintf(buffer, sizeof(buffer), "%02d.%02d.%04d %02d_%02d_%02d %s",
                  local_tm.tm_mday, local_tm.tm_mon + 1, local_tm.tm_year + 1900,
                  local_tm.tm_hour, local_tm.tm_min, local_tm.tm_sec,
                  comment.c_str());
    
    return std::string(buffer);
}

inline double GetPrecission(double value) {
	return std::max(0.0, -1.0 * std::log10(value + std::numeric_limits<double>::epsilon()) + 3.0);
}

inline std::string ValueToString(double v, int precision, const char* divider = ",") {
	if (precision < 0) precision = GetPrecission(v);
	bool neg = v < 0;
	if (neg) v = -v;

	// Округление до заданной точности (умножение, прибавление 0.5, приведение к целому)
	double scale = std::pow(10.0, precision);
	long long scaled = static_cast<long long>(v * scale + 0.5);

	// Разделение на целую и дробную части
	long long int_part = scaled / static_cast<long long>(scale);
	long long frac_part = scaled % static_cast<long long>(scale);

	// Форматирование целой части с разделителями тысяч
	std::string s = std::to_string(int_part);
	int n = static_cast<int>(s.size());
	for (int i = n - 3; i > 0; i -= 3)
		s.insert(i, divider);

	// Добавление дробной части (если точность > 0)
	if (precision > 0) {
		s += '.';
		std::string frac_str = std::to_string(frac_part);
		if (frac_str.size() < static_cast<size_t>(precision))
			frac_str.insert(0, precision - frac_str.size(), '0');
		s += frac_str;
	}

	if (neg) s.insert(0, "-");
	return s;
}




}
