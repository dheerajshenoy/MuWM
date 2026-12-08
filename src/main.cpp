#include "MuWM.hpp"

#include <cstdlib>

int
main()
{
    wlr_log_init(WLR_INFO, nullptr);

    MuWM muwm;
    if (!muwm.init() || !muwm.run())
    {
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}
