// Custom Vulkan drivers for Adreno phones: a zip with meta.json and the driver's .so, as made for adrenotools (Turnip and others)
int drv_import(const char*zip,const char*dir,char*so,char*name,char*err); // unpacks into dir. so: file to load, name: for the player (each 120), err 160
