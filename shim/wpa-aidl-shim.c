/*
 * LD_PRELOAD shim for vendor AIDL wpa_supplicant builds.
 *
 * Android recovery has no service manager.  The vendor supplicant exits when
 * AServiceManager_addService() cannot register its ISupplicant service.  This
 * shim only treats that exact registration as successful; every other service
 * API call is forwarded to the system implementation.
 */

#include <dlfcn.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdint.h>
#include <unistd.h>
#include <stdio.h>
#include <string.h>

#ifndef O_CLOEXEC
#define O_CLOEXEC 0
#endif

#define SUPPLICANT_SERVICE "android.hardware.wifi.supplicant.ISupplicant/default"

typedef struct AIBinder AIBinder;
typedef int32_t binder_status_t;

static void shim_kmsg(const char *message) {
    int fd = open("/dev/kmsg", O_WRONLY | O_CLOEXEC);
    if (fd >= 0) {
        char line[320];
        int length = snprintf(line, sizeof(line), "<4>wpa-aidl-shim: %s\n", message);
        if (length > 0) {
            if ((size_t)length > sizeof(line)) {
                length = (int)sizeof(line);
            }
            (void)write(fd, line, (size_t)length);
        }
        close(fd);
    }
}

static bool supplicant_service(const char *instance) {
    return instance != NULL && strcmp(instance, SUPPLICANT_SERVICE) == 0;
}

binder_status_t AServiceManager_addService(AIBinder *binder, const char *instance) {
    if (supplicant_service(instance)) {
        shim_kmsg("pretending ISupplicant/default registration succeeded");
        return 0;
    }
    typedef binder_status_t (*fn)(AIBinder *, const char *);
    fn original = (fn)dlsym(RTLD_NEXT, "AServiceManager_addService");
    if (original == NULL) {
        shim_kmsg("AServiceManager_addService is unavailable; returning failure");
        return -1;
    }
    return original(binder, instance);
}

binder_status_t AServiceManager_addServiceWithFlags(AIBinder *binder, const char *instance, int32_t flags) {
    if (supplicant_service(instance)) {
        char message[256];
        snprintf(message, sizeof(message),
                 "pretending ISupplicant/default registration succeeded (flags=%d)",
                 (int)flags);
        shim_kmsg(message);
        return 0;
    }
    typedef binder_status_t (*fn)(AIBinder *, const char *, int32_t);
    fn original = (fn)dlsym(RTLD_NEXT, "AServiceManager_addServiceWithFlags");
    if (original == NULL) {
        shim_kmsg("AServiceManager_addServiceWithFlags is unavailable; returning failure");
        return -1;
    }
    return original(binder, instance, flags);
}

bool AServiceManager_isDeclared(const char *instance) {
    if (supplicant_service(instance)) {
        shim_kmsg("pretending ISupplicant/default is declared");
        return true;
    }
    typedef bool (*fn)(const char *);
    fn original = (fn)dlsym(RTLD_NEXT, "AServiceManager_isDeclared");
    if (original == NULL) {
        shim_kmsg("AServiceManager_isDeclared is unavailable; returning false");
        return false;
    }
    return original(instance);
}
