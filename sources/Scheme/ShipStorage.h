#pragma once

#include "SchemeDefs.h"

#include <string>
#include <unordered_map>
#include <vector>

struct ShipEntry
{
	aqua::ArkType		type = aqua::kUnknown;
	aqua::ArkSptr		ark;
	scheme::ShipPresentation	presentation = scheme::ShipPresentation::kNone;
};

class ShipStorage
{
public:
	void Add(const std::string& node_id, const ShipEntry& entry);

	ShipEntry* Get(const std::string& node_id);
	const ShipEntry* Get(const std::string& node_id) const;

	bool Remove(const std::string& node_id);
	bool Contains(const std::string& node_id) const;

	std::vector<std::string> GetAllIds() const;
	std::size_t Count() const { return ships_.size(); }

	void Clear();

private:
	std::unordered_map<std::string, ShipEntry> ships_;
};
