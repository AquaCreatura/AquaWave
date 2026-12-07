#pragma once

#include <QtWidgets/qlistwidget.h>

namespace scheme
{
	class SchemePalette : public QListWidget
	{
		Q_OBJECT
	public:
		explicit SchemePalette(QWidget* parent = nullptr);

	signals:
		void NodeRequested(int ark_type);

	protected:
		QMimeData* mimeData(const QList<QListWidgetItem*> items) const override;
	};
}
