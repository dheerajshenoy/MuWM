#include "Pointer.hpp"

#include "Cursor.hpp"

Pointer::Pointer(MuWM &muwm, wlr_input_device *device, bool is_virtual)
    : m_muwm(muwm), m_device(device)
{

    m_destroy.connect(&m_device->events.destroy, this, &Pointer::on_destroy);
}

void
Pointer::on_destroy(void *)
{
    m_muwm.remove_pointer(this);
}
