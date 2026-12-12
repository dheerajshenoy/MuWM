#include "IdleInhibitor.hpp"

IdleInhibitor::IdleInhibitor(MuWM &muwm, wlr_idle_inhibitor_v1 *ib)
    : m_muwm(muwm), m_inhibitor(ib)
{
    m_destroy_listener.connect(&m_inhibitor->events.destroy, this,
                               &IdleInhibitor::on_destroy);
}

void
IdleInhibitor::on_destroy(wlr_surface *)
{
    m_muwm.remove_idle_inhibitor(this);
}
