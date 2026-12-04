#pragma once

#include "SchemeDefs.h"

#include <QtCore/qstring.h>

namespace scheme
{
	bool LoadGraph(const QString& path, SchemeGraph& graph);
	bool SaveGraph(const QString& path, const SchemeGraph& graph);
}
