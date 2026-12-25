#pragma once
// ImageQualityManager.h - global tile image quality controller.
//
// Header-only (no Q_OBJECT) like ThemeManager: stores the selected tile image
// size preset, persists it, and notifies listeners when it changes (ChartTiler
// recreates its tiles from scratch with the new size).

#include <QObject>
#include <QSettings>
#include <QSize>
#include <QString>

#include <algorithm>
#include <functional>
#include <utility>
#include <vector>

namespace aqua
{
	enum class ImageQuality { VeryLow, Low, Medium, High, Ultra };

	class ImageQualityManager
	{
	public:
		static ImageQualityManager& instance()
		{
			static ImageQualityManager mgr;
			return mgr;
		}

		ImageQuality current() const { return current_; }

		QSize tileImageSize() const
		{
			switch (current_)
			{
			case ImageQuality::VeryLow: return QSize(512, 128);
			case ImageQuality::Low:     return QSize(1024, 256);
			case ImageQuality::High:    return QSize(4096, 1024);
			case ImageQuality::Ultra:   return QSize(8192, 2048);
			default:                    return QSize(2048, 512);
			}
		}

		void apply(ImageQuality quality)
		{
			if (quality == current_)
				return;
			current_ = quality;
			QString value = QStringLiteral("medium");
			switch (quality)
			{
			case ImageQuality::VeryLow: value = QStringLiteral("very_low"); break;
			case ImageQuality::Low:     value = QStringLiteral("low"); break;
			case ImageQuality::High:    value = QStringLiteral("high"); break;
			case ImageQuality::Ultra:   value = QStringLiteral("ultra"); break;
			default: break;
			}
			QSettings settings;
			settings.setValue(QStringLiteral("ui/image_quality"), value);
			settings.sync();

			const auto snapshot = listeners_;
			for (const auto& entry : snapshot)
				if (entry.second)
					entry.second(quality);
		}

		void applySaved()
		{
			const QString saved = QSettings().value(QStringLiteral("ui/image_quality"),
				QStringLiteral("medium")).toString();
			if (saved.compare(QStringLiteral("very_low"), Qt::CaseInsensitive) == 0)
				current_ = ImageQuality::VeryLow;
			else if (saved.compare(QStringLiteral("low"), Qt::CaseInsensitive) == 0)
				current_ = ImageQuality::Low;
			else if (saved.compare(QStringLiteral("high"), Qt::CaseInsensitive) == 0)
				current_ = ImageQuality::High;
			else if (saved.compare(QStringLiteral("ultra"), Qt::CaseInsensitive) == 0)
				current_ = ImageQuality::Ultra;
			else
				current_ = ImageQuality::Medium;
		}

		using ListenerId = int;
		ListenerId addListener(QObject* owner, std::function<void(ImageQuality)> listener)
		{
			const ListenerId id = next_listener_id_++;
			listeners_.emplace_back(id, std::move(listener));
			if (owner)
			{
				QObject::connect(owner, &QObject::destroyed, [this, id]() {
					removeListener(id);
				});
			}
			return id;
		}

		void removeListener(ListenerId id)
		{
			listeners_.erase(
				std::remove_if(listeners_.begin(), listeners_.end(),
					[id](const std::pair<ListenerId, std::function<void(ImageQuality)>>& e) { return e.first == id; }),
				listeners_.end());
		}

	private:
		ImageQualityManager() = default;
		ImageQuality current_ = ImageQuality::Medium;
		std::vector<std::pair<ListenerId, std::function<void(ImageQuality)>>> listeners_;
		ListenerId next_listener_id_ = 0;
	};
}
