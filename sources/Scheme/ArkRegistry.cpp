#include "ArkRegistry.h"

#include "Arks/Demodulation/AquaDemod.h"
#include "Arks/File Source/FileSource.h"
#include "Arks/Scope Analyzer/ScopeAnalyzer.h"
#include "Arks/SelectionWriter/SelectionWriter.h"
#include "Arks/Spectral Viewer/SpectralViewer.h"

namespace scheme
{
	ArkRegistry& ArkRegistry::instance()
	{
		static ArkRegistry registry;
		return registry;
	}

	ArkRegistry::ArkRegistry()
	{
		// Intentionally empty: nodes register themselves through their own
		// RegisterArk() (see RegisterBuiltinArks and each ark's translation unit).
		// A DLL plugin calls Register() from its entry point the same way.
	}

	void ArkRegistry::Register(aqua::ArkType type, Entry entry)
	{
		entries_[static_cast<int>(type)] = std::move(entry);
	}

	const ArkRegistry::Entry* ArkRegistry::Find(aqua::ArkType type) const
	{
		const auto it = entries_.find(static_cast<int>(type));
		return (it == entries_.end()) ? nullptr : &it->second;
	}

	std::vector<aqua::ArkType> ArkRegistry::Types() const
	{
		std::vector<aqua::ArkType> types;
		types.reserve(entries_.size());
		for (const auto& entry : entries_)
			types.push_back(static_cast<aqua::ArkType>(entry.first));
		return types;
	}

	void RegisterBuiltinArks()
	{
		// Each node owns its registration; this is just the built-in manifest.
		file_source::FileSourceArk::RegisterArk();
		spectral_viewer::SpectralViewer::RegisterArk();
		scope_analyzer::ScopeAnalyzer::RegisterArk();
		file_writer::SelectionWriter::RegisterArk();
		demodulator::AquaDemod::RegisterArk();
	}
}
