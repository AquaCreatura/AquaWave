#ifndef RESAMPLER_TOOLS
#define RESAMPLER_TOOLS
#pragma once
#include "../../basic/filter_tools.h"

#include <ipps.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <utility>
#include <vector>

namespace aqua_resampler
{

// Дробь p/q, максимально приближенная к target (max_num_denom — потолок знаменателя).
// not_less_than=true запрещает итоговой дроби быть меньше target. Возвращает пару <p, q>.
static std::pair<int, int> FindBestFraction(const double target, const int max_num_denom = 20, const bool not_less_than = true) 
{   
    int best_num = 0, best_denom = 1;
    // Изначально устанавливаем ошибку как максимально возможное значение, чтобы любая реальная дробь имела меньшую ошибку.
    double best_error = std::numeric_limits<double>::max();

    for (int cur_denom = 1; cur_denom <= max_num_denom; ++cur_denom) {
        int cur_num;
        if (not_less_than) 
        {
            cur_num = static_cast<int>(std::ceil(target * cur_denom));
        } else 
        {
            cur_num = static_cast<int>(std::round(target * cur_denom));
        }

        double fraction = static_cast<double>(cur_num) / cur_denom;
		////По факту (not_less_than && fraction < target) всегда false, т.к. округляем вверх
        if ((cur_num > max_num_denom) || (not_less_than && fraction < target)) 
        {
            continue;
        }
        
        const double error = std::fabs(fraction - target);
        
        if (error < best_error) 
        {
            best_error = error;
            best_num = cur_num;
            best_denom = cur_denom;
        }
    }    
    return std::make_pair(best_num, best_denom);
}

// Генераторы коэффициентов (ФНЧ с окном и формирующий RRC) вынесены в
// "../../basic/filter_tools.h" (namespace aqua_dsp_tools) и общие для
// ресемплеров и модема.

}
#endif // RESAMPLER_TOOLS
