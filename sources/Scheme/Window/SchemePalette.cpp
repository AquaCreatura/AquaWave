#include "SchemePalette.h"

#include "Scheme/SchemeCatalog.h"
#include "Scheme/SchemeDefs.h"

#include <QtCore/qmimedata.h>
#include <QtGui/qicon.h>

namespace scheme
{
	SchemePalette::SchemePalette(QWidget* parent)
		: QListWidget(parent)
	{
		setDragEnabled(true);
		setDragDropMode(QAbstractItemView::DragOnly);
		setSelectionMode(QAbstractItemView::SingleSelection);
		setIconSize(QSize(18, 18));
		setSpacing(1);

		for (const auto& descriptor : ArkCatalog())
		{
			QListWidgetItem* item = new QListWidgetItem(this);
			item->setText(QString::fromUtf8(descriptor.title));
			item->setData(Qt::UserRole, static_cast<int>(descriptor.type));
			item->setToolTip(tr("Drag onto the scheme or double-click to add"));
			item->setSizeHint(QSize(0, 26));
			if (descriptor.icon_path[0] != '\0')
				item->setIcon(QIcon(QString::fromUtf8(descriptor.icon_path)));
		}

		connect(this, &QListWidget::itemDoubleClicked, this,
			[this](QListWidgetItem* item) {
				if (item)
					emit NodeRequested(item->data(Qt::UserRole).toInt());
			});
	}

	QMimeData* SchemePalette::mimeData(const QList<QListWidgetItem*> items) const
	{
		if (items.isEmpty())
			return nullptr;

		QMimeData* mime = new QMimeData();
		mime->setData(QString::fromLatin1(kNodeMimeType),
			QByteArray::number(items.first()->data(Qt::UserRole).toInt()));
		return mime;
	}
}
