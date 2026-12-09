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

		// Theme-aware colours. Initialised to the light palette; style::ApplyTheme()
		// mutates them and the scene repaints. 'inline' guarantees a single shared
		// instance across every translation unit (node item, link item, scene).
		inline QColor kBackground(0xF5, 0xFA, 0xFF);
		inline QColor kNodeFill(0xFF, 0xFF, 0xFF);
		inline QColor kNodeBorder(0x24, 0x70, 0xB0);
		inline QColor kNodeBorderSelected(0xFF, 0x9F, 0x43);
		inline QColor kText(0x00, 0x00, 0x00);
		inline QColor kPortInput(0x4A, 0x96, 0xD8);
		inline QColor kPortOutput(0x4A, 0x96, 0xD8);
		inline QColor kPortCommand(0xFF, 0x9F, 0x43);
		inline QColor kLinkData(0x4A, 0x96, 0xD8);
		inline QColor kLinkCommand(0xFF, 0x9F, 0x43);
		inline QColor kLinkSelected(0xE8, 0x89, 0x2E);

		// Switch the whole scheme palette to match the active app theme.
		// Dark palette is derived from the sunset-over-ocean artwork used by
		// space_scheme.qss (deep-ocean background, slate nodes, orange accent).
		inline void ApplyTheme(bool dark)
		{
			if (dark)
			{
				kBackground          = QColor(0x16, 0x23, 0x2B);
				kNodeFill            = QColor(0x22, 0x32, 0x3F);
				kNodeBorder          = QColor(0x5A, 0xA9, 0xE6);
				kNodeBorderSelected  = QColor(0xE8, 0x92, 0x5A);
				kText                = QColor(0xE9, 0xED, 0xF1);
				kPortInput           = QColor(0x5A, 0xA9, 0xE6);
				kPortOutput          = QColor(0x5A, 0xA9, 0xE6);
				kPortCommand         = QColor(0xE8, 0x92, 0x5A);
				kLinkData            = QColor(0x5A, 0xA9, 0xE6);
				kLinkCommand         = QColor(0xE8, 0x92, 0x5A);
				kLinkSelected        = QColor(0xE8, 0x92, 0x5A);
			}
			else
			{
				kBackground          = QColor(0xF5, 0xFA, 0xFF);
				kNodeFill            = QColor(0xFF, 0xFF, 0xFF);
				kNodeBorder          = QColor(0x24, 0x70, 0xB0);
				kNodeBorderSelected  = QColor(0xFF, 0x9F, 0x43);
				kText                = QColor(0x00, 0x00, 0x00);
				kPortInput           = QColor(0x4A, 0x96, 0xD8);
				kPortOutput          = QColor(0x4A, 0x96, 0xD8);
				kPortCommand         = QColor(0xFF, 0x9F, 0x43);
				kLinkData            = QColor(0x4A, 0x96, 0xD8);
				kLinkCommand         = QColor(0xFF, 0x9F, 0x43);
				kLinkSelected        = QColor(0xE8, 0x89, 0x2E);
			}
		}
	}
}
