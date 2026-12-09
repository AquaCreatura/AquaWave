#include "AquaDatabase.h"

#include <QtCore/qcoreapplication.h>
#include <QtCore/qdir.h>
#include <QtCore/qfile.h>
#include <QtCore/qjsondocument.h>
#include <QtCore/qsettings.h>
#include <QtCore/qstandardpaths.h>

namespace aqua
{
	// QSettings keys for the two paths that are persisted today. The scheme/file
	// paths live in QSettings (registry on Windows); the JSON file store behind
	// Get()/Set()/Flush() below is kept as future potential and is currently
	// unused by these accessors.
	namespace
	{
		const QString kQsCurrentScheme    = QStringLiteral("scheme/current");
		const QString kQsLastSuccessFile  = QStringLiteral("file/lastSuccess");
	}
	AquaDatabase& AquaDatabase::Instance()
	{
		static AquaDatabase instance;
		return instance;
	}

	void AquaDatabase::Initialize()
	{
		if (initialized_)
			return;

		file_path_ = AppDataDirectory() + QStringLiteral("/AquaWave.db");
		Load();
		initialized_ = true;
	}

	QString AquaDatabase::Get(const QString& key, const QString& default_value) const
	{
		const QJsonValue value = data_.value(key);
		return value.isString() ? value.toString() : default_value;
	}

	void AquaDatabase::Set(const QString& key, const QString& value)
	{
		data_.insert(key, QJsonValue(value));
		Flush();
	}

	QString AquaDatabase::GetCurrentScheme() const
	{
		return QSettings().value(kQsCurrentScheme, QString()).toString();
	}

	void AquaDatabase::SetCurrentScheme(const QString& path)
	{
		QSettings().setValue(kQsCurrentScheme, path);
	}

	QString AquaDatabase::GetLastSuccessFilePath() const
	{
		return QSettings().value(kQsLastSuccessFile, QString()).toString();
	}

	void AquaDatabase::SetLastSuccessFilePath(const QString& path)
	{
		QSettings().setValue(kQsLastSuccessFile, path);
	}

	void AquaDatabase::Load()
	{
		QFile file(file_path_);
		if (!file.open(QFile::ReadOnly))
			return;

		const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
		if (document.isObject())
			data_ = document.object();
	}

	void AquaDatabase::Flush() const
	{
		QFile file(file_path_);
		if (!file.open(QFile::WriteOnly | QFile::Truncate))
			return;

		file.write(QJsonDocument(data_).toJson(QJsonDocument::Indented));
	}

	QString AppDataDirectory()
	{
		QString directory = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
		if (directory.isEmpty())
			directory = QCoreApplication::applicationDirPath();

		QDir().mkpath(directory);
		return directory;
	}

	QString SchemeDirectory()
	{
		const QString directory = AppDataDirectory() + QStringLiteral("/Scheme");
		QDir().mkpath(directory);
		return directory;
	}
}
