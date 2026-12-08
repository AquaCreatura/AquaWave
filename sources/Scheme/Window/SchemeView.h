#pragma once

#include <QtCore/qpoint.h>
#include <QtWidgets/qgraphicsview.h>

class QMouseEvent;
class QKeyEvent;
class QDragEnterEvent;
class QDragMoveEvent;
class QDropEvent;

namespace scheme
{
	class SchemeScene;

	// Canvas view: right-button panning, rubber-band selection and palette drops.
	class SchemeView : public QGraphicsView
	{
	public:
		explicit SchemeView(QWidget* parent = nullptr);

		void SetScene(SchemeScene* scene);

	protected:
		void mousePressEvent(QMouseEvent* event) override;
		void mouseMoveEvent(QMouseEvent* event) override;
		void mouseReleaseEvent(QMouseEvent* event) override;
		void keyPressEvent(QKeyEvent* event) override;
		void dragEnterEvent(QDragEnterEvent* event) override;
		void dragMoveEvent(QDragMoveEvent* event) override;
		void dropEvent(QDropEvent* event) override;
		void wheelEvent(QWheelEvent* event) override;
	private:
		void UpdateRubberBandSelection(Qt::KeyboardModifiers mods);

		bool rubber_band_active_ = false;
		QPointF rubber_origin_scene_;
		QPointF rubber_current_scene_;

	private:
		SchemeScene*	scheme_scene_ = nullptr;
		bool			panning_ = false;
		QPoint			pan_start_;
		QPoint			pan_origin_;
	};
}
