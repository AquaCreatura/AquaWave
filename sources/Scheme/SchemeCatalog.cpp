#include "SchemeCatalog.h"

namespace scheme
{
	const std::vector<ArkDescriptor>& ArkCatalog()
	{
		static const std::vector<ArkDescriptor> catalog = {
			{ aqua::kFileSource,      "file_source",      "File Source",      ":/buttons/button_images/graph.png",        ShipPresentation::kDialog },
			{ aqua::kSpectralViewer,  "spectral_viewer",  "Spectral Viewer",  ":/buttons/button_images/spectrum.png",     ShipPresentation::kWindow },
			{ aqua::kScopeAnalyser,   "scope_analyzer",   "Scope Analyzer",   ":/buttons/button_images/analyze_icon.png", ShipPresentation::kWindow },
			{ aqua::kSelectionWriter, "selection_writer", "Selection Writer", "",                                         ShipPresentation::kNone },
			{ aqua::kCcmDemodulator,  "demodulator",      "Demodulator",      ":/buttons/button_images/ccm_demod.png",    ShipPresentation::kWindow },
		};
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

	ShipPresentation ArkPresentation(aqua::ArkType type)
	{
		const ArkDescriptor* descriptor = FindArk(type);
		return descriptor ? descriptor->presentation : ShipPresentation::kNone;
	}
}
