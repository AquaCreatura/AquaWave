#include "SchemeView.h"

#include "SchemeScene.h"

#include "Scheme/SchemeDefs.h"

#include <QtCore/qmimedata.h>
#include <QtCore/qfile.h>
#include <QtCore/qtextstream.h>
#include <QtGui/qevent.h>
#include <QtGui/qpainter.h>
#include <QtGui/qpainterpath.h>
#include <QtWidgets/qframe.h>
#include <QtWidgets/qscrollbar.h>

namespace scheme
{
	namespace
	{
		constexpr double kZoomMax = 3.0;
		constexpr double kZoomMin = 1.0 / kZoomMax;
		constexpr double kZoomStep = 1.15;
	}

	SchemeView::SchemeView(QWidget* parent)
		: QGraphicsView(parent)
	{
		setRenderHint(QPainter::Antialiasing, true);
		setRenderHint(QPainter::TextAntialiasing, true);
		// Rubber band рисуем сами, чтобы он был привязан к координатам сцены
		// (встроенный работает в координатах viewport'а и «плывёт» при панораме).
		setDragMode(QGraphicsView::NoDrag);
		setRubberBandSelectionMode(Qt::IntersectsItemShape);
		setTransformationAnchor(QGraphicsView::AnchorUnderMouse);
		setResizeAnchor(QGraphicsView::NoAnchor);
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

		if (event->button() == Qt::LeftButton && !panning_)
		{
			QGraphicsView::mousePressEvent(event);

			// Клик по пустому месту — стартуем собственный rubber band,
			// привязанный к точке сцены. Если под курсором был айтем,
			// он уже забрал grabber, и rubber band не нужен.
			if (scene() && !scene()->mouseGrabberItem())
			{
				rubber_band_active_ = true;
				rubber_origin_scene_ = mapToScene(event->pos());
				rubber_current_scene_ = rubber_origin_scene_;

				if (!(event->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier)))
					scene()->clearSelection();
			}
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

			// Rubber band активен — перерисовываем его от фиксированной
			// точки сцены к текущей позиции мыши (mapToScene уже учитывает
			// новый scroll). Selection в сцене обновляется каждый кадр.
			if (rubber_band_active_)
			{
				rubber_current_scene_ = mapToScene(event->pos());
				UpdateRubberBandSelection(event->modifiers());
				if (scheme_scene_)
					scheme_scene_->SetRubberBand(
						QRectF(rubber_origin_scene_, rubber_current_scene_));
				event->accept();
				return;
			}

			// Перетаскивание нода при панораме: пробрасываем, только если
			// в сцене есть grabber (иначе нечего «двигать»).
			if ((event->buttons() & (Qt::LeftButton | Qt::MiddleButton)) &&
				scene() && scene()->mouseGrabberItem())
				QGraphicsView::mouseMoveEvent(event);

			event->accept();
			return;
		}

		if (rubber_band_active_)
		{
			rubber_current_scene_ = mapToScene(event->pos());
			UpdateRubberBandSelection(event->modifiers());
			if (scheme_scene_)
				scheme_scene_->SetRubberBand(
					QRectF(rubber_origin_scene_, rubber_current_scene_));
			event->accept();
			return;
		}

		QGraphicsView::mouseMoveEvent(event);
	}

	void SchemeView::mouseReleaseEvent(QMouseEvent* event)
	{
		if (event->button() == Qt::RightButton && panning_)
		{
			// Отпускание правой НЕ трогает rubber band — продолжаем
			// рисовать его, пока зажата левая.
			panning_ = false;
			viewport()->unsetCursor();
			event->accept();
			return;
		}

		if (event->button() == Qt::LeftButton && rubber_band_active_)
		{
			rubber_current_scene_ = mapToScene(event->pos());
			UpdateRubberBandSelection(event->modifiers());

			rubber_band_active_ = false;
			if (scheme_scene_)
				scheme_scene_->ClearRubberBand();
			event->accept();
			return;
		}

		QGraphicsView::mouseReleaseEvent(event);
	}

	void SchemeView::wheelEvent(QWheelEvent* event)
	{
		if (!(event->modifiers() & Qt::ControlModifier))
		{
			QGraphicsView::wheelEvent(event);
			return;
		}

		const double current = transform().m11();
		const double factor = (event->angleDelta().y() > 0) ? kZoomStep : 1.0 / kZoomStep;
		const double target = qBound(kZoomMin, current * factor, kZoomMax);
		const double effective = target / current;

		scale(effective, effective);
		event->accept();
	}

	void SchemeView::UpdateRubberBandSelection(Qt::KeyboardModifiers mods)
	{
		if (!scene())
			return;

		const QRectF rect = QRectF(rubber_origin_scene_, rubber_current_scene_).normalized();
		QPainterPath path;
		path.addRect(rect);

		// Qt::KeyboardModifiers нельзя передать напрямую: второй аргумент
		// setSelectionArea должен быть Qt::ItemSelectionOperation.
		// Ctrl эквивалентен добавлению к выделению, иначе — замена.
		const Qt::ItemSelectionOperation op =
			(mods & Qt::ControlModifier) ? Qt::AddToSelection : Qt::ReplaceSelection;

		// Перегрузка: (path, selectionOperation, mode, deviceTransform)
		scene()->setSelectionArea(path, op, Qt::IntersectsItemShape, QTransform());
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