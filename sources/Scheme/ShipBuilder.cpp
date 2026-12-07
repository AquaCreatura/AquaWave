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

bool ShipBuilder::Bind_SrcSink(aqua::ArkSptr source_ark, aqua::ArkSptr sink_ark)
{
	if (!source_ark || !sink_ark)
		return false;

	try
	{
		aqua::DoveSptr req_dove = std::make_shared<aqua::DoveParrent>();

		req_dove->base_thought = aqua::DoveParrent::kAddSource;
		req_dove->target_ark = source_ark;
		if (!sink_ark->PostDove(req_dove)) return false;

		req_dove->base_thought = aqua::DoveParrent::kAddSink;
		req_dove->target_ark = sink_ark;
		if (!source_ark->PostDove(req_dove)) return false;
	}
	catch (...)
	{
		// The ark layer throws on inconsistent fleets; a bad link must not
		// take the whole application down.
		return false;
	}

	return true;
}

bool ShipBuilder::Bind_Cmd(aqua::ArkSptr first_ark, aqua::ArkSptr second_ark)
{
	if (!first_ark || !second_ark)
		return false;

	try
	{
		aqua::DoveSptr req_dove = std::make_shared<aqua::DoveParrent>(aqua::DoveParrent::kAddCmd);

		req_dove->target_ark = first_ark;
		if (!second_ark->PostDove(req_dove)) return false;

		req_dove->target_ark = second_ark;
		if (!first_ark->PostDove(req_dove)) return false;
	}
	catch (...)
	{
		return false;
	}

	return true;
}

bool ShipBuilder::Unbind_SrcSink(aqua::ArkSptr source_ark, aqua::ArkSptr sink_ark)
{
	if (!source_ark || !sink_ark)
		return false;

	try
	{
		aqua::DoveSptr req_dove = std::make_shared<aqua::DoveParrent>();

		req_dove->base_thought = aqua::DoveParrent::kRemoveSource;
		req_dove->target_ark = source_ark;
		if (!sink_ark->PostDove(req_dove)) return false;

		req_dove->base_thought = aqua::DoveParrent::kRemoveSink;
		req_dove->target_ark = sink_ark;
		if (!source_ark->PostDove(req_dove)) return false;
	}
	catch (...)
	{
		return false;
	}

	return true;
}

bool ShipBuilder::Unbind_Cmd(aqua::ArkSptr first_ark, aqua::ArkSptr second_ark)
{
	if (!first_ark || !second_ark)
		return false;

	try
	{
		aqua::DoveSptr req_dove = std::make_shared<aqua::DoveParrent>(aqua::DoveParrent::kRemoveCmd);

		req_dove->target_ark = first_ark;
		if (!second_ark->PostDove(req_dove)) return false;

		req_dove->target_ark = second_ark;
		if (!first_ark->PostDove(req_dove)) return false;
	}
	catch (...)
	{
		return false;
	}

	return true;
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
