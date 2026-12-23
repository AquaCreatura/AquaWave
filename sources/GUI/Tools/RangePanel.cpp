#include "RangePanel.h"

#include <QDoubleSpinBox>
#include <QFont>
#include <QSettings>
#include <QSignalBlocker>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace
{
	constexpr double kStepDb = 0.1;

	double RoundDb(double value)
	{
		return std::round(value / kStepDb) * kStepDb;
	}

	// Clamp to the allowed dB range, round to the step and keep low < high.
	void NormalizeDbRange(double low, double high, double& out_low, double& out_high)
	{
		using namespace aqua_gui;
		if (high < low)
			std::swap(low, high);
		low  = std::clamp(RoundDb(low),  kNormRangeMinDb, kNormRangeMaxDb);
		high = std::clamp(RoundDb(high), kNormRangeMinDb, kNormRangeMaxDb);
		if (high - low < kStepDb)
		{
			high = std::min(kNormRangeMaxDb, low + kStepDb);
			low  = std::max(kNormRangeMinDb, high - kStepDb);
		}
		out_low  = low;
		out_high = high;
	}
}

namespace aqua_gui
{
	aqua::Limits<double> LoadNormRange(const QString& group)
	{
		const QSettings settings;
		double low  = settings.value(group + QLatin1Char('/') + QLatin1String(kNormLowKey),  kNormRangeMinDb).toDouble();
		double high = settings.value(group + QLatin1Char('/') + QLatin1String(kNormHighKey), kNormRangeMaxDb).toDouble();
		if (high < low)
			std::swap(low, high);
		return { low, high };
	}

	void SaveNormRange(const QString& group, const aqua::Limits<double>& range)
	{
		QSettings settings;
		settings.setValue(group + QLatin1Char('/') + QLatin1String(kNormLowKey),  range.low);
		settings.setValue(group + QLatin1Char('/') + QLatin1String(kNormHighKey), range.high);
	}

	bool ReadNormRange(const QJsonObject& settings, aqua::Limits<double>& range)
	{
		const QJsonValue low  = settings.value(QLatin1String(kNormLowKey));
		const QJsonValue high = settings.value(QLatin1String(kNormHighKey));
		if (!low.isDouble() || !high.isDouble())
			return false;
		range = { low.toDouble(), high.toDouble() };
		return true;
	}

	void WriteNormRange(QJsonObject& settings, const aqua::Limits<double>& range)
	{
		settings.insert(QLatin1String(kNormLowKey),  range.low);
		settings.insert(QLatin1String(kNormHighKey), range.high);
	}
}

RangePanel::RangePanel(QWidget* parent)
	: QWidget(parent)
{
	setAutoFillBackground(true);

	auto* layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 2, 0, 2);
	layout->setSpacing(3);

	auto make_spin = [this]() {
		auto* spin = new QDoubleSpinBox(this);
		spin->setRange(aqua_gui::kNormRangeMinDb, aqua_gui::kNormRangeMaxDb);
		spin->setDecimals(1);
		spin->setSingleStep(1.);
		spin->setButtonSymbols(QAbstractSpinBox::NoButtons);
		spin->setAlignment(Qt::AlignHCenter);
		spin->setKeyboardTracking(false);
		spin->setFrame(false);
		spin->setStyleSheet(QStringLiteral("QDoubleSpinBox { border: none; padding: 0px; margin: 0px; background: transparent; }"));
		QFont font = spin->font();
		font.setPointSize(8);
		spin->setFont(font);
		spin->setMaximumHeight(20);
		spin->setMinimumWidth(0);
		spin->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
		return spin;
	};
	high_spin_ = make_spin(); // upper range on top
	low_spin_  = make_spin(); // lower range at the bottom

	slider_ = new RangeSlider(Qt::Vertical, this);
	slider_->SetMinGap(kStepDb);
	slider_->SetBounds(aqua_gui::kNormRangeMinDb, aqua_gui::kNormRangeMaxDb);

	layout->addWidget(high_spin_);
	layout->addWidget(slider_, 1);
	layout->addWidget(low_spin_);

	connect(slider_, &RangeSlider::RangeChanged, this, &RangePanel::OnSliderChanged);
	connect(high_spin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double) { OnSpinChanged(); });
	connect(low_spin_,  QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double) { OnSpinChanged(); });

	SetRange(aqua_gui::kNormRangeMinDb, aqua_gui::kNormRangeMaxDb);
}

void RangePanel::SetRange(double low, double high)
{
	double normalized_low = low;
	double normalized_high = high;
	NormalizeDbRange(low, high, normalized_low, normalized_high);
	ApplyToWidgets(normalized_low, normalized_high);
}

double RangePanel::GetLow() const
{
	return slider_->GetLow();
}

double RangePanel::GetHigh() const
{
	return slider_->GetHigh();
}

aqua::Limits<double> RangePanel::GetRange() const
{
	return { GetLow(), GetHigh() };
}

void RangePanel::OnSliderChanged(double low, double high)
{
	CommitRange(low, high);
}

void RangePanel::OnSpinChanged()
{
	CommitRange(low_spin_->value(), high_spin_->value());
}

void RangePanel::CommitRange(double low, double high)
{
	double normalized_low = low;
	double normalized_high = high;
	NormalizeDbRange(low, high, normalized_low, normalized_high);
	ApplyToWidgets(normalized_low, normalized_high);
	emit RangeChanged(normalized_low, normalized_high);
}

void RangePanel::ApplyToWidgets(double low, double high)
{
	{
		QSignalBlocker blocker(slider_);
		slider_->SetRange(low, high);
	}
	{
		QSignalBlocker blocker(low_spin_);
		low_spin_->setValue(low);
	}
	{
		QSignalBlocker blocker(high_spin_);
		high_spin_->setValue(high);
	}
}
