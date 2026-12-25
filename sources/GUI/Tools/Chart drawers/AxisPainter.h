#pragma once
#include "ChartColorScheme.h"
#include "GUI/gui_defs.h"

#include "qelapsedtimer.h"
#include <qimage.h>
#include <qpainter.h>
#include <qstring.h>

#include <atomic>
#include <mutex>
#include <thread>

namespace aqua_gui
{
/*
Class, which works with the scale
    and grid ________  
            /___/___/ - Mhz
           /___/___/ - sec
*/
class AxisManager
{
public:
    AxisManager(const ChartScaleInfo& base_scale_info);
    ~AxisManager();
    // Дождаться фоновой отрисовки слоя осей (вызывается из ~ChartInterface).
    void Shutdown();
    /*
        Init suffix of the oxis (empty, to stay same)
    */ 
    void InitHorizontal  (const QString &ox_name);
    /*
        Init suffix of the oxis (empty, to stay same)
    */ 
    void InitVertical    (const QString &oy_name);
/*
        Main function, which redraw the grid
     */
    bool DrawAxis(QPainter& passed_painter);
   
    void EnableDarkMode(const bool is_dark);
    bool IsDarkMode() const { return is_dark_mode_; }
    bool IsUserActionMode() const {return user_action_mode_; }
private:
    bool ShouldRedraw() const;
    // Фоновая сборка базового слоя осей: градиент маржинов + сетка + рамка.
    void StartGridRender();

//Info about lines on axis
struct LinesInfo
{
    std::pair<int   , int   >   empty_margin_ {10,10}       ; //margins at the begining and at the end
    int                         range_between_lines_px_ {40}; //minimum range between lines
    //Info about line of the grid
    struct LineInfo
    {
        int     pixel_number_;
        double  value_;
        bool    is_text_line_{false};             
    }; 
    std::vector<LineInfo>       grid_lines_      ;
    double                      grid_lines_delta_; //Delta between lines
    bool FillLineVectors(const int distance_px, const Limits<double>& val_bounds);
    int  GetFloatStringPower();
};

struct GridInfo
{
    LinesInfo               grid_info;
    QString                 qstr_suffix;
};
    HV_Info<GridInfo>       axis_;
    bool                    need_be_updated_ {true};
    // Базовый слой (градиент маржинов + сетка + рамка) готовится в фоновом потоке
    // и кэшируется; моментально перерисовываются только узкие полосы с засечками и числами.
    QImage                  grid_image_;
    std::mutex              grid_mutex_;
    std::thread             grid_worker_;
    std::atomic<bool>       grid_rendering_{ false };
    bool                    grid_stale_{ true };
    QPixmap                 hor_strip_;
    QPixmap                 vert_strip_;
    const ChartScaleInfo&   scale_info_;
    HV_Info<Limits<double>> last_val_scaled_bounds_;
    HV_Info<int>            last_widget_size_;
	HV_Info<int>            last_chart_size_;
	bool					is_dark_mode_{ true };
    bool                    user_action_mode_{ false };
    QElapsedTimer           user_action_timer_;
	AxisColorScheme			colors_;
};

}
