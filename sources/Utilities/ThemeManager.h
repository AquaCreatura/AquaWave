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
#include <QObject>
#include <QSettings>
#include <QString>

#include <algorithm>
#include <functional>
#include <utility>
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

			QSettings settings;
			settings.setValue(QStringLiteral("ui/theme"),
				theme == Theme::Dark ? QStringLiteral("dark") : QStringLiteral("light"));
			settings.sync();

			// Iterate a snapshot: a listener may add/remove listeners (or a widget
			// may be destroyed) during notification, which would invalidate
			// iterators into listeners_.
			const auto snapshot = listeners_;
			for (const auto& entry : snapshot)
				if (entry.second)
					entry.second(theme);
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

		QIcon themedIconSet(const QString& baseResourcePath) const
		{
			return QIcon(themedIcon(baseResourcePath));
		}

		// Register a theme-change listener owned by a QObject (usually a widget).
		// The manager is a process-wide singleton that OUTLIVES widgets, so it must
		// not keep a callback whose captured owner has died. Passing the owner lets
		// the manager auto-remove the listener on the owner's destroyed() signal -
		// callers never manage handles or clean up in their destructors.
		// The owner may be null for a genuinely process-lifetime listener.
		using ListenerId = int;
		ListenerId addListener(QObject* owner, std::function<void(Theme)> listener)
		{
			const ListenerId id = next_listener_id_++;
			listeners_.emplace_back(id, std::move(listener));
			if (owner)
			{
				// Connection lives on `owner`; when it is destroyed the slot runs
				// (removing this listener) and the connection is torn down.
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
					[id](const std::pair<ListenerId, std::function<void(Theme)>>& e) { return e.first == id; }),
				listeners_.end());
		}

	private:
		ThemeManager() = default;
		Theme current_ = Theme::Light;
		std::vector<std::pair<ListenerId, std::function<void(Theme)>>> listeners_;
		ListenerId next_listener_id_ = 0;
	};
}
