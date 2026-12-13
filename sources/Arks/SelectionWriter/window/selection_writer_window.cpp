#include "selection_writer_window.h"

#include "Utilities/qt_utility.h"

#include <QFileDialog>

#include <cmath>

SelectionWriterWindow::SelectionWriterWindow()
{
	ui_.setupUi(this);
	connect(ui_.start_record_button, &QPushButton::clicked, this, &SelectionWriterWindow::OnStartButtonClicked);
	connect(ui_.file_path_choose_button, &QPushButton::clicked, this, &SelectionWriterWindow::OnChoosePathButton);
	connect(ui_.samplerate_spinbox_kHz, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double samplerate_khz) {
		UpdateBandwidthLimit(samplerate_khz);
	});

	const QString img_base = ":/buttons/button_images/";
	ui_.start_record_button->setText("");
	ui_.start_record_button->setStyleSheet(buildButtonStyleSheet(
		50,
		img_base + "stop_water_button.png",
		img_base + "stop_water_button.png",
		img_base + "start_water_button.png",
		img_base + "start_water_button.png",
		img_base + "start_water_button.png"));
}

void SelectionWriterWindow::SetFreqparams(int64_t carrier_hz, int64_t samplerate_hz, int64_t bandwidth_hz, double bw_ratio)
{
	bw_ratio_ = bw_ratio;
	ui_.carrier_spinbox_MHz->setValue(carrier_hz / 1.e6);

	ui_.samplerate_spinbox_kHz->blockSignals(true);
	ui_.samplerate_spinbox_kHz->setValue(samplerate_hz / 1.e3);
	ui_.samplerate_spinbox_kHz->blockSignals(false);

	UpdateBandwidthLimit(samplerate_hz / 1.e3);
	ui_.bandwidth_spinbox_kHz->setValue(bandwidth_hz / 1.e3);
}

int64_t SelectionWriterWindow::GetSamplerateHz() const
{
	return static_cast<int64_t>(std::llround(ui_.samplerate_spinbox_kHz->value() * 1.e3));
}

int64_t SelectionWriterWindow::GetBandwidthHz() const
{
	return static_cast<int64_t>(std::llround(ui_.bandwidth_spinbox_kHz->value() * 1.e3));
}

int64_t SelectionWriterWindow::GetCarrierHz() const
{
	return static_cast<int64_t>(std::llround(ui_.carrier_spinbox_MHz->value() * 1.e6));
}

QString SelectionWriterWindow::GetOutFolder() const
{
	return ui_.file_path_line_edit->text();
}

void SelectionWriterWindow::SetOutFolder(const QString& folder)
{
	ui_.file_path_line_edit->setText(folder);
}

void SelectionWriterWindow::UpdateBandwidthLimit(double samplerate_khz)
{
	if (bw_ratio_ <= 0.) return;
	const double bandwidth_max_khz = samplerate_khz * bw_ratio_;
	ui_.bandwidth_spinbox_kHz->setMaximum(bandwidth_max_khz);
	ui_.bandwidth_spinbox_kHz->setValue(bandwidth_max_khz);
}



void SelectionWriterWindow::Stop()
{
	if (!IsStarted()) return;
	OnStartButtonClicked();
}

void SelectionWriterWindow::UpdateProgressRatio(const double status_ratio)
{
	ui_.progress_bar->setValue(status_ratio * ui_.progress_bar->maximum());
}

void SelectionWriterWindow::UpdateBytesWritten(size_t bytes_written)
{
	ui_.mbytes_written_spinbox->setValue(bytes_written / 1.e6);
}

void SelectionWriterWindow::SetContinuousMode(bool continuous)
{
	// Indeterminate (busy) bar while recording an open-ended SDR stream; the
	// normal 0..1000 finite scale otherwise. Restoring the finite range keeps the
	// static spectrogram / file-recording behaviour unchanged.
	if (continuous)
		ui_.progress_bar->setRange(0, 0);
	else
	{
		ui_.progress_bar->setRange(0, 1000);
		ui_.progress_bar->setValue(0);
	}
}


void SelectionWriterWindow::OnChoosePathButton()
{
	const QString currentPath = ui_.file_path_line_edit->text();

	const QString selectedDir = QFileDialog::getExistingDirectory(
		this,
		tr("Choose folder"),
		currentPath,
		QFileDialog::ShowDirsOnly | QFileDialog::DontResolveSymlinks);

	if (!selectedDir.isEmpty())
	{
		ui_.file_path_line_edit->setText(selectedDir);
	}
}

void SelectionWriterWindow::OnStartButtonClicked()
{
	const bool need_start = (IsStarted() == false);
	if (need_start) {
		const auto line_edit_text = ui_.file_path_line_edit->text().toLocal8Bit();
		std::string file_path(line_edit_text.data(), line_edit_text.data() + line_edit_text.size());
		StartNeed(file_path);
	}
	else {
		StopNeed();
	}
	const bool is_started = IsStarted();
	ui_.start_record_button->setChecked(is_started);
}
//=========================================== FileSavedDialog ======================================
FileSavedDialog::FileSavedDialog(const std::string& file_path,
	const size_t file_size_bytes)
{
	ui_.setupUi(this);
	{
		const double size_mb = static_cast<double>(file_size_bytes) / 1.e6;

		int decimals = 0;
		if (size_mb > 0.0)
		{
			decimals = std::clamp(
				3 - static_cast<int>(std::floor(std::log10(size_mb))) - 1,
				0, 3);
		}

		ui_.file_size_mbyte_spinbox->setDecimals(decimals);
		ui_.file_size_mbyte_spinbox->setValue(size_mb);
	}
	//ui_.file_size_mbyte_spinbox->setValue( static_cast<double>(file_size_bytes) / 1.e6);

	QString path = QString::fromLocal8Bit(file_path.c_str());

	ui_.file_path_label->setText(path);

	// Разрешаем выделение и копирование
	ui_.file_path_label->setTextInteractionFlags(
		Qt::TextSelectableByMouse |
		Qt::TextSelectableByKeyboard);

	// Показываем полный путь во всплывающей подсказке
	ui_.file_path_label->setToolTip(path);

	// Подгоняем ширину под текст, но не более 400 px
	int width = ui_.file_path_label->sizeHint().width();
	ui_.file_path_label->setFixedWidth(std::min(width, 400));
	ui_.file_path_label->setWordWrap(true);
}
