#include "ArkRegistry.h"

#include "Arks/Demodulation/AquaDemod.h"
#include "Arks/File Source/FileSource.h"
#include "Arks/Scope Analyzer/ScopeAnalyzer.h"
#include "Arks/SelectionWriter/SelectionWriter.h"
#include "Arks/Spectral Viewer/SpectralViewer.h"
#include "Utilities/Logger.h"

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

	void ArkRegistry::RegisterAll(const std::vector<ArkRegistration>& registrations)
	{
		for (const auto& reg : registrations)
		{
			entries_[static_cast<int>(reg.type)] = reg.entry;
			// Prompt 11.1: log every (re)registered node type, including any added
			// later by a DLL plugin.
			const QString key = reg.entry.info
				? QString::fromUtf8(reg.entry.info().key) : QStringLiteral("?");
			const QString title = reg.entry.info
				? QString::fromUtf8(reg.entry.info().title) : QStringLiteral("?");
			aqua::Logger::Instance().Write("INFO", QStringLiteral("registry"),
				QStringLiteral("registered ark: type=%1 key=%2 title=%3")
					.arg(static_cast<int>(reg.type)).arg(key).arg(title));
		}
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
		// Each node appends its own registration to the shared batch (prompt 2.3);
		// this is just the built-in manifest that collects and installs them.
		std::vector<ArkRegistration> regs;
		file_source::FileSourceArk::RegisterArk(regs);
		spectral_viewer::SpectralViewer::RegisterArk(regs);
		scope_analyzer::ScopeAnalyzer::RegisterArk(regs);
		file_writer::SelectionWriter::RegisterArk(regs);
		demodulator::AquaDemod::RegisterArk(regs);
		ArkRegistry::instance().RegisterAll(regs);
	}
}
