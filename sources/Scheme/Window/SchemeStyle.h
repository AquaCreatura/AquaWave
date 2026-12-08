#pragma once

#include <QtGui/qcolor.h>

namespace scheme
{
	// Shared visual constants for the scheme editor. Keeping them in one place
	// lets the node item, the link item and the scene agree on sizes/colours.
	namespace style
	{
		inline constexpr double kNodeWidth = 140.0;
		inline constexpr double kNodeHeight = 46.0;
		inline constexpr double kNodeRadius = 8.0;
		inline constexpr double kIconSize = 20.0;
		inline constexpr double kPadding = 6.0;
		inline constexpr double kPortRadius = 4.5;
		inline constexpr double kFontPointSize = 8.0;

		inline constexpr double kSceneBaseWidth = 1200.0;
		inline constexpr double kSceneBaseHeight = 800.0;
		inline constexpr double kSceneMargin = 30.0;

		inline const QColor kBackground(0xF5, 0xFA, 0xFF);
		inline const QColor kNodeFill(0xFF, 0xFF, 0xFF);
		inline const QColor kNodeBorder(0x24, 0x70, 0xB0);
		inline const QColor kNodeBorderSelected(0xFF, 0x9F, 0x43);
		inline const QColor kText(0x00, 0x00, 0x00);
		inline const QColor kPortInput(0x4A, 0x96, 0xD8);
		inline const QColor kPortOutput(0x4A, 0x96, 0xD8);
		inline const QColor kPortCommand(0xFF, 0x9F, 0x43);
		inline const QColor kLinkData(0x4A, 0x96, 0xD8);
		inline const QColor kLinkCommand(0xFF, 0x9F, 0x43);
		inline const QColor kLinkSelected(0xE8, 0x89, 0x2E);
	}
}
