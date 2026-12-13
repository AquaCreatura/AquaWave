


#include "Arks/Interfaces/base_impl/ark_base.h"
#include "Scheme/ArkRegistry.h"
#include "helpers/FileDataManager.h"
#include "window/FileSourceDialog.h"

#include <vector>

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

        // Static description provider (prompt 2.1 / 2.3).
        static aqua::ArkInfo StaticArkInfo();
        // Append this node's registration(s) to the shared batch (prompt 2.3).
        // Takes the vector by reference, adds to it, never clears it, and can push
        // several Ark. A DLL plugin calls the same on its own classes.
        static void RegisterArk(std::vector<scheme::ArkRegistration>& out);
    protected:
        // True when SDR-imitation is on AND the chosen receiver rate is below the
        // file rate, i.e. the receiver must sweep the span instead of locking.
        // Single definition of that predicate (used by the status text and the log).
        bool IsSweepMode() const;
        // One-word label of the current source mode: "file" / "SDR-locked" / "SDR-sweep".
        QString SdrModeLabel() const;
        // Receiver-side negotiation of a kInitiate request: returns the parameters
        // the imitator can ACTUALLY establish, which may differ from the request.
        // Simulates real-receiver constraints (decimation from the master clock,
        // carrier tuning grid) so the integration path for a real SDR is exercised.
        aqua::InitParams NegotiateSdrSetup(const aqua::InitParams& requested) const;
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
