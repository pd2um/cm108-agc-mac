/* Runs on any system: make test */
#include "../src/descriptor.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Read from a C-Media 0d8c:013c in a DiY599 LiNK500. */
static const char real[] =
    "0902fd0004010080320904000000010100000a2401000164000201020c24020101010002030000000c2402020102"
    "00010100000009240306010300090009240307010100080007240508010a000a2406090f01010202000924060a02"
    "014300000924060d02010300000d24040f02010d0203000000000904010000010200000904010101010200000724"
    "01010101000e2402010202100280bb0044ac0009050109c800010000072501010101000904020000010200000904"
    "02010101020000072401070101000e2402010102100280bb0044ac00090582096400010000072501010000000904"
    "03000103000000092100010001223c0007058703040002";

static int failures;

static enum agc_result find(const uint8_t *bytes, size_t length, struct agc_place *place)
{
    /* An exact-size heap copy lets the address sanitizer see any read past the end. */
    uint8_t *copy = malloc(length ? length : 1);
    enum agc_result result;
    memcpy(copy, bytes, length);
    result = find_agc(copy, length, place);
    free(copy);
    return result;
}

static void check(int good, const char *what)
{
    if (!good) {
        printf("FAILED: %s\n", what);
        failures++;
    }
}

int main(void)
{
    uint8_t config[sizeof real / 2], changed[sizeof config];
    struct agc_place place = {9, 9, 9};
    size_t length = strlen(real) / 2, i;
    unsigned value, round;

    for (i = 0; i < length; i++) {
        sscanf(real + 2 * i, "%2x", &value);
        config[i] = (uint8_t)value;
    }
    check(length == 253, "fixture is complete");
    check(find(config, length, &place) == AGC_FOUND, "real device: found");
    check(place.interface == 0 && place.unit == 10 && place.channel == 0, "real device: place");

    for (i = 0; i + 8 < length; i++)
        if (config[i] == 9 && config[i + 1] == 0x24 && config[i + 2] == 6 && config[i + 3] == 10)
            break;
    memcpy(changed, config, length);
    changed[i + 6] = 0x03;
    check(find(changed, length, &place) == AGC_NONE, "no AGC bit");
    changed[i + 6] = 0x43;
    changed[i + 7] = 0x40;
    check(find(changed, length, &place) == AGC_SEVERAL, "two AGC bits");
    memcpy(changed, config, length);
    for (i = 0; i + 8 < length; i++)
        if (config[i] == 10 && config[i + 1] == 0x24 && config[i + 2] == 6)
            changed[i + 6] |= 0x40;
    check(find(changed, length, &place) == AGC_FOUND && place.unit == 10, "ignores the speaker");

    for (i = 0; i < length; i++) {
        memcpy(changed, config, length);
        check(find(changed, i, &place) == AGC_DAMAGED, "cut off, old length");
        if (i >= 9) {
            changed[2] = (uint8_t)i;
            changed[3] = 0;
            find(changed, i, &place);                           /* any answer, but no crash */
        }
    }
    srand(1);
    for (round = 0; round < 200000; round++) {
        memcpy(changed, config, length);
        for (i = 0; i < 1 + round % 4; i++)
            changed[9 + (size_t)rand() % (length - 9)] = (uint8_t)rand();
        find(changed, length, &place);
    }
    if (!failures)
        puts("all tests passed");
    return failures != 0;
}
