#include "IdleInhibitor.hpp"

IdleInhibitor::IdleInhibitor(MuWM &muwm, wlr_idle_inhibitor_v1 *ib)
    : muwm(muwm), inhibitor(ib)
{
    destroy_listener.connect(&inhibitor->events.destroy, this,
                             &IdleInhibitor::on_destroy);
}

void
IdleInhibitor::on_destroy(wlr_surface *)
{
    muwm.remove_idle_inhibitor(this);
}
