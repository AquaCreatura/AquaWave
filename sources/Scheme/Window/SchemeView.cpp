#include "SchemeView.h"

#include "SchemeScene.h"

#include "Scheme/SchemeDefs.h"

#include <QtCore/qmimedata.h>
#include <QtGui/qevent.h>
#include <QtGui/qpainter.h>
#include <QtWidgets/qframe.h>
#include <QtWidgets/qscrollbar.h>

namespace scheme
{
	SchemeView::SchemeView(QWidget* parent)
		: QGraphicsView(parent)
	{
		setRenderHint(QPainter::Antialiasing, true);
		setRenderHint(QPainter::TextAntialiasing, true);
		setDragMode(QGraphicsView::RubberBandDrag);
		setRubberBandSelectionMode(Qt::IntersectsItemShape);
		setTransformationAnchor(QGraphicsView::AnchorUnderMouse);
		setResizeAnchor(QGraphicsView::AnchorViewCenter);
		setFocusPolicy(Qt::StrongFocus);
		setAcceptDrops(true);
		setFrameShape(QFrame::NoFrame);
		setAlignment(Qt::AlignLeft | Qt::AlignTop);
	}

	void SchemeView::SetScene(SchemeScene* scene)
	{
		scheme_scene_ = scene;
		setScene(scene);
	}

	void SchemeView::mousePressEvent(QMouseEvent* event)
	{
		if (event->button() == Qt::RightButton)
		{
			panning_ = true;
			pan_start_ = event->pos();
			pan_origin_ = QPoint(horizontalScrollBar()->value(), verticalScrollBar()->value());
			viewport()->setCursor(Qt::ClosedHandCursor);
			event->accept();
			return;
		}

		QGraphicsView::mousePressEvent(event);
	}

	void SchemeView::mouseMoveEvent(QMouseEvent* event)
	{
		if (panning_)
		{
			const QPoint delta = event->pos() - pan_start_;
			horizontalScrollBar()->setValue(pan_origin_.x() - delta.x());
			verticalScrollBar()->setValue(pan_origin_.y() - delta.y());
			event->accept();
			return;
		}

		QGraphicsView::mouseMoveEvent(event);
	}

	void SchemeView::mouseReleaseEvent(QMouseEvent* event)
	{
		if (panning_ && event->button() == Qt::RightButton)
		{
			panning_ = false;
			viewport()->unsetCursor();
			event->accept();
			return;
		}

		QGraphicsView::mouseReleaseEvent(event);
	}

	void SchemeView::keyPressEvent(QKeyEvent* event)
	{
		if ((event->key() == Qt::Key_Delete || event->key() == Qt::Key_Backspace) && scheme_scene_)
		{
			scheme_scene_->DeleteSelection();
			event->accept();
			return;
		}

		QGraphicsView::keyPressEvent(event);
	}

	void SchemeView::dragEnterEvent(QDragEnterEvent* event)
	{
		if (event->mimeData()->hasFormat(QString::fromLatin1(kNodeMimeType)))
			event->acceptProposedAction();
		else
			event->ignore();
	}

	void SchemeView::dragMoveEvent(QDragMoveEvent* event)
	{
		if (event->mimeData()->hasFormat(QString::fromLatin1(kNodeMimeType)))
			event->acceptProposedAction();
		else
			event->ignore();
	}

	void SchemeView::dropEvent(QDropEvent* event)
	{
		if (!event->mimeData()->hasFormat(QString::fromLatin1(kNodeMimeType)))
		{
			event->ignore();
			return;
		}

		const int ark_type = event->mimeData()->data(QString::fromLatin1(kNodeMimeType)).toInt();
		if (scheme_scene_)
			scheme_scene_->RequestNodeDrop(ark_type, mapToScene(event->pos()));

		event->acceptProposedAction();
	}
}
