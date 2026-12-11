#include "AquaWave.h"
#include <QtWidgets/QApplication>
#include <QCoreApplication>

#include "ConsoleProcessing/ConsoleHelper.h"
#include "Scheme/ArkRegistry.h"
#include "Utilities/Logger.h"

#include <QDebug>
#include <qdir.h>
#include <Windows.h>

// Route every Qt log stream (qDebug/qInfo/qWarning/qCritical) into the file
// Logger, so a single launch produces one readable, timestamped trace regardless
// of whether the app is a GUI or console run. This is what makes the "verify via
// logs" workflow possible.
static void AquaMessageHandler(QtMsgType type, const QMessageLogContext& ctx, const QString& msg)
{
	const char* level = (type == QtCriticalMsg || type == QtFatalMsg) ? "ERROR"
		: (type == QtWarningMsg) ? "WARN"
		: (type == QtInfoMsg)    ? "INFO"
		:                          "DEBUG";
	const QString category = ctx.category ? QString::fromLatin1(ctx.category) : QStringLiteral("qt");
	aqua::Logger::Instance().Write(QString::fromLatin1(level), category, msg);
}

int main(int argc, char *argv[])
{
	// Full argument list (the first element is the application name, as expected
	// by QCommandLineParser).
	QStringList arguments;
	for (int i = 0; i < argc; ++i)
		arguments << QString::fromLocal8Bit(argv[i]);

	// Console modes (-dmd / -mod / --help): the main project is not started,
	// no windows.
	if (console::ConsoleHelper::IsConsoleInvocation(arguments)) {
		QCoreApplication core_app(argc, argv);
		qInstallMessageHandler(&AquaMessageHandler);
		scheme::RegisterBuiltinArks();
		return console::ConsoleHelper::RunConsole(arguments);
	}

    QApplication a(argc, argv);
	// Install the log router now that a QCoreApplication exists, so the file
	// Logger resolves its path next to the executable (not the drive root).
	qInstallMessageHandler(&AquaMessageHandler);

	// Populate the node registry once, before anything (palette, scheme load)
	// asks for it. A DLL plugin would register its own nodes the same way.
	scheme::RegisterBuiltinArks();
	qInfo().noquote() << "AquaWave starting; registered arks:"
		<< static_cast<int>(scheme::ArkRegistry::instance().Types().size());

	// Names the standard writable data location (schemes, AquaWave.db).
	QCoreApplication::setOrganizationName(QStringLiteral("AquaCreatura"));
	QCoreApplication::setApplicationName(QStringLiteral("AquaWave"));
	QCoreApplication::setAttribute(Qt::AA_DontCreateNativeWidgetSiblings);
    const auto cur_icon = QIcon(":/AquaWave/wave.png");
    if(!cur_icon.isNull())
        a.setWindowIcon(cur_icon);
    QString file_path;
	if (argc >= 2) {
		file_path = QString::fromLocal8Bit(argv[1]);
		//Надо просто передавать %P%N
		{// Стучимся в Total Commander за активным путем
			wchar_t b[512] = { 0 };
			GetWindowTextW((HWND)SendMessage(FindWindowA("TTOTAL_CMD", nullptr), 1074, 21, 0), b, 512);
			QString tcDir = QString::fromWCharArray(b).split('>')[0].remove('*').trimmed();
			// 3. Если путь из TC получен — склеиваем его с именем файла, иначе — берем дефолтный абсолютный путь
			file_path = tcDir.isEmpty() ? QFileInfo(file_path).absoluteFilePath() : QDir(tcDir).absoluteFilePath(file_path);
		}
	}
	//file_path = "D:/signals/star_signals/iDirect and HUBs 11081.434200MHz 7000.000KHz.pcm";
    AquaWave w(nullptr, file_path);
    w.show();
    return a.exec();
}
