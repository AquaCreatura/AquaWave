#pragma once

#include "SchemeDefs.h"

#include <string>
#include <vector>

namespace scheme
{
	struct ArkDescriptor
	{
		aqua::ArkType			type;
		const char*				key;
		const char*				title;
		const char*				icon_path;
		aqua::ArkCategory		category;
		aqua::ArkPortCounts		ports;
		ShipPresentation	presentation;
	};

	const std::vector<ArkDescriptor>& ArkCatalog();

	const ArkDescriptor* FindArk(aqua::ArkType type);

	aqua::ArkType ArkTypeFromKey(const std::string& key);
	std::string ArkKey(aqua::ArkType type);
	std::string ArkTitle(aqua::ArkType type);
	std::string ArkIcon(aqua::ArkType type);
	aqua::ArkPortCounts ArkPorts(aqua::ArkType type);
	aqua::ArkCategory ArkCategoryOf(aqua::ArkType type);
	ShipPresentation ArkPresentation(aqua::ArkType type);
}
