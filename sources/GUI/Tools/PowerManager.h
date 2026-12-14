#pragma once

#include "aqua_defines.h"

#include <atomic>
#include <vector>

using namespace aqua;

namespace aqua_gui
{

class PowerLimitMan
{
public:
    PowerLimitMan();

    void SetNewViewBounds(const Limits<double>& x_bounds);

    // Ручная установка границ мощности
    void SetPowerBounds(const Limits<double>& power_bounds);

    void SetPowerMargins(const Limits<double>& power_margins);

    Limits<double> GetPowerBounds() const;

    void Process(const std::vector<float>& data, const Limits<double>& data_bounds);

    bool IsAdaptiveMode() const;

    void EnableAdaptiveMode(const bool is_true);

	void ResetBounds();

	bool NeedRelevantBounds() const;

protected:
    Limits<double> x_bounds_;                         // Зарезервировано (не используется в реализации)
    std::atomic_bool is_adaptive_mode_ = false;
	std::atomic_bool need_reset_bounds_		= false;       
	std::atomic_bool need_external_update_max_		= false;       

    std::atomic<Limits<double>> power_bounds_;
    std::atomic<Limits<double>> view_bounds_;         // Видимые границы (используются при адаптации)
    Limits<double> power_margins_;                    // Запасы (margins) для изменения границ мощности
	std::vector<float> percentile_vec_;
};

}
