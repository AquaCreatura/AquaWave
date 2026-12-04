#include "ShipStorage.h"

void ShipStorage::Add(const std::string& node_id, const ShipEntry& entry)
{
	ships_[node_id] = entry;
}

ShipEntry* ShipStorage::Get(const std::string& node_id)
{
	auto it = ships_.find(node_id);
	if (it == ships_.end())
		return nullptr;
	return &it->second;
}

const ShipEntry* ShipStorage::Get(const std::string& node_id) const
{
	auto it = ships_.find(node_id);
	if (it == ships_.end())
		return nullptr;
	return &it->second;
}

bool ShipStorage::Remove(const std::string& node_id)
{
	return ships_.erase(node_id) > 0;
}

bool ShipStorage::Contains(const std::string& node_id) const
{
	return ships_.find(node_id) != ships_.end();
}

std::vector<std::string> ShipStorage::GetAllIds() const
{
	std::vector<std::string> ids;
	ids.reserve(ships_.size());
	for (const auto& pair : ships_)
		ids.push_back(pair.first);
	return ids;
}

void ShipStorage::Clear()
{
	ships_.clear();
}
