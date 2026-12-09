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
    virtual ArkType     GetArkType      () const = 0;
    virtual bool        PostDove        (std::shared_ptr<DoveParrent> const & sent_dove) = 0; //Main function, which allow arks to communicate
    virtual StrongFleet GetSourceArks   () = 0;
    virtual StrongFleet GetSinkArks     () = 0;
    virtual StrongFleet GetCmdArks      () = 0;
    virtual bool        SendData        (DataInfo const & data_info) = 0;

    // Persisted node configuration. Arks override these to expose the part of
    // their state that belongs in the scheme file; the default is empty.
    virtual QJsonObject GetSettings     () const { return QJsonObject(); }
    virtual void        SetSettings     (const QJsonObject& settings) { Q_UNUSED(settings); }
};


}
