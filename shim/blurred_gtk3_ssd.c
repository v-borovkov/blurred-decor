#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

__attribute__((constructor))
static void blurred_gtk3_ssd_init(void)
{
    /* Strictly GTK3 only: gtk_container_add exists in GTK3 and was removed in GTK4 */
    if (!dlsym(RTLD_DEFAULT, "gtk_init") || !dlsym(RTLD_DEFAULT, "gtk_container_add"))
        return;

    /* Never force X11/no-CSD on xdg-desktop-portal so browser file dialogs stay native Wayland */
    char exe[512] = {0};
    ssize_t n = readlink("/proc/self/exe", exe, sizeof(exe) - 1);
    if (n > 0 && strstr(exe, "xdg-desktop-portal") != NULL)
        return;

    setenv("GDK_BACKEND", "x11", 1);
    setenv("GTK_CSD", "0", 1);
    dlopen("/usr/lib64/libgtk3-nocsd.so.0", RTLD_NOW | RTLD_GLOBAL);
}
