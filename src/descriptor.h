#ifndef DESCRIPTOR_H
#define DESCRIPTOR_H

#include <stddef.h>
#include <stdint.h>

struct agc_place {
    uint8_t interface, unit, channel;
};

enum agc_result { AGC_FOUND, AGC_NONE, AGC_SEVERAL, AGC_DAMAGED };

/* Find the AGC switch between an input and the stream to the computer, in a complete USB
 * configuration descriptor of a USB Audio 1.0 device. */
enum agc_result find_agc(const uint8_t *config, size_t length, struct agc_place *place);

#endif
