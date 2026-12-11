


#include "Arks/Interfaces/base_impl/ark_base.h"
#include "helpers/FileDataManager.h"
#include "window/FileSourceDialog.h"

namespace file_source
{
    // Ark implementation for sending data from a file source
    class FileSourceArk : public aqua::ArkBase
    {
    public:
        FileSourceArk(QWidget *main_window = nullptr);  // Constructor
        ~FileSourceArk(); // Destructor

        // Sends data information to the destination
        virtual bool SendData(aqua::DataInfo const & data_info) override;

        // Sends a Dove object (e.g., command or signal)
        virtual bool PostDove(aqua::DoveSptr const & sent_dove) override;

        QJsonObject GetSettings() const override;
        void SetSettings(const QJsonObject& settings) override;

        // Category stays kSource in both modes; the concrete identifier
        // switches to kSdrImmitator, which also changes title/icon/behavior.
        aqua::ArkTypeDescr GetType() const override;
        aqua::ArkInfo GetArkInfo() const override;

        // Instance-independent description of the plain file mode. The SDR
        // registry / DLL entry point exports this; the live node overrides
        // it dynamically when the imitation mode is on.
        static aqua::ArkInfo StaticArkInfo();
        // Register this node in the scheme's ark registry (built-in manifest).
        static void RegisterArk();
    protected:
        // The live identity: kFileSource or kSdrImmitator (see sdr_imitation_).
        aqua::ArkType CurrentType() const;
        void UpdateSource();
        // Enables/disables the SDR-imitation mode: swaps the node identity
        // (type/key/title/icon), resets the connected sinks and re-negotiates
        // the streams so consumers re-initialize against the new identity.
        void SetSdrImitatorMode(bool enabled);
        // Asks the connected Spectral Viewer for its current time selection and
        // returns it as a file-relative [0,1] range. Falls back to the whole file
        // when no viewer (or no selection) is available. This is what keeps the
        // other nodes from having to know about file ranges.
        aqua::Limits<double> ResolveTimeBounds();
    protected:
        FileDataManager                     listener_man_; // Manages file listeners
        QPointer<FileSourceDialog>			dialog_;        // Settings dialog interface
        FileSourceDescription               descr_;     // File parameters
		QWidget *							qmain_window_ = nullptr; //Pointer to main to change tittles
        // SDR-imitation state (persisted in settings; see Stage C for the
        // reader behaviour).
        bool                                sdr_imitation_{ false };
    };
};
