#pragma once

#include "SchemeDefs.h"

#include <string>
#include <vector>

namespace scheme
{
	struct ArkDescriptor
	{
		aqua::ArkType		type;
		const char*			key;
		const char*			title;
		const char*			icon_path;
		ShipPresentation	presentation;
	};

	const std::vector<ArkDescriptor>& ArkCatalog();
	const ArkDescriptor* FindArk(aqua::ArkType type);

	aqua::ArkType ArkTypeFromKey(const std::string& key);
	std::string ArkKey(aqua::ArkType type);
	std::string ArkTitle(aqua::ArkType type);
	std::string ArkIcon(aqua::ArkType type);
	ShipPresentation ArkPresentation(aqua::ArkType type);
}
