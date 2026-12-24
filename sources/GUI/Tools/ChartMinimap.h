#pragma once
// Мини-карта графика (как в играх): маленькая картинка обзора из тайлера и
// прямоугольник текущего вида. Слева от карты - кнопка сворачивания. Картинка
// считается в собственном рабочем потоке мини-карты по запросу раз в секунду,
// GUI забирает готовую; перетаскивание внутри карты двигает вид графика.

#include "GUI/gui_defs.h"
#include "GUI/Tools/Chart drawers/QimageZoomer.h"

#include <QColor>
#include <QImage>
#include <QPointF>
#include <QRectF>
#include <QTimer>
#include <QWidget>

#include <atomic>
#include <thread>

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
	~ChartMinimap();

	void EnableDarkMode(bool is_dark);
	// Пересчитать размер и положение в правом верхнем углу графика.
	void Relayout();
	// Остановить рабочий поток (зовётся до разрушения тайлера графика).
	void Shutdown();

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
	// --- геометрия карты ---
	QRectF ButtonRect() const;
	QRectF MapRect() const;
	HorVerLim<double> MapWorldBounds() const;
	QPointF MapPointToWorld(const QPoint& pos) const;

	// --- фоновый обзор ---
	void RequestRefresh();
	QImage RenderTileOverview(const HorVerLim<double>& world_bounds, const HV_Info<int>& size, const Limits<double>& power_bounds);
	void OnRenderFinished(const QImage& image, const HorVerLim<double>& world_bounds, const HV_Info<int>& size);
	void EnsureImage();

	// --- взаимодействие ---
	void ToggleExpanded();
	void DragTo(const QPoint& pos);
	void UpdateCursor(const QPoint& pos);

	// --- отрисовка ---
	void DrawButton(QPainter& painter) const;
	void DrawMap(QPainter& painter) const;

	// --- события ---
	void DeferredRelayout();

	// --- связи ---
	ChartInterface*			chart_{ nullptr };
	ChartTiler&				tiler_;
	ChartScaleInfo&			scale_info_;

	// --- геометрия и состояние виджета ---
	struct Layout
	{
		bool	expanded{ true };
		bool	relayout_queued{ false };
		int		map_w{ 0 };
		int		map_h{ 0 };
	} layout_;
	struct Drag
	{
		bool	active{ false };
		double	offset_x{ 0. };
		double	offset_y{ 0. };
	} drag_;
	QTimer					refresh_timer_;	// раз в секунду запускает обзор
	QTimer					resize_timer_;	// дебаунс после ресайза/разворота

	// --- картинка обзора (GUI поток) ---
	QImage					map_image_;
	HorVerLim<double>		image_world_{ { 0., 0. }, { 0., 0. } };	// для каких границ посчитана map_image_
	HorVerLim<double>		empty_world_{ { 0., 0. }, { 0., 0. } };	// границы, где тайл пуст - ждём таймер

	// --- фоновый рендер обзора ---
	std::thread				worker_;
	std::atomic<bool>		rendering_{ false };	// поток мини-карты ещё считает
	bool					stopped_{ false };
	QimageZoomer			overview_zoomer_;	// только рабочий поток
	dynamic_qimage			tile_image_;		// только рабочий поток

	// --- палитра ---
	struct Palette
	{
		QColor panel_bg;
		QColor panel_border;
		QColor button_bg;
		QColor button_border;
		QColor glyph;
		QColor view_border;
		QColor view_outline;
		QColor view_fill;
	} palette_;
};
