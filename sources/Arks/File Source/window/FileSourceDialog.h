#include "special_defs/file_souce_defs.h"

#include <qdialog.h>
#include "ui_file_settings_dialog.h"
#include "Utilities/qt_utility.h"

using namespace aqua;
namespace file_source
{
    // Dialog for file source settings
    class FileSourceDialog : public QDialog
    {
    Q_OBJECT
    public:
        FileSourceDialog(); // Constructor
        ~FileSourceDialog();
        // Returns selected file parameters
        const FileSourceDescription& GetFileInfo() const;
        const bool         InitFromFileName(const QString& file_name);
        // Restore persisted SDR-imitation configuration (independent of the file).
        void SetSdrConfig(bool enabled, int64_t samplerate_hz, int sweep_pause_msec);

        void StartProcessingParams();        // Slot for OK button logic
    signals:
        // Signal to update the source when parameters change
        void UpdateSourceNeed();
    protected:
        // Slot to handle file path selection
        void OnChooseFilePath();
		bool ParseWavHeader(const QString& file_name);
		bool ParseFileName(const QString& file_name);
        bool UpdateDataInfo(const QString& file_name);
		void UpdateDataTypes();

        // Slot triggered when data type selection changes
        void OnDataTypeChanged();

    protected:
        Ui::FileSettingsDialog  ui_;			// UI components from .ui file
        FileSourceDescription               edit_file_info_;		// Current file parameters
		FileSourceDescription				actual_file_info_;	//
        utility_aqua::DelayedCaller     path_edit_debouncer_{ 500, true, this }; // задержка обновления пути
    };
};
