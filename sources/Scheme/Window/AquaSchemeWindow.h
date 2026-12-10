#pragma once

#include <QtCore/qpoint.h>
#include <QtCore/qstring.h>
#include <QtWidgets/qdialog.h>

#include "ui_AquaSchemeWindow.h"

class QShowEvent;

namespace scheme
{
	struct SchemeGraph;
	class SchemeScene;
	class SchemeView;

	class AquaSchemeWindow : public QDialog
	{
		Q_OBJECT
	public:
		explicit AquaSchemeWindow(QWidget* parent = nullptr);
		~AquaSchemeWindow() override;

		void SetGraph(SchemeGraph* graph);
		void Refresh();

		void SetAutoSave(bool enabled);
		void SetSchemePath(const QString& path);

		void ResetViewOrigin();

		QString AskSavePath(const QString& suggested);
		QString AskOpenPath(const QString& start_dir = QString());

	signals:
		void NodeDropRequested(int ark_type, const QPointF& position);
		void NodeDeleteRequested(const QString& node_id);
		void NodeDoubleClicked(const QString& node_id);
		void LinkCreateRequested(const QString& from, const QString& to, int kind, int from_port, int to_port);
		void LinkDeleteRequested(const QString& from, const QString& to);
		void GraphChanged();

		void SaveRequested();
		void NewRequested();
		void ChooseRequested();
		void AutoSaveChanged(bool enabled);

	protected:
		void showEvent(QShowEvent* event) override;

	private:
		// Re-apply the light/dark glyphs for the left-panel action buttons.
		void ApplyButtonIcons();

		Ui::AquaSchemeWindow	ui_;
		SchemeScene*			scene_ = nullptr;
		SchemeView*				view_ = nullptr;
	};
}
