#include "descriptor.h"

#include <string.h>

enum { INTERFACE = 4, CS_INTERFACE = 0x24 };                    /* descriptor types */
enum { OUTPUT = 3, MIXER = 4, SELECTOR = 5, FEATURE = 6 };      /* audio control subtypes */
enum { AGC_BIT = 0x40, USB_STREAMING = 0x0101 };

enum agc_result find_agc(const uint8_t *config, size_t length, struct agc_place *place)
{
    const uint8_t *units[256] = {0};
    uint8_t todo[256], seen[256] = {0};
    size_t at, waiting = 0, found = 0;
    int inside = 0;

    if (length < 9 || (size_t)(config[2] | config[3] << 8) != length)
        return AGC_DAMAGED;
    for (at = 0; at < length; at += config[at]) {
        const uint8_t *d = config + at;
        if (length - at < 2 || d[0] < 2 || d[0] > length - at)
            return AGC_DAMAGED;
        if (d[1] == INTERFACE && d[0] >= 9) {
            inside = d[5] == 1 && d[6] == 1;                    /* audio, control */
            if (inside)
                place->interface = d[2];
        } else if (d[1] == CS_INTERFACE && inside && d[0] >= 5 && d[2] != 1) {
            units[d[3]] = d;
            if (d[2] == OUTPUT && d[0] >= 9 && (d[4] | d[5] << 8) == USB_STREAMING) {
                if (!seen[d[3]])
                    todo[waiting++] = d[3];
                seen[d[3]] = 1;
            }
        }
    }
    /* Walk back from the stream to the computer towards the inputs. */
    while (waiting) {
        const uint8_t *d = units[todo[--waiting]], *sources = NULL;
        size_t count = 0, i;
        if (!d)
            continue;
        if (d[2] == OUTPUT && d[0] >= 9) {
            sources = d + 7;
            count = 1;
        } else if ((d[2] == MIXER || d[2] == SELECTOR) && d[0] >= 5 + d[4]) {
            sources = d + 5;
            count = d[4];
        } else if (d[2] == FEATURE && d[0] >= 7) {
            size_t size = d[5], maps = d[0] - 7;                /* one bitmap per channel */
            sources = d + 4;
            count = 1;
            if (!size || maps % size)
                return AGC_DAMAGED;
            for (i = 0; i < maps / size; i++)
                if (d[6 + i * size] & AGC_BIT) {
                    place->unit = d[3];
                    place->channel = (uint8_t)i;
                    found++;
                }
        }
        for (i = 0; i < count; i++)
            if (!seen[sources[i]]) {
                seen[sources[i]] = 1;
                todo[waiting++] = sources[i];
            }
    }
    return found == 1 ? AGC_FOUND : found ? AGC_SEVERAL : AGC_NONE;
}
