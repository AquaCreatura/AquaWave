#include "AquaDatabase.h"

#include <QtCore/qcoreapplication.h>
#include <QtCore/qdir.h>
#include <QtCore/qfile.h>
#include <QtCore/qjsondocument.h>
#include <QtCore/qstandardpaths.h>

namespace aqua
{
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
		return Get(QString::fromLatin1(kKeyCurrentScheme));
	}

	void AquaDatabase::SetCurrentScheme(const QString& path)
	{
		Set(QString::fromLatin1(kKeyCurrentScheme), path);
	}

	QString AquaDatabase::GetLastSuccessFilePath() const
	{
		return Get(QString::fromLatin1(kKeyLastSuccessFile));
	}

	void AquaDatabase::SetLastSuccessFilePath(const QString& path)
	{
		Set(QString::fromLatin1(kKeyLastSuccessFile), path);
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
