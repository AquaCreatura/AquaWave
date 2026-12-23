#pragma once
// Right-side normalization range control: upper spin box, vertical double
// slider, lower spin box. The two spin boxes mirror the slider handles.

#include "RangeSlider.h"
#include "aqua_defines.h"

#include <QtCore/qjsonobject.h>
#include <qstring.h>
#include <qwidget.h>

class QDoubleSpinBox;

namespace aqua_gui
{
	inline constexpr double kNormRangeMinDb = -20.0;
	inline constexpr double kNormRangeMaxDb = 120.0;
	inline constexpr const char* kNormLowKey  = "norm_low_db";
	inline constexpr const char* kNormHighKey = "norm_high_db";

	// Registry defaults for the chart's "group" (e.g. "waterfall" / "spg").
	aqua::Limits<double> LoadNormRange(const QString& group);
	void SaveNormRange(const QString& group, const aqua::Limits<double>& range);

	// Scheme settings (flat keys inside the ark's settings object).
	bool ReadNormRange(const QJsonObject& settings, aqua::Limits<double>& range);
	void WriteNormRange(QJsonObject& settings, const aqua::Limits<double>& range);
}

class RangePanel : public QWidget
{
	Q_OBJECT
public:
	explicit RangePanel(QWidget* parent = nullptr);

	// Programmatic update without emitting RangeChanged.
	void SetRange(double low, double high);
	double GetLow() const;
	double GetHigh() const;
	aqua::Limits<double> GetRange() const;

signals:
	void RangeChanged(double low, double high);

private:
	void OnSliderChanged(double low, double high);
	void OnSpinChanged();
	void CommitRange(double low, double high);
	void ApplyToWidgets(double low, double high);

	RangeSlider*    slider_{ nullptr };
	QDoubleSpinBox* high_spin_{ nullptr };
	QDoubleSpinBox* low_spin_{ nullptr };
};
