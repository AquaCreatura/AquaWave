#pragma once
// Мини-карта графика (как в играх): маленькая картинка обзора из тайлера и
// прямоугольник текущего вида. Слева от карты - кнопка сворачивания. Картинка
// запрашивается у ChartTiler раз в секунду (не каждый кадр), перетаскивание
// внутри карты двигает вид графика.

#include "GUI/gui_defs.h"

#include <QColor>
#include <QImage>
#include <QPointF>
#include <QRectF>
#include <QTimer>
#include <QWidget>

using namespace aqua_gui;

class QPainter;
class QHelpEvent;

class ChartInterface;
class ChartTiler;

class ChartMinimap : public QWidget
{
	Q_OBJECT
public:
	ChartMinimap(ChartInterface* chart, ChartTiler& tiler, ChartScaleInfo& scale_info);

	void EnableDarkMode(bool is_dark);
	// Пересчитать размер и положение в правом верхнем углу графика.
	void Relayout();

protected:
	bool eventFilter(QObject* watched, QEvent* event) override;
	bool event(QEvent* event) override;
	void paintEvent(QPaintEvent* event) override;
	void showEvent(QShowEvent* event) override;
	void hideEvent(QHideEvent* event) override;
	void mousePressEvent(QMouseEvent* event) override;
	void mouseMoveEvent(QMouseEvent* event) override;
	void mouseReleaseEvent(QMouseEvent* event) override;

private:
	QRectF ButtonRect() const;
	QRectF MapRect() const;
	void ToggleExpanded();
	void RefreshImage();
	void EnsureImage();
	void OnTimer();
	void DeferredRelayout();
	void DragTo(const QPoint& pos);
	void UpdateCursor(const QPoint& pos);
	HorVerLim<double> MapWorldBounds() const;
	QPointF MapPointToWorld(const QPoint& pos) const;
	void DrawButton(QPainter& painter) const;
	void DrawMap(QPainter& painter) const;

	ChartInterface*			chart_{ nullptr };
	ChartTiler&				tiler_;
	ChartScaleInfo&			scale_info_;
	QTimer					timer_;
	QTimer					deferred_timer_;	// отложенный refresh после ресайза/разворота
	QImage					map_image_;
	HorVerLim<double>		rendered_world_{ { 0., 0. }, { 0., 0. } };
	HorVerLim<double>		failed_world_{ { 0., 0. }, { 0., 0. } };	// уже пробовали, данных нет - ждём таймер
	bool					expanded_{ true };
	bool					relayout_queued_{ false };
	int						map_w_{ 0 };
	int						map_h_{ 0 };

	bool					dragging_{ false };
	double					drag_offset_x_{ 0. };
	double					drag_offset_y_{ 0. };
	QColor					panel_bg_, panel_border_, button_bg_, button_border_, glyph_color_, view_border_, view_outline_, view_fill_;
};
