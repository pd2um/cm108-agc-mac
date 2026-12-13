/* Switch off the AGC of C-Media USB sound chips on macOS, and keep it off.
 *
 * macOS has no control for it and the chip forgets the setting without power. This program sends
 * the standard USB Audio request itself. It neither opens nor claims the device, so the macOS sound
 * driver keeps working. It only ever talks to devices with the USB IDs listed below or given with
 * --id; finding them is a lookup in the I/O Registry that sends nothing over USB.
 */
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOCFPlugIn.h>
#include <IOKit/IOKitLib.h>
#include <IOKit/usb/IOUSBLib.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "descriptor.h"

enum { AGC = 7, GET_CUR = 0x81, SET_CUR = 0x01 };               /* USB Audio 1.0 */
enum { LOOK = 5, CHECK = 60, MAX_IDS = 8, MAX_DEVICES = 8 };    /* LOOK and CHECK in seconds */

struct id {
    unsigned vendor, product;
};

struct device {
    uint64_t connection;        /* I/O Registry ID, new for each time a device is plugged in */
    char problem[96];           /* last one reported */
    time_t next;
    int present;
};

static void say(const char *format, ...)
{
    char stamp[32];
    time_t now = time(NULL);
    va_list values;
    strftime(stamp, sizeof stamp, "%Y-%m-%d %H:%M:%S", localtime(&now));
    printf("%s ", stamp);
    va_start(values, format);
    vprintf(format, values);
    va_end(values);
    printf("\n");
    fflush(stdout);
}

static void want(CFMutableDictionaryRef match, CFStringRef key, int value)
{
    CFNumberRef number = CFNumberCreate(NULL, kCFNumberIntType, &value);
    CFDictionarySetValue(match, key, number);
    CFRelease(number);
}

static io_iterator_t find_devices(struct id id)
{
    io_iterator_t devices = 0;
    CFMutableDictionaryRef match = IOServiceMatching("IOUSBHostDevice");
    if (!match)
        return 0;
    want(match, CFSTR("idVendor"), (int)id.vendor);
    want(match, CFSTR("idProduct"), (int)id.product);
    if (IOServiceGetMatchingServices(MACH_PORT_NULL, match, &devices) != kIOReturnSuccess)
        return 0;
    return devices;
}

static IOReturn request(IOUSBDeviceInterface182 **usb, const struct agc_place *place,
                        UInt8 direction, UInt8 what, UInt8 *value)
{
    IOUSBDevRequestTO r;
    IOReturn result;
    memset(&r, 0, sizeof r);
    r.bmRequestType = direction;
    r.bRequest = what;
    r.wValue = (UInt16)(AGC << 8 | place->channel);
    r.wIndex = (UInt16)(place->unit << 8 | place->interface);
    r.wLength = 1;
    r.pData = value;
    r.noDataTimeout = r.completionTimeout = 1000;
    result = (*usb)->DeviceRequestTO(usb, &r);
    if (result == kIOReturnSuccess && r.wLenDone != 1)
        result = (IOReturn)kIOReturnUnderrun;
    return result;
}

static IOUSBDeviceInterface182 **connect_to(io_service_t service, IOReturn *result)
{
    IOCFPlugInInterface **plugin = NULL;
    IOUSBDeviceInterface182 **usb = NULL;
    SInt32 score;
    *result = IOCreatePlugInInterfaceForService(service, kIOUSBDeviceUserClientTypeID,
                                                kIOCFPlugInInterfaceID, &plugin, &score);
    if (*result != kIOReturnSuccess || !plugin)
        return NULL;
    (*plugin)->QueryInterface(plugin, CFUUIDGetUUIDBytes(kIOUSBDeviceInterfaceID182),
                              (LPVOID *)&usb);
    IODestroyPlugInInterface(plugin);
    return usb;
}

/* Read the AGC and, unless `only_read`, switch it off. Returns 1 when `before` and `after` are
 * known, otherwise 0 with the reason in `problem`. */
static int handle(io_service_t service, int only_read, int *before, int *after, char problem[96])
{
    static const char *const reasons[] = {
        "", "it has no AGC switch", "it has several AGC switches", "its descriptor is damaged"};
    IOReturn result;
    IOUSBDeviceInterface182 **usb = connect_to(service, &result);
    IOUSBConfigurationDescriptorPtr config = NULL;
    struct agc_place place = {0, 0, 0};
    const char *step = "connecting";
    UInt8 value = 0xff;
    int done = 0;

    if (!usb) {
        snprintf(problem, 96, "connecting failed, 0x%08x", (unsigned)result);
        return 0;
    }
    result = (*usb)->GetConfigurationDescriptorPtr(usb, 0, &config);
    if (result == kIOReturnSuccess && config) {
        const uint8_t *bytes = (const uint8_t *)config;
        enum agc_result found = find_agc(bytes, (size_t)(bytes[2] | bytes[3] << 8), &place);
        if (found != AGC_FOUND) {
            snprintf(problem, 96, "%s", reasons[found]);
            (*usb)->Release(usb);
            return 0;
        }
        step = "reading the AGC";
        result = request(usb, &place, 0xa1, GET_CUR, &value);
        *before = *after = value;
        done = result == kIOReturnSuccess;
        if (done && value != 0 && !only_read) {
            step = "switching the AGC";
            value = 0;
            result = request(usb, &place, 0x21, SET_CUR, &value);
            if (result == kIOReturnSuccess) {
                step = "reading the AGC back";
                result = request(usb, &place, 0xa1, GET_CUR, &value);
            }
            *after = value;
            done = result == kIOReturnSuccess;
        }
    } else {
        step = "reading the descriptor";
    }
    if (!done)
        snprintf(problem, 96, "%s failed, 0x%08x", step, (unsigned)result);
    (*usb)->Release(usb);
    return done;
}

/* One look at all devices with this ID. Returns how many are fine: AGC off, or read if only_read. */
static int look(struct id id, struct device devices[MAX_DEVICES], int only_read)
{
    io_iterator_t list = find_devices(id);
    io_service_t service;
    int i, fine = 0;

    for (i = 0; i < MAX_DEVICES; i++)
        devices[i].present = 0;
    while (list && (service = IOIteratorNext(list))) {
        struct device *d = NULL;
        uint64_t connection = 0;
        int before = -1, after = -1, is_new = 0;
        char problem[96] = "";
        IORegistryEntryGetRegistryEntryID(service, &connection);
        for (i = 0; i < MAX_DEVICES && !d; i++)
            if (devices[i].connection == connection)
                d = &devices[i];
        for (i = 0; i < MAX_DEVICES && !d; i++)
            if (!devices[i].connection) {
                d = &devices[i];
                memset(d, 0, sizeof *d);
                d->connection = connection;
                is_new = 1;
            }
        if (d)
            d->present = 1;
        if (d && (is_new || time(NULL) >= d->next)) {
            int known = handle(service, only_read, &before, &after, problem);
            if (!known && strcmp(problem, d->problem))
                say("%04x:%04x %s", id.vendor, id.product, problem);
            else if (known && only_read)
                say("%04x:%04x AGC is %s", id.vendor, id.product, before ? "on" : "off");
            else if (known && (is_new || before || d->problem[0]))
                say("%04x:%04x AGC was %s, is %s", id.vendor, id.product, before ? "on" : "off",
                    after ? "on" : "off");
            strcpy(d->problem, problem);
            known = known && (only_read || after == 0);
            fine += known;
            d->next = time(NULL) + (known ? CHECK : LOOK);
        }
        IOObjectRelease(service);
    }
    if (list)
        IOObjectRelease(list);
    for (i = 0; i < MAX_DEVICES; i++)
        if (devices[i].connection && !devices[i].present) {
            say("%04x:%04x disconnected", id.vendor, id.product);
            devices[i].connection = 0;
        }
    return fine;
}

static int usage(FILE *out)
{
    fputs("usage: cm108-agc [--status | --once] [--id VENDOR:PRODUCT]...\n"
          "  (nothing)  switch the AGC off, now and whenever a sound chip is connected\n"
          "  --once     switch it off once and stop; exit code 0 if that worked\n"
          "  --status   only read it; exit code 0 if that worked\n"
          "  --id       USB ID to look for, in hexadecimal; replaces the built-in list\n"
          "             (0d8c:013c and 0d8c:0012)\n", out);
    return out == stdout ? 0 : 2;
}

int main(int count, char **arguments)
{
    static struct device devices[MAX_IDS][MAX_DEVICES];
    struct id ids[MAX_IDS] = {{0x0d8c, 0x013c}, {0x0d8c, 0x0012}};
    int i, number = 2, given = 0, once = 0, only_read = 0;

    for (i = 1; i < count; i++) {
        char rest;
        if (!strcmp(arguments[i], "--help"))
            return usage(stdout);
        else if (!strcmp(arguments[i], "--once"))
            once = 1;
        else if (!strcmp(arguments[i], "--status"))
            only_read = 1;
        else if (!strcmp(arguments[i], "--id") && i + 1 < count && given < MAX_IDS &&
                 sscanf(arguments[i + 1], "%4x:%4x%c", &ids[given].vendor, &ids[given].product,
                        &rest) == 2) {
            number = ++given;
            i++;
        } else
            return usage(stderr);
    }
    if (once && only_read)
        return usage(stderr);
    for (;;) {
        int fine = 0;
        for (i = 0; i < number; i++)
            fine += look(ids[i], devices[i], only_read);
        if (once || only_read) {
            int seen = 0, d;
            for (i = 0; i < number; i++)
                for (d = 0; d < MAX_DEVICES; d++)
                    seen += devices[i][d].connection != 0;
            if (!seen)
                say("no matching sound chip found");
            return seen && fine == seen ? 0 : 1;
        }
        sleep(LOOK);
    }
}
