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
		// Built-in arks. A future plugin DLL adds its entries from its
		// initialization code; the palette, serializer and ship builder see
		// them without any further changes.
		Register(aqua::kFileSource,      { &file_source::FileSourceArk::StaticArkInfo,
			[](QWidget* main) { return std::static_pointer_cast<aqua::ArkInterface>(
				std::make_shared<file_source::FileSourceArk>(main)); },
			ShipPresentation::kDialog });
		Register(aqua::kSpectralViewer,  { &spectral_viewer::SpectralViewer::StaticArkInfo,
			[](QWidget*) { return std::static_pointer_cast<aqua::ArkInterface>(
				std::make_shared<spectral_viewer::SpectralViewer>()); },
			ShipPresentation::kWindow });
		Register(aqua::kScopeAnalyser,   { &scope_analyzer::ScopeAnalyzer::StaticArkInfo,
			[](QWidget*) { return std::static_pointer_cast<aqua::ArkInterface>(
				std::make_shared<scope_analyzer::ScopeAnalyzer>()); },
			ShipPresentation::kWindow });
		Register(aqua::kSelectionWriter, { &file_writer::SelectionWriter::StaticArkInfo,
			[](QWidget*) { return std::static_pointer_cast<aqua::ArkInterface>(
				std::make_shared<file_writer::SelectionWriter>()); },
			ShipPresentation::kNone });
		Register(aqua::kCcmDemodulator,  { &demodulator::AquaDemod::StaticArkInfo,
			[](QWidget*) { return std::static_pointer_cast<aqua::ArkInterface>(
				std::make_shared<demodulator::AquaDemod>()); },
			ShipPresentation::kWindow });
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
}
