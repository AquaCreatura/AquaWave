#include "SchemeSerializer.h"

#include "SchemeCatalog.h"

#include <QtCore/qfile.h>
#include <QtCore/qjsonarray.h>
#include <QtCore/qjsondocument.h>
#include <QtCore/qjsonobject.h>

#include <set>

namespace scheme
{
	namespace
	{
		const char* kKindCommand = "command";
		const char* kKindSourceSink = "source_sink";

		QString Key(const char* text)
		{
			return QString::fromLatin1(text);
		}

		QString NormalizeIcon(const QString& icon)
		{
			if (icon.isEmpty())
				return icon;
			if (icon.startsWith(QStringLiteral(":/")))
				return icon;
			if (icon.startsWith(QStringLiteral("qrc:/")))
				return QStringLiteral(":") + icon.mid(3);
			if (icon.startsWith(QLatin1Char('/')))
				return QStringLiteral(":") + icon;
			return icon;
		}
	}

	bool LoadGraph(const QString& path, SchemeGraph& graph)
	{
		QFile file(path);
		if (!file.open(QFile::ReadOnly))
			return false;

		QJsonParseError error;
		const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &error);
		if (error.error != QJsonParseError::NoError || !document.isObject())
			return false;

		const QJsonObject root = document.object();
		// Restore the auto-save preference; older files without the key default
		// to the graph's current value (true for a freshly-constructed graph).
		if (root.contains(Key("autosave")))
			graph.autosave = root.value(Key("autosave")).toBool();

		const QJsonArray nodes = root.value(Key("nodes")).toArray();
		const QJsonArray links = root.value(Key("links")).toArray();
		std::set<std::string> seen_ids;
		bool has_node = false;

		for (const QJsonValue& value : nodes)
		{
			const QJsonObject object = value.toObject();
			const std::string id = ToStdString(object.value(Key("id")).toString());
			const aqua::ArkType type = ArkTypeFromKey(ToStdString(object.value(Key("type")).toString()));
			if (id.empty() || type == aqua::kUnknown || !seen_ids.insert(id).second)
				continue;

			SchemeNode node;
			node.id = id;
			node.type = type;
			node.title = ToStdString(object.value(Key("title")).toString());
			node.icon_path = ToStdString(NormalizeIcon(object.value(Key("icon")).toString()));
			node.position = QPointF(object.value(Key("x")).toDouble(), object.value(Key("y")).toDouble());
			node.settings = object.value(Key("settings")).toObject();
			if (node.title.empty())
				node.title = ArkTitle(type);
			if (node.icon_path.empty())
				node.icon_path = ArkIcon(type);

			graph.nodes.push_back(node);
			has_node = true;
		}

		for (const QJsonValue& value : links)
		{
			const QJsonObject object = value.toObject();
			const std::string from = ToStdString(object.value(Key("from")).toString());
			const std::string to = ToStdString(object.value(Key("to")).toString());
			if (from.empty() || to.empty())
				continue;

			SchemeLink link;
			link.from = from;
			link.to = to;
			link.kind = (object.value(Key("kind")).toString() == QLatin1String(kKindCommand))
					? LinkKind::kCommand
					: LinkKind::kSourceSink;
			// Port indices are optional: older files default to 0.
			link.from_port = object.value(Key("from_port")).toInt(0);
			link.to_port = object.value(Key("to_port")).toInt(0);
			graph.links.push_back(link);
		}

		return has_node;
	}

	bool SaveGraph(const QString& path, const SchemeGraph& graph)
	{
		QJsonArray nodes;
		for (const auto& node : graph.nodes)
		{
			QJsonObject object;
			object.insert(Key("id"), QJsonValue(ToQString(node.id)));
			object.insert(Key("type"), QJsonValue(ToQString(ArkKey(node.type))));
			object.insert(Key("title"), QJsonValue(ToQString(node.title)));
			if (!node.icon_path.empty())
				object.insert(Key("icon"), QJsonValue(ToQString(node.icon_path)));
			object.insert(Key("x"), QJsonValue(node.position.x()));
			object.insert(Key("y"), QJsonValue(node.position.y()));
			if (!node.settings.isEmpty())
				object.insert(Key("settings"), QJsonValue(node.settings));
			nodes.append(object);
		}

		QJsonArray links;
		for (const auto& link : graph.links)
		{
			QJsonObject object;
			object.insert(Key("from"), QJsonValue(ToQString(link.from)));
			object.insert(Key("to"), QJsonValue(ToQString(link.to)));
			object.insert(Key("kind"),
				QJsonValue(QString::fromLatin1(link.kind == LinkKind::kCommand ? kKindCommand : kKindSourceSink)));
			if (link.from_port != 0)
				object.insert(Key("from_port"), QJsonValue(link.from_port));
			if (link.to_port != 0)
				object.insert(Key("to_port"), QJsonValue(link.to_port));
			links.append(object);
		}

		QJsonObject root;
		root.insert(Key("nodes"), QJsonValue(nodes));
		root.insert(Key("links"), QJsonValue(links));
		root.insert(Key("autosave"), QJsonValue(graph.autosave));

		QFile file(path);
		if (!file.open(QFile::WriteOnly | QFile::Truncate))
			return false;

		file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
		return true;
	}
}
