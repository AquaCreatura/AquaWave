#include "ShipBuilder.h"

#include "SchemeCatalog.h"

#include "Arks/Demodulation/AquaDemod.h"
#include "Arks/File Source/FileSource.h"
#include "Arks/SelectionWriter/SelectionWriter.h"
#include "Arks/Spectral Viewer/SpectralViewer.h"

ShipEntry ShipBuilder::BuildNewShip(aqua::ArkType ship_type, QWidget* main)
{
	ShipEntry entry;
	entry.type = ship_type;
	entry.presentation = scheme::ArkPresentation(ship_type);

	aqua::ArkSptr ark;
	switch (ship_type)
	{
	case aqua::kFileSource:		ark = std::make_shared<file_source::FileSourceArk>(main);
		break;
	case aqua::kSpectralViewer:	ark = std::make_shared<spectral_viewer::SpectralViewer>();
		break;
	case aqua::kScopeAnalyser:	ark = std::make_shared<scope_analyzer::ScopeAnalyzer>();
		break;
	case aqua::kSelectionWriter:	ark = std::make_shared<file_writer::SelectionWriter>();
		break;
	case aqua::kCcmDemodulator:	ark = std::make_shared<demodulator::AquaDemod>();
		break;
	default:
		break;
	};

	entry.ark = ark;
	return entry;
}

namespace
{
	using Dove = aqua::DoveParrent;

	// Bidirectional source/sink (un)bind: sink learns about its source, source
	// learns about its sink. `source_thought`/`sink_thought` select add vs remove.
	bool ExchangeSrcSink(aqua::ArkSptr source, aqua::ArkSptr sink,
		Dove::DoveThought source_thought, Dove::DoveThought sink_thought)
	{
		if (!source || !sink)
			return false;
		try
		{
			aqua::DoveSptr dove = std::make_shared<Dove>();

			dove->base_thought = source_thought;
			dove->target_ark = source;
			if (!sink->PostDove(dove)) return false;

			dove->base_thought = sink_thought;
			dove->target_ark = sink;
			if (!source->PostDove(dove)) return false;
		}
		catch (...)
		{
			// The ark layer throws on inconsistent fleets; a bad link must not
			// take the whole application down.
			return false;
		}
		return true;
	}

	// Bidirectional command (un)bind between two arks.
	bool ExchangeCmd(aqua::ArkSptr first, aqua::ArkSptr second, Dove::DoveThought thought)
	{
		if (!first || !second)
			return false;
		try
		{
			aqua::DoveSptr dove = std::make_shared<Dove>(thought);

			dove->target_ark = first;
			if (!second->PostDove(dove)) return false;

			dove->target_ark = second;
			if (!first->PostDove(dove)) return false;
		}
		catch (...)
		{
			return false;
		}
		return true;
	}
}

bool ShipBuilder::Bind_SrcSink(aqua::ArkSptr source_ark, aqua::ArkSptr sink_ark)
{
	return ExchangeSrcSink(source_ark, sink_ark, Dove::kAddSource, Dove::kAddSink);
}

bool ShipBuilder::Bind_Cmd(aqua::ArkSptr first_ark, aqua::ArkSptr second_ark)
{
	return ExchangeCmd(first_ark, second_ark, Dove::kAddCmd);
}

bool ShipBuilder::Unbind_SrcSink(aqua::ArkSptr source_ark, aqua::ArkSptr sink_ark)
{
	return ExchangeSrcSink(source_ark, sink_ark, Dove::kRemoveSource, Dove::kRemoveSink);
}

bool ShipBuilder::Unbind_Cmd(aqua::ArkSptr first_ark, aqua::ArkSptr second_ark)
{
	return ExchangeCmd(first_ark, second_ark, Dove::kRemoveCmd);
}

QPointer<QWidget> ShipBuilder::GetWindow(aqua::ArkSptr ship)
{
	if (!ship)
		return QPointer<QWidget>();

	aqua::DoveSptr req_dove = std::make_shared<aqua::DoveParrent>();
	req_dove->base_thought = aqua::DoveParrent::kGetWindow;
	try
	{
		ship->PostDove(req_dove);
	}
	catch (...)
	{
		return QPointer<QWidget>();
	}
	return req_dove->show_widget;
}
