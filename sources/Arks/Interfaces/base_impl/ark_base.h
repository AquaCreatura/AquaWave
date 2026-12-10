#pragma once
#include "../ark_interface.h"

#ifdef emit
#undef emit
#endif
#include <tbb/spin_mutex.h>
#define emit

namespace aqua
{
    //Basic implementation
    class ArkBase : public ArkInterface
    {
    public:
        ArkBase() = default;
        virtual ~ArkBase() = default;

        //Main function, which allow arks to communicate
        virtual bool           PostDove     (DoveSptr const & sent_dove) override;
        virtual StrongFleet    GetSourceArks()  override;
        virtual StrongFleet    GetSinkArks  ()  override;
        virtual StrongFleet    GetCmdArks   ()  override;
        virtual ArkType        GetArkType   () const  override;
        // Default implementation: unknown presentation info. Concrete scheme
        // nodes override with their StaticArkInfo()/dynamic info.
        virtual ArkTypeDescr   GetType      () const  override;
        virtual ArkInfo        GetArkInfo   () const  override;
        virtual bool SendData(aqua::DataInfo const& data_info) override { return false; };
    protected:
        StrongFleet WeakToStrongFleet(WeakFleet& weak_fleet);
        bool        AddElemToTheFleet(bool do_add, WeakFleet& fleet, const ArkSptr& target_val);
    private:
        WeakFleet sink_fleet_;
        WeakFleet source_fleet_;
        WeakFleet cmd_fleet_;
        tbb::spin_mutex con_mutex_; //Can be useful to operate with connections
    };

}
