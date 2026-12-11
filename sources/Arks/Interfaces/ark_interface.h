#pragma once

#include "ark_defs.h"

#include <QtCore/qjsonobject.h>
#include <QtCore/qobject.h>

namespace aqua
{

class ArkInterface: public QObject, public std::enable_shared_from_this<ArkInterface>
{
    Q_OBJECT
public:
    typedef  std::shared_ptr<ArkInterface> sptr;
        
                        ArkInterface    () = default;
    virtual             ~ArkInterface   () = default;
    virtual bool        PostDove        (std::shared_ptr<DoveParrent> const & sent_dove) = 0; //Main function, which allow arks to communicate
    virtual StrongFleet GetSourceArks   () = 0;
    virtual StrongFleet GetSinkArks     () = 0;
    virtual StrongFleet GetCmdArks      () = 0;
    virtual bool        SendData        (DataInfo const & data_info) = 0;

    // Persisted node configuration. Arks override these to expose the part of
    // their state that belongs in the scheme file; the default is empty.
    virtual QJsonObject GetSettings     () const { return QJsonObject(); }
    virtual void        SetSettings     (const QJsonObject& settings) { Q_UNUSED(settings); }

    // Typed self-description. GetType() returns the (category, identifier)
    // pair and is the single source of an ark's identity (the old GetArkType()
    // is gone - use GetType().type). GetArkInfo() returns the full
    // presentation-level description the scheme uses: key, title, icon and the
    // number of input/output/command connection points. Both may change at
    // runtime (see ArkInfoChanged).
    virtual ArkTypeDescr GetType        () const = 0;
    virtual ArkInfo      GetArkInfo     () const
    {
        ArkInfo info;
        info.type = GetType();
        return info;
    }

signals:
    // Emitted whenever GetArkInfo()/GetType() results change (e.g. FileSource
    // switches into the SDR-imitation mode). The scheme listens and refreshes
    // the node presentation (title, icon, ports) in real time. May be emitted
    // from worker threads: connections are queued automatically.
    void ArkInfoChanged();
};


}
