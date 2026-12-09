#pragma once

#include <QtCore/qjsonobject.h>
#include <QtCore/qstring.h>

namespace aqua
{
	// Small JSON-backed key/value store that lives next to the executable as
	// "AquaWave.db". It is a process-wide singleton: Initialize() once and then
	// call Get()/Set() from anywhere. Right now it only keeps the path of the
	// scheme the user is working with, but the API is generic on purpose.
	class AquaDatabase
	{
	public:
		static AquaDatabase& Instance();

		AquaDatabase(const AquaDatabase&) = delete;
		AquaDatabase& operator=(const AquaDatabase&) = delete;

		// Loads the database file next to the executable. Safe to call more
		// than once; only the first call performs the actual load.
		void Initialize();
		bool IsInitialized() const { return initialized_; }

		QString Get(const QString& key, const QString& default_value = QString()) const;
		void Set(const QString& key, const QString& value);

		QString GetCurrentScheme() const;
		void SetCurrentScheme(const QString& path);

		// Path of the last signal file the user opened successfully. Used as
		// the default for newly created file sources.
		QString GetLastSuccessFilePath() const;
		void SetLastSuccessFilePath(const QString& path);

		QString FilePath() const { return file_path_; }

	private:
		AquaDatabase() = default;

		void Load();
		void Flush() const;

		QString		file_path_;
		QJsonObject	data_;
		bool		initialized_ = false;
	};

	inline constexpr const char* kKeyCurrentScheme = "current_scheme";
	inline constexpr const char* kKeyLastSuccessFile = "last_success_file_path";

	// Base directory for AquaWave's writable data (created on demand). Uses the
	// platform's standard application-data location instead of the executable
	// folder, so the app can be installed read-only.
	QString AppDataDirectory();

	// Directory where schemes are stored by default (AppDataDirectory/Scheme).
	QString SchemeDirectory();
}
