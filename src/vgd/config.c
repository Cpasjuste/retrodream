// the configuration, at the same place in the driver ("cfg") and in the boot stage ("config", written by the launcher)
#include "vgd.h"
vgd_config_t NAME __attribute__((section(".cfg")));
#if defined(VGD_CHD) && defined(VGD_BOOT)
chd_index_t chd_index __attribute__((section(".index")));   // written by the launcher too
#endif
