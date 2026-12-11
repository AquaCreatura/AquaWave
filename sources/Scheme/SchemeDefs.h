#pragma once

#include "Arks/Interfaces/ark_defs.h"

#include <QtCore/qbytearray.h>
#include <QtCore/qjsonobject.h>
#include <QtCore/qpoint.h>
#include <QtCore/qstring.h>

#include <cstddef>
#include <string>
#include <vector>

namespace scheme
{
	inline constexpr const char* kNodeMimeType = "application/x-aquascheme-arktype";

	// Qt 5.14.2 ships as MSVC v141, while this project builds with v143. The
	// std::string layout differs between the two runtimes, so QString's
	// toStdString()/fromStdString() must not cross that boundary. These helpers
	// convert through UTF-8 bytes instead, which keeps the ABI stable.
	inline std::string ToStdString(const QString& text)
	{
		const QByteArray utf8 = text.toUtf8();
		return std::string(utf8.constData(), static_cast<std::size_t>(utf8.size()));
	}

	inline QString ToQString(const std::string& text)
	{
		return QString::fromUtf8(text.data(), static_cast<int>(text.size()));
	}

	// How an ark is presented once it is created by the scheme.
	enum class ShipPresentation
	{
		kNone = 0,
		kDialog,
		kWindow
	};

	enum class LinkKind
	{
		kSourceSink,
		kCommand
	};

	struct SchemeNode
	{
		std::string		id;
		std::string		title;
		std::string		icon_path;
		aqua::ArkType	type = aqua::kUnknown;
		QPointF			position{ 0.0, 0.0 };
		QJsonObject		settings;
		// Live connection-point counts, kept in sync with the ark's GetArkInfo()
		// so a runtime identity change (e.g. FileSource -> SDR imitator) redraws
		// the node's ports. The {-1,-1,-1} sentinel means "resolve from the
		// static catalog" (used for schemes saved before this field existed).
		aqua::ArkPortCounts ports{ -1, -1, -1 };
	};

	struct SchemeLink
	{
		std::string		from;
		std::string		to;
		LinkKind	kind = LinkKind::kSourceSink;
		// Port indices on each endpoint (which of the possibly several
		// input/output/command connection points the link is attached to).
		// Older scheme files without these fields default to port 0.
		int			from_port = 0;
		int			to_port = 0;
	};

	struct SchemeGraph
	{
		std::vector<SchemeNode>	nodes;
		std::vector<SchemeLink>	links;

		// Whether the scheme auto-saves on change. Persisted in the scheme .json
		// and restored when the scheme is loaded.
		bool					autosave = true;

		void Clear()
		{
			nodes.clear();
			links.clear();
		}

		const SchemeNode* FindNode(const std::string& node_id) const
		{
			for (const auto& node : nodes)
			{
				if (node.id == node_id)
					return &node;
			}
			return nullptr;
		}

		SchemeNode* FindNode(const std::string& node_id)
		{
			for (auto& node : nodes)
			{
				if (node.id == node_id)
					return &node;
			}
			return nullptr;
		}

		bool HasNode(const std::string& node_id) const
		{
			return FindNode(node_id) != nullptr;
		}

		void RemoveNode(const std::string& node_id)
		{
			for (auto it = nodes.begin(); it != nodes.end(); ++it)
			{
				if (it->id == node_id)
				{
					nodes.erase(it);
					break;
				}
			}
			RemoveLinksFor(node_id);
		}

		void RemoveLinksFor(const std::string& node_id)
		{
			for (auto it = links.begin(); it != links.end();)
			{
				if (it->from == node_id || it->to == node_id)
					it = links.erase(it);
				else
					++it;
			}
		}

		bool RemoveLink(const std::string& from, const std::string& to)
		{
			for (auto it = links.begin(); it != links.end(); ++it)
			{
				if (it->from == from && it->to == to)
				{
					links.erase(it);
					return true;
				}
			}
			return false;
		}

		const SchemeLink* FindLink(const std::string& from, const std::string& to) const
		{
			for (const auto& link : links)
			{
				if (link.from == from && link.to == to)
					return &link;
			}
			return nullptr;
		}
	};
}
