#pragma once
#include "ShipStorage.h"

class ShipBuilder {

public:
	ShipEntry BuildNewShip(aqua::ArkType ship_type, QWidget* main = nullptr);
	static bool Bind_SrcSink(aqua::ArkSptr from, aqua::ArkSptr to);
	static bool Bind_Cmd(aqua::ArkSptr from, aqua::ArkSptr to);
	static bool Unbind_SrcSink(aqua::ArkSptr from, aqua::ArkSptr to);
	static bool Unbind_Cmd(aqua::ArkSptr from, aqua::ArkSptr to);
	static QPointer<QWidget> GetWindow(aqua::ArkSptr ship);
};
