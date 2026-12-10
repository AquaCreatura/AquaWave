#include "SchemeCatalog.h"

#include "ArkRegistry.h"

namespace scheme
{
	const std::vector<ArkDescriptor>& ArkCatalog()
	{
		// Built on the first use from the registry, so DLL plugins registered
		// before the palette is shown appear here automatically.
		static const std::vector<ArkDescriptor> catalog = []()
		{
			std::vector<ArkDescriptor> list;
			for (const aqua::ArkType type : ArkRegistry::instance().Types())
			{
				const ArkRegistry::Entry* entry = ArkRegistry::instance().Find(type);
				if (!entry || !entry->info)
					continue;
				const aqua::ArkInfo info = entry->info();
				ArkDescriptor descriptor;
				descriptor.type = type;
				descriptor.key = info.key;
				descriptor.title = info.title;
				descriptor.icon_path = info.icon_path;
				descriptor.category = info.type.category;
				descriptor.ports = info.ports;
				descriptor.presentation = entry->presentation;
				list.push_back(descriptor);
			}
			return list;
		}();
		return catalog;
	}

	const ArkDescriptor* FindArk(aqua::ArkType type)
	{
		for (const auto& descriptor : ArkCatalog())
		{
			if (descriptor.type == type)
				return &descriptor;
		}
		return nullptr;
	}

	aqua::ArkType ArkTypeFromKey(const std::string& key)
	{
		for (const auto& descriptor : ArkCatalog())
		{
			if (key == descriptor.key)
				return descriptor.type;
		}
		return aqua::kUnknown;
	}

	std::string ArkKey(aqua::ArkType type)
	{
		const ArkDescriptor* descriptor = FindArk(type);
		return descriptor ? descriptor->key : "node";
	}

	std::string ArkTitle(aqua::ArkType type)
	{
		const ArkDescriptor* descriptor = FindArk(type);
		return descriptor ? descriptor->title : "Node";
	}

	std::string ArkIcon(aqua::ArkType type)
	{
		const ArkDescriptor* descriptor = FindArk(type);
		return descriptor ? descriptor->icon_path : "";
	}

	aqua::ArkPortCounts ArkPorts(aqua::ArkType type)
	{
		const ArkDescriptor* descriptor = FindArk(type);
		return descriptor ? descriptor->ports : aqua::ArkPortCounts{};
	}

	aqua::ArkCategory ArkCategoryOf(aqua::ArkType type)
	{
		const ArkDescriptor* descriptor = FindArk(type);
		return descriptor ? descriptor->category : aqua::ArkCategory::kUnknown;
	}

	ShipPresentation ArkPresentation(aqua::ArkType type)
	{
		const ArkDescriptor* descriptor = FindArk(type);
		return descriptor ? descriptor->presentation : ShipPresentation::kNone;
	}
}
