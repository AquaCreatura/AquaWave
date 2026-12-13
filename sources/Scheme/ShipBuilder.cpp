#include "ShipBuilder.h"

#include "ArkRegistry.h"
#include "SchemeCatalog.h"

#include "Arks/Interfaces/ark_interface.h"
#include "Utilities/Logger.h"

ShipEntry ShipBuilder::BuildNewShip(aqua::ArkType ship_type, QWidget* main)
{
	ShipEntry entry;
	entry.type = ship_type;
	entry.presentation = scheme::ArkPresentation(ship_type);

	// The registry is the single source of truth for what can be built (see
	// Scheme/ArkRegistry.h); DLL plugins extend it in place.
	if (const scheme::ArkRegistry::Entry* registration =
			scheme::ArkRegistry::instance().Find(ship_type))
	{
		entry.ark = registration->build(main);
		// Prompt 11.1: log node creation with its registered identity.
		const QString key = registration->info
			? QString::fromUtf8(registration->info().key) : QStringLiteral("?");
		aqua::Logger::Instance().Write("INFO", QStringLiteral("scheme"),
			QStringLiteral("node created: type=%1 key=%2").arg(static_cast<int>(ship_type)).arg(key));
	}
	else
	{
		aqua::Logger::Instance().Write("ERROR", QStringLiteral("scheme"),
			QStringLiteral("no registry entry for node type=%1 (unregistered / DLL not loaded?)")
				.arg(static_cast<int>(ship_type)));
	}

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
