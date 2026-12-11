#include "global.h"

#if PORTABLE

extern const u8 gPayload_08E2F418[];
extern const u8 gPayload_08E31880[];
extern const u8 gPayload_08E33C30[];
extern const u8 gPayload_08E360A4[];
extern const u8 gPayload_08E38464[];
extern const u8 gPayload_08E3A7F0[];
extern const u8 gPayload_08E3CB98[];

extern const u8 gUnknown_08E6DBE4[];
extern const u8 gUnknown_08E74E1C[];
extern const u8 gUnknown_08E66DB4[];
extern const u8 gUnknown_08E62B0C[];
extern const u8 gPayload_08E3CB9C[];
extern const u8 gUnknown_08E44B9C[];
extern const u8 gUnknown_08E4CB9C[];
extern const u8 gUnknown_08E54B9C[];

const void *const gUnknown_080CEED8[] = {
    gPayload_08E2F418,
    gPayload_08E31880,
    gPayload_08E31880,
    gPayload_08E33C30,
    gPayload_08E33C30,
    gPayload_08E360A4,
    gPayload_08E360A4,
    gPayload_08E38464,
    gPayload_08E38464,
    gPayload_08E3A7F0,
    gPayload_08E3A7F0,
    gPayload_08E3CB98,
};

void *const gUnknown_080CEF08[] = {
    (void *)gUnknown_08E6DBE4,
    (void *)gUnknown_08E74E1C,
    (void *)gUnknown_08E66DB4,
    (void *)gUnknown_08E62B0C,
    NULL,
    (void *)gPayload_08E3CB9C,
    (void *)gUnknown_08E44B9C,
    (void *)gUnknown_08E4CB9C,
    (void *)gUnknown_08E54B9C,
};

const u16 gUnknown_080CEF2C[6][3] = {
    { 0x03EF, 0x0000, 0x2E }, // ANIM_TITLE_PRESS_START_JP
    { 0x03F1, 0x0000, 0x1E }, // ANIM_TITLE_PRESS_START_EN
    { 0x03F2, 0x0000, 0x22 }, // ANIM_TITLE_PRESS_START_DE
    { 0x03F3, 0x0000, 0x2E }, // ANIM_TITLE_PRESS_START_FR
    { 0x03F4, 0x0000, 0x1E }, // ANIM_TITLE_PRESS_START_ES
    { 0x03F5, 0x0000, 0x1E }, // ANIM_TITLE_PRESS_START_IT
};

const u16 gUnknown_080CEF50[4] = {
    0x0000,
    0x0146,
    0x01E9,
    0x028C,
};

const u32 gUnknown_08358528[] = { 0 };

#endif // PORTABLE
