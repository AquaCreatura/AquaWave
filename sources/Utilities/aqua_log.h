#pragma once
// aqua_log.h - unified logging facade.
//
// Replaces the scattered ad-hoc qDebug()/printf() calls with a single,
// severity-aware entry point tagged by subsystem. Header-only on purpose: no
// new translation unit has to be registered in AquaWave.vcxproj, so it is safe
// to adopt incrementally.
//
// Usage:
//   AQUA_LOG_INFO(dsp)     << "fft order" << n;
//   AQUA_LOG_WARN(console) << "missing carrier, guessing";
//   AQUA_LOG_ERROR(ark)    << "bad dove";
//   AQUA_LOG_DEBUG(gui)    << "widget destroyed";
//
// Note: qDebug()/qWarning()/qCritical() are Qt macros that expand to
// QMessageLogger(...).debug() and do NOT accept a QLoggingCategory* argument,
// so category routing is done with a lightweight text tag rather than
// Q_DECLARE_LOGGING_CATEGORY. Severity still maps to the right Qt stream.

#include <QDebug>

#define AQUA_LOG_INFO(cat)  qDebug()    << "[" #cat "]"
#define AQUA_LOG_DEBUG(cat) qDebug()    << "[" #cat "]"
#define AQUA_LOG_WARN(cat)  qWarning()  << "[" #cat "]"
#define AQUA_LOG_ERROR(cat) qCritical() << "[" #cat "]"
