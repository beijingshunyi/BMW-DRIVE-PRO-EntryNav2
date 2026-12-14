/* test_plugin_load.cpp — Emulates HmiMain3D ManagedPluginApp::init under qemu-arm.
 * Loads target libAppFramework.A.so (RTLD_GLOBAL), then libBMWDrivePro.so (RTLD_NOW|RTLD_LOCAL),
 * resolves pluginAppInfo, verifies all 24-byte descriptor fields, and confirms no symbol leakage.
 */
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define CHECK(cond) \
    do { \
        if (!(cond)) { \
            fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); \
            return 1; \
        } \
    } while (0)

int main(int argc, char **argv)
{
    CHECK(argc == 3);
    void *fw = dlopen("libAppFramework.A.so", RTLD_NOW | RTLD_GLOBAL);
    if (!fw) {
        fprintf(stderr, "dlopen(libAppFramework.A.so) failed: %s\n", dlerror());
    }
    CHECK(fw != NULL);

    void *plug = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
    if (!plug) {
        fprintf(stderr, "dlopen(%s) failed: %s\n", argv[1], dlerror());
    }
    CHECK(plug != NULL);

    const unsigned char *info = (const unsigned char *)dlsym(plug, "pluginAppInfo");
    CHECK(info != NULL);

    uint16_t major = 0, minor = 0;
    const char *name = NULL;
    const char *vendor = NULL;
    uint32_t rhmi = 0;
    void *create_fn = NULL;
    void *destroy_fn = NULL;

    memcpy(&major,      info + 0,  2);
    memcpy(&minor,      info + 2,  2);
    memcpy(&name,       info + 4,  4);
    memcpy(&vendor,     info + 8,  4);
    memcpy(&rhmi,       info + 12, 4);
    memcpy(&create_fn,  info + 16, 4);
    memcpy(&destroy_fn, info + 20, 4);

    CHECK(sizeof(void *) == 4);
    CHECK(major == 1 && minor == 0 && rhmi == 1);
    CHECK(name != NULL && strcmp(name, argv[2]) == 0);
    CHECK(vendor != NULL && strlen(vendor) > 0);
    CHECK(create_fn != NULL && destroy_fn != NULL);

    /* Ensure internal engine symbols stayed hidden */
    CHECK(dlsym(plug, "dp_ui_render_frame") == NULL);
    CHECK(dlsym(plug, "dp_telemetry_init") == NULL);

    printf("PASS: %s loaded with Q2051B1R libAppFramework.A.so (RTLD_NOW); "
           "pluginAppInfo=%s v%u.%u rhmi=%u create=%p destroy=%p\n",
           argv[1], name, (unsigned)major, (unsigned)minor, (unsigned)rhmi, create_fn, destroy_fn);
    return 0;
}
