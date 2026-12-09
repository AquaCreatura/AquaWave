#pragma once
// ThemeManager.h - global light/dark theme controller.
//
// Header-only (no Q_OBJECT) so it needs no moc entry and no change to
// AquaWave.vcxproj's file list. It owns the current theme, loads the matching
// stylesheet application-wide, persists the choice, resolves theme-aware icon
// paths, and notifies registered listeners when the theme changes (e.g. to
// refresh icons that were set imperatively via setIcon).

#include <QApplication>
#include <QFile>
#include <QIcon>
#include <QSettings>
#include <QString>

#include <functional>
#include <vector>

namespace aqua
{
	enum class Theme { Light, Dark };

	class ThemeManager
	{
	public:
		static ThemeManager& instance()
		{
			static ThemeManager mgr;
			return mgr;
		}

		Theme current() const { return current_; }
		bool isDark() const { return current_ == Theme::Dark; }

		// Apply a theme immediately: swap the global stylesheet, remember it,
		// and notify listeners.
		void apply(Theme theme)
		{
			current_ = theme;
			const QString qss = (theme == Theme::Dark)
				? QStringLiteral(":/AquaWave/sources/GUI/External/Themes/space_scheme.qss")
				: QStringLiteral(":/AquaWave/sources/GUI/External/Themes/light_scheme.qss");

			QString style;
			QFile file(qss);
			if (file.open(QFile::ReadOnly))
				style = QString::fromUtf8(file.readAll());

			if (qApp)
				qApp->setStyleSheet(style);

			QSettings().setValue(QStringLiteral("ui/theme"),
				theme == Theme::Dark ? QStringLiteral("dark") : QStringLiteral("light"));

			for (const auto& listener : listeners_)
				listener(theme);
		}

		// Apply the persisted theme (defaults to Light on first run).
		void applySaved()
		{
			const QString saved = QSettings().value(QStringLiteral("ui/theme"),
				QStringLiteral("light")).toString();
			apply(saved.compare(QStringLiteral("dark"), Qt::CaseInsensitive) == 0 ? Theme::Dark : Theme::Light);
		}

		// Map a base resource icon path to its current-theme variant, falling
		// back to the original when no themed variant exists (e.g. the logo).
		//   :/buttons/button_images/graph.png -> :/buttons/button_images/dark/graph.png
		QString themedIcon(const QString& baseResourcePath) const
		{
			if (baseResourcePath.isEmpty())
				return baseResourcePath;

			const int slash = baseResourcePath.lastIndexOf(QLatin1Char('/'));
			if (slash < 0)
				return baseResourcePath;

			const QString candidate = baseResourcePath.left(slash)
				+ QLatin1Char('/') + (isDark() ? QStringLiteral("dark") : QStringLiteral("light"))
				+ QLatin1Char('/') + baseResourcePath.mid(slash + 1);

			return QFile::exists(candidate) ? candidate : baseResourcePath;
		}

		// Returns a QIcon resolved for the current theme.
		QIcon themedIconSet(const QString& baseResourcePath) const
		{
			return QIcon(themedIcon(baseResourcePath));
		}

		void addListener(std::function<void(Theme)> listener)
		{
			listeners_.push_back(std::move(listener));
		}

	private:
		ThemeManager() = default;
		Theme current_ = Theme::Light;
		std::vector<std::function<void(Theme)>> listeners_;
	};
}
