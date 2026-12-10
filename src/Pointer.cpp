#include "Pointer.hpp"

Pointer::Pointer(MuWM &muwm, wlr_input_device *device)
    : muwm(muwm), device(device)
{
    destroy.connect(&device->events.destroy, this, &Pointer::on_destroy);
}

void
Pointer::on_destroy(void *)
{
    muwm.remove_pointer(this); // deletes this, so it must be last
}
