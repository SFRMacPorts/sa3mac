#include <stdlib.h> // abs()
#include <string.h>

#include "global.h"
#include "core.h"
#include "trig.h"
#include "flags.h"

/* TODO: Rename this module to something background-related */
#include "bg_triangles.h"

#ifndef NON_MATCHING
#define MATCH_BREAK asm("")
#else
/* No asm block needed, better for optimization */
#define MATCH_BREAK
#endif

#define IncCursor(cur, offset) (int_vcount *)(((u8 *)(cur)) + (offset))

#if 0 // SA1
#elif 0 // SA2
const u16 gUnknown_080984F4[] = {
    // Zone 1
    0x0001,
    0x0001,
    0x2430,
    0x0000,

    // Zone 2
    0x0004,
    0x0024,
    0x0300,
    0x0080,

    // Zone 3
    0x0200,
    0x0098,
    0x2430,
    0x0000,

    // Zone 4
    0x0004,
    0x0024,
    0x0300,
    0x0080,

    // Zone 5
    0x0200,
    0x0098,
    0x2430,
    0x0000,

    // Zone 6
    0x0004,
    0x0024,
    0x0300,
    0x0080,

    // Zone 7
    0x0200,
    0x0098,
    0x2430,
    0x0000,

    // Zone Extra
    0x0004,
    0x0024,
    0x0300,
    0x0080,

    // Dummies?
    0x0200,
    0x0098,
};
#else // SA3
#endif

typedef struct {
    s16 x;
    s16 y;
} Unknown;

#ifndef NON_MATCHING
// TODO: Fake-match
void sa2__sub_8005C54(u32 bg_in, u32 arg1_in, u32 arg2_in, u32 arg3_in, u32 arg4_in, s32 arg5_in, u32 arg6_in, u32 arg7_in, u32 arg8_in)
{
    volatile u32 bg;
    volatile u32 arg2;
    volatile u32 arg4;
    volatile u32 arg6;
    volatile u32 arg8;
    volatile s32 dir;
    volatile s32 step;
    volatile s32 bg4;
    volatile s32 uArg5_sh;
    volatile s32 dir24;
    volatile s32 end40;
    register u32 r_a0 asm("r0") = bg_in;
    register u32 r_a1 asm("r1") = arg1_in;
    register u32 r_a2 asm("r2") = arg2_in;
    register u32 r_a3 asm("r3") = arg3_in;
    register u32 arg1 asm("ip");
    register u32 arg3 asm("sl");
    register s32 r_uArg5 asm("r5");
    register u32 arg7 asm("r6");
    register s32 arg5 asm("r2");
    register u16 *cursor asm("r4");
    register u16 val asm("r5");
    register s32 rem asm("r6");
    register s32 r_dx1 asm("r4");
    register s32 r_u5 asm("r7");
    register s32 r_dx2 asm("r8");
    register s32 r_prod1 asm("r0");
    register s32 r_cmp asm("r2");

    (void)arg4_in;
    (void)arg5_in;
    (void)arg6_in;
    (void)arg7_in;
    (void)arg8_in;
    asm("" : "=m"(step), "=m"(bg4), "=m"(uArg5_sh), "=m"(dir24), "=m"(end40));
    asm("ldr r4, [sp, #76]\n\t"
        "ldr r5, [sp, #80]\n\t"
        "mov r9, r5\n\t"
        "ldr r5, [sp, #84]\n\t"
        "ldr r6, [sp, #88]\n\t"
        "ldr r7, [sp, #92]\n\t"
        "mov r8, r7\n\t"
        "lsl r0, r0, #24\n\t"
        "lsr r0, r0, #24\n\t"
        "str r0, %0\n\t"
        "lsl r1, r1, #16\n\t"
        "lsr r1, r1, #16\n\t"
        "mov ip, r1\n\t"
        "lsl r2, r2, #16\n\t"
        "lsr r2, r2, #16\n\t"
        "str r2, %1\n\t"
        "lsl r3, r3, #24\n\t"
        "lsr r3, r3, #24\n\t"
        "mov sl, r3\n\t"
        "lsl r4, r4, #24\n\t"
        "lsr r4, r4, #24\n\t"
        "str r4, %2\n\t"
        "mov r0, r9\n\t"
        "lsl r0, r0, #16\n\t"
        "lsl r5, r5, #16\n\t"
        "lsr r5, r5, #16\n\t"
        "str r5, %3\n\t"
        "lsl r6, r6, #24\n\t"
        "lsr r6, r6, #24\n\t"
        "mov r1, r8\n\t"
        "lsl r1, r1, #16\n\t"
        "lsr r1, r1, #16\n\t"
        "str r1, %4\n\t"
        "mov r2, #1\n\t"
        "str r2, %5\n\t"
        "lsr r5, r0, #16\n\t"
        "asr r2, r0, #16"
        : "=m"(bg), "=m"(arg2), "=m"(arg4), "=m"(arg6), "=m"(arg8), "=m"(dir)
        : "r"(r_a0), "r"(r_a1), "r"(r_a2), "r"(r_a3)
        : "r4", "r5", "r6", "r7", "r8", "r9", "r10", "r12");
    asm("" : "=r"(arg1), "=r"(arg3), "=r"(r_uArg5), "=r"(arg7), "=r"(arg5));
    if (arg5 != 0) {
        register s32 c256 asm("r0") = 256;
        if (arg5 != c256)
            goto body;
    }
    gFlags &= ~FLAGS_EXECUTE_HBLANK_COPY;
    return;
body:

    asm("ldr r3, %3\n\t"
        "mov r4, ip\n\t"
        "sub r0, r3, r4\n\t"
        "lsl r0, r0, #16\n\t"
        "lsr r1, r0, #16\n\t"
        "ldr r7, %4\n\t"
        "sub r0, r7, r3\n\t"
        "lsl r0, r0, #16\n\t"
        "lsr r3, r0, #16\n\t"
        "cmp r2, #0\n\t"
        "bge 1f\n\t"
        "mov r0, #255\n\t"
        "str r0, %5\n\t"
        "neg r0, r2\n\t"
        "lsl r0, r0, #16\n\t"
        "lsr r5, r0, #16\n\t"
        "ldr r2, %3\n\t"
        "add r0, r2, r1\n\t"
        "lsl r0, r0, #16\n\t"
        "lsr r0, r0, #16\n\t"
        "str r0, %4\n\t"
        "sub r0, r2, r3\n\t"
        "lsl r0, r0, #16\n\t"
        "lsr r0, r0, #16\n\t"
        "mov ip, r0\n\t"
        "eor r1, r3\n\t"
        "lsl r1, r1, #16\n\t"
        "lsr r0, r1, #16\n\t"
        "eor r3, r0\n\t"
        "lsl r0, r3, #16\n\t"
        "eor r0, r1\n\t"
        "lsr r1, r0, #16\n"
        "1:\n\t"
        "lsl r0, r1, #16\n\t"
        "asr r4, r0, #16\n\t"
        "lsl r1, r5, #16\n\t"
        "asr r7, r1, #16\n\t"
        "add r0, r4, #0\n\t"
        "mul r0, r7\n\t"
        "asr r0, r0, #8\n\t"
        "mov r5, sl\n\t"
        "sub r2, r6, r5\n\t"
        "str r1, %0\n\t"
        "lsl r3, r3, #16\n\t"
        "mov r8, r3"
        : "=m"(uArg5_sh), "=r"(r_dx1), "=r"(r_u5)
        : "m"(arg6), "m"(arg2), "m"(dir), "r"(arg1), "r"(arg3), "r"(r_uArg5), "r"(arg5)
        : "r0", "r1", "r2", "r3", "r5", "r8", "r12");
    asm("" : "=r"(r_dx2), "=r"(r_prod1), "=r"(r_cmp));
    asm("ldr r1, %3\n\t"
        "sub r1, r1, r6\n\t"
        "str r1, %0\n\t"
        "ldr r3, %4\n\t"
        "lsl r3, r3, #2\n\t"
        "str r3, %1\n\t"
        "ldr r5, %5\n\t"
        "lsl r5, r5, #24\n\t"
        "str r5, %2"
        : "=m"(end40), "=m"(bg4), "=m"(dir24)
        : "m"(arg4), "m"(bg), "m"(dir), "r"(arg7), "r"(r_prod1), "r"(r_cmp)
        : "r1", "r3", "r5");

    {
        register s32 r_dy8 asm("r6");
        s32 r_u5_b;
        register s32 r_divRes asm("r2");

        asm volatile("cmp %0, %1\n\t"
                     "bge 1f\n\t"
                     "mov r3, sl\n\t"
                     "lsl r0, r7, #8\n\t"
                     "mul r0, r4\n\t"
                     "lsl r0, r0, #8\n\t"
                     "asr r0, r0, #24\n\t"
                     "sub r0, r6, r0\n\t"
                     "lsl r0, r0, #24\n\t"
                     "lsr r0, r0, #24\n\t"
                     "mov sl, r0\n\t"
                     "lsl r1, r3, #2\n\t"
                     "ldr r7, =gBgOffsetsHBlankPrimary\n\t"
                     "ldr r0, [r7, #0]\n\t"
                     "add r4, r0, r1\n\t"
                     "mov r0, ip\n\t"
                     "sub r5, r0, r3\n\t"
                     "ldr r1, =0x000001FF\n\t"
                     "add r0, r1, #0\n\t"
                     "and r5, r0\n\t"
                     "cmp r3, sl\n\t"
                     "bcs 1f\n"
                     "0:\n\t"
                     "mov r2, sp\n\t"
                     "ldrh r2, [r2, #16]\n\t"
                     "strh r2, [r4, #0]\n\t"
                     "add r4, #2\n\t"
                     "add r0, r5, #0\n\t"
                     "sub r1, r0, #1\n\t"
                     "lsl r1, r1, #16\n\t"
                     "lsr r5, r1, #16\n\t"
                     "strh r0, [r4, #0]\n\t"
                     "add r4, #2\n\t"
                     "add r0, r3, #1\n\t"
                     "lsl r0, r0, #24\n\t"
                     "lsr r3, r0, #24\n\t"
                     "cmp r3, sl\n\t"
                     "bcc 0b\n"
                     "1:\n\t"
                     "mov r3, r8\n\t"
                     "asr r2, r3, #16\n\t"
                     "ldr r4, [sp, #32]\n\t"
                     "asr r1, r4, #16\n\t"
                     "add r0, r2, #0\n\t"
                     "mul r0, r1\n\t"
                     "asr r0, r0, #8\n\t"
                     "mov r5, sl\n\t"
                     "sub r5, r6, r5\n\t"
                     "mov r8, r5\n\t"
                     "mov r7, sl\n\t"
                     "lsl r7, r7, #2\n\t"
                     "mov r9, r7\n\t"
                     "ldr r3, [sp, #40]\n\t"
                     "cmp r0, r3\n\t"
                     "bge 2f\n\t"
                     "ldr r7, [sp, #8]\n\t"
                     "lsl r0, r1, #8\n\t"
                     "mul r0, r2\n\t"
                     "lsl r0, r0, #8\n\t"
                     "asr r0, r0, #24\n\t"
                     "add r0, r6, r0\n\t"
                     "lsl r0, r0, #24\n\t"
                     "lsr r0, r0, #24\n\t"
                     "str r0, [sp, #8]\n\t"
                     "add r3, r0, #0\n\t"
                     "lsl r1, r0, #2\n\t"
                     "ldr r4, =gBgOffsetsHBlankPrimary\n\t"
                     "ldr r0, [r4, #0]\n\t"
                     "add r4, r0, r1\n\t"
                     "ldr r0, [sp, #4]\n\t"
                     "sub r5, r0, r3\n\t"
                     "ldr r1, =0x000001FF\n\t"
                     "add r0, r1, #0\n\t"
                     "and r5, r0\n\t"
                     "cmp r3, r7\n\t"
                     "bcs 2f\n"
                     "3:\n\t"
                     "mov r2, sp\n\t"
                     "ldrh r2, [r2, #16]\n\t"
                     "strh r2, [r4, #0]\n\t"
                     "add r4, #2\n\t"
                     "add r0, r5, #0\n\t"
                     "sub r1, r0, #1\n\t"
                     "lsl r1, r1, #16\n\t"
                     "lsr r5, r1, #16\n\t"
                     "strh r0, [r4, #0]\n\t"
                     "add r4, #2\n\t"
                     "add r0, r3, #1\n\t"
                     "lsl r0, r0, #24\n\t"
                     "lsr r3, r0, #24\n\t"
                     "cmp r3, r7\n\t"
                     "bcc 3b\n"
                     "2:\n\t"
                     "ldr r3, =gFlags\n\t"
                     "ldr r0, [r3, #0]\n\t"
                     "mov r1, #4\n\t"
                     "orr r0, r1\n\t"
                     "str r0, [r3, #0]\n\t"
                     "ldr r4, [sp, #28]\n\t"
                     "ldr r5, =0x04000010\n\t"
                     "add r0, r4, r5\n\t"
                     "ldr r7, =gHBlankCopyTarget\n\t"
                     "str r0, [r7, #0]\n\t"
                     "ldr r0, =gHBlankCopySize\n\t"
                     "strb r1, [r0, #0]\n\t"
                     "ldr r1, =gBgOffsetsHBlankPrimary\n\t"
                     "ldr r0, [r1, #0]\n\t"
                     "mov r2, r9\n\t"
                     "add r4, r0, r2\n\t"
                     "mov r3, r8\n\t"
                     "lsl r6, r3, #8"
                     :
                     : "r"(r_prod1), "r"(r_cmp), "r"(r_dx1), "r"(r_u5), "r"(r_dx2)
                     : "r3", "r4", "r5", "r6", "r7", "r8", "r9", "r10", "r12", "memory");
        {
            register s32 r_dy asm("r3");
            asm("" : "=r"(cursor), "=r"(r_dy8), "=r"(r_dy));
            asm volatile("lsl r0, r3, #16\n\t"
                         "ldr r5, [sp, #32]\n\t"
                         "asr r1, r5, #16\n\t"
                         "bl __divsi3\n\t"
                         "asr r2, r0, #8"
                         : "=r"(r_divRes)
                         : "r"(r_dy)
                         : "r0", "r1", "r3", "r5", "r12");
        }

        {
            register s32 r_xBase asm("r0");
            asm volatile("ldr r7, [sp, #36]\n\t"
                         "asr r1, r7, #24\n\t"
                         "mov r0, #1\n\t"
                         "neg r0, r0\n\t"
                         "cmp r1, r0\n\t"
                         "beq 4f\n\t"
                         "ldr r1, [sp, #12]\n\t"
                         "sub r0, r1, r2\n\t"
                         "b 5f\n\t"
                         ".align 2, 0\n\t"
                         ".ltorg\n"
                         "4:\n\t"
                         "ldr r1, [sp, #12]\n\t"
                         "add r0, r1, r2\n"
                         "5:\n\t"
                         "mov r3, sl\n\t"
                         "sub r5, r0, r3\n\t"
                         "ldr r7, =0x000001FF\n\t"
                         "add r0, r7, #0\n\t"
                         "and r5, r0"
                         : "=r"(val), "=r"(r_xBase)
                         : "r"(r_divRes), "r"(arg3)
                         : "r1", "r3", "r7");
            r_u5_b = (s16)(uArg5_sh >> 16);
            {
                register s32 r_rem_s asm("r1");
                asm volatile("add r0, r2, #0\n\t"
                             "mul r0, r7\n\t"
                             "sub r0, r6, r0\n\t"
                             "lsl r0, r0, #16\n\t"
                             "lsr r6, r0, #16\n\t"
                             "asr r1, r0, #16\n\t"
                             "cmp r1, #0\n\t"
                             "beq 6f\n\t"
                             "ldr r2, [sp, #36]\n\t"
                             "asr r0, r2, #24\n\t"
                             "sub r0, r5, r0\n\t"
                             "lsl r0, r0, #16\n\t"
                             "lsr r5, r0, #16\n\t"
                             "sub r0, r7, r1\n\t"
                             "lsl r0, r0, #16\n\t"
                             "lsr r6, r0, #16\n"
                             "6:"
                             : "=r"(val), "=r"(rem), "=r"(r_rem_s)
                             : "0"(val), "1"(r_dy8), "r"(r_divRes), "r"(r_u5_b)
                             : "r0", "r2");
            }
        }

        asm volatile("mov r3, #128\n\t"
                     "lsl r3, r3, #1\n\t"
                     "mov r8, r3\n\t"
                     "cmp r7, r8\n\t"
                     "ble 9f\n\t"
                     "mov r3, sl\n\t"
                     "ldr r0, [sp, #8]\n\t"
                     "cmp r3, r0\n\t"
                     "bcc 13f\n\t"
                     "b 15f\n"
                     "13:\n\t"
                     "ldr r1, [sp, #32]\n\t"
                     "mov sl, r1\n\t"
                     "mov r9, r7\n\t"
                     "ldr r2, =0x000001FF\n\t"
                     "mov ip, r2\n"
                     "6:\n\t"
                     "mov r7, sp\n\t"
                     "ldrh r7, [r7, #16]\n\t"
                     "strh r7, [r4, #0]\n\t"
                     "add r4, #2\n\t"
                     "strh r5, [r4, #0]\n\t"
                     "add r4, #2\n\t"
                     "sub r0, r5, #1\n\t"
                     "lsl r0, r0, #16\n\t"
                     "lsr r5, r0, #16\n\t"
                     "lsl r0, r6, #16\n\t"
                     "asr r0, r0, #16\n\t"
                     "mov r1, #128\n\t"
                     "lsl r1, r1, #1\n\t"
                     "add r0, r0, r1\n\t"
                     "lsl r0, r0, #16\n\t"
                     "lsr r6, r0, #16\n\t"
                     "lsl r2, r6, #16\n\t"
                     "asr r0, r2, #16\n\t"
                     "mov r7, sl\n\t"
                     "add r3, #1\n\t"
                     "mov r8, r3\n\t"
                     "cmp r0, r9\n\t"
                     "ble 7f\n\t"
                     "ldr r0, [sp, #36]\n\t"
                     "asr r3, r0, #24\n"
                     "8:\n\t"
                     "add r0, r5, r3\n\t"
                     "lsl r0, r0, #16\n\t"
                     "lsr r5, r0, #16\n\t"
                     "asr r0, r2, #16\n\t"
                     "asr r1, r7, #16\n\t"
                     "sub r0, r0, r1\n\t"
                     "lsl r0, r0, #16\n\t"
                     "lsr r6, r0, #16\n\t"
                     "lsl r2, r6, #16\n\t"
                     "asr r0, r2, #16\n\t"
                     "cmp r0, r1\n\t"
                     "bgt 8b\n"
                     "7:\n\t"
                     "mov r1, ip\n\t"
                     "and r5, r1\n\t"
                     "mov r2, r8\n\t"
                     "lsl r0, r2, #24\n\t"
                     "lsr r3, r0, #24\n\t"
                     "ldr r7, [sp, #8]\n\t"
                     "cmp r3, r7\n\t"
                     "bcc 6b\n\t"
                     "b 15f\n\t"
                     ".align 2, 0\n\t"
                     ".ltorg\n"
                     "9:\n\t"
                     "mov r0, #128\n\t"
                     "lsl r0, r0, #9\n\t"
                     "add r1, r7, #0\n\t"
                     "bl __udivsi3\n\t"
                     "lsr r0, r0, #8\n\t"
                     "mov r1, #255\n\t"
                     "and r0, r1\n\t"
                     "add r1, r0, #0\n\t"
                     "mul r1, r7\n\t"
                     "mov r2, r8\n\t"
                     "sub r1, r2, r1\n\t"
                     "lsl r1, r1, #16\n\t"
                     "lsr r2, r1, #16\n\t"
                     "sub r0, #1\n\t"
                     "lsl r0, r0, #16\n\t"
                     "lsr r0, r0, #16\n\t"
                     "mov r9, r0\n\t"
                     "ldr r3, [sp, #36]\n\t"
                     "asr r1, r3, #24\n\t"
                     "mov r0, #1\n\t"
                     "neg r0, r0\n\t"
                     "cmp r1, r0\n\t"
                     "bne 14f\n\t"
                     "mov r1, r9\n\t"
                     "lsl r0, r1, #16\n\t"
                     "mov r3, #128\n\t"
                     "lsl r3, r3, #10\n\t"
                     "add r0, r0, r3\n\t"
                     "neg r0, r0\n\t"
                     "lsr r0, r0, #16\n\t"
                     "mov r9, r0\n"
                     "14:\n\t"
                     "mov r3, sl\n\t"
                     "ldr r0, [sp, #8]\n\t"
                     "cmp r3, r0\n\t"
                     "bcs 15f\n\t"
                     "lsl r0, r2, #16\n\t"
                     "asr r0, r0, #16\n\t"
                     "str r0, [sp, #24]\n\t"
                     "ldr r1, [sp, #32]\n\t"
                     "mov ip, r1\n\t"
                     "mov sl, r7\n"
                     "10:\n\t"
                     "mov r2, sp\n\t"
                     "ldrh r2, [r2, #16]\n\t"
                     "strh r2, [r4, #0]\n\t"
                     "add r4, #2\n\t"
                     "strh r5, [r4, #0]\n\t"
                     "add r4, #2\n\t"
                     "mov r7, r9\n\t"
                     "add r0, r5, r7\n\t"
                     "lsl r0, r0, #16\n\t"
                     "lsr r5, r0, #16\n\t"
                     "lsl r0, r6, #16\n\t"
                     "asr r0, r0, #16\n\t"
                     "ldr r1, [sp, #24]\n\t"
                     "add r0, r0, r1\n\t"
                     "lsl r0, r0, #16\n\t"
                     "lsr r6, r0, #16\n\t"
                     "lsl r2, r6, #16\n\t"
                     "asr r0, r2, #16\n\t"
                     "mov r7, ip\n\t"
                     "add r3, #1\n\t"
                     "mov r8, r3\n\t"
                     "cmp r0, sl\n\t"
                     "ble 11f\n\t"
                     "ldr r0, [sp, #36]\n\t"
                     "asr r3, r0, #24\n"
                     "12:\n\t"
                     "add r0, r5, r3\n\t"
                     "lsl r0, r0, #16\n\t"
                     "lsr r5, r0, #16\n\t"
                     "asr r0, r2, #16\n\t"
                     "asr r1, r7, #16\n\t"
                     "sub r0, r0, r1\n\t"
                     "lsl r0, r0, #16\n\t"
                     "lsr r6, r0, #16\n\t"
                     "lsl r2, r6, #16\n\t"
                     "asr r0, r2, #16\n\t"
                     "cmp r0, r1\n\t"
                     "bgt 12b\n"
                     "11:\n\t"
                     "ldr r1, =0x000001FF\n\t"
                     "and r5, r1\n\t"
                     "mov r2, r8\n\t"
                     "lsl r0, r2, #24\n\t"
                     "lsr r3, r0, #24\n\t"
                     "ldr r7, [sp, #8]\n\t"
                     "cmp r3, r7\n\t"
                     "bcc 10b\n"
                     "15:"
                     :
                     : "r"(cursor), "r"(val), "r"(rem), "r"(r_u5_b)
                     : "r0", "r1", "r2", "r3", "r7", "r8", "r9", "r10", "r12");
    }
}
asm(".ltorg");
#else
void sa2__sub_8005C54(u8 bg, u16 arg1, u16 arg2, u8 arg3, u8 arg4, s16 arg5, u16 arg6, u8 arg7, u16 arg8)
{
    s8 dir = 1;
    s16 uArg5 = arg5;
    s16 dx1, dx2;
    u16 *cursor;
    u16 val;
    s16 rem;

    if (arg5 == 0 || arg5 == 0x100) {
        gFlags &= ~FLAGS_EXECUTE_HBLANK_COPY;
        return;
    }

    dx1 = arg6 - arg1;
    dx2 = arg2 - arg6;

    if (arg5 < 0) {
        dir = -1;
        uArg5 = -arg5;
        arg2 = arg6 + dx1;
        arg1 = arg6 - dx2;
        dx1 ^= dx2;
        dx2 ^= dx1;
        dx1 ^= dx2;
    }

    {
        s32 prod1 = ((s16)dx1 * (s16)uArg5) >> 8;
        if (prod1 < (arg7 - arg3)) {
            u8 endY = (s16)arg7 - (((((s16)uArg5 << 8) * (s16)dx1) << 8) >> 24);
            cursor = &((u16 *)gBgOffsetsHBlankPrimary)[arg3 * 2];
            val = (arg1 - arg3) & 0x1FF;
            for (; arg3 < endY; arg3++) {
                *cursor++ = arg8;
                *cursor++ = val--;
            }
        }
    }

    if (((s16)dx2 * (s16)uArg5) >> 8 < (arg4 - arg7)) {
        u8 y = (s16)arg7 + (((((s16)uArg5 << 8) * (s16)dx2) << 8) >> 24);
        u8 end = arg4;
        arg4 = y;
        cursor = &((u16 *)gBgOffsetsHBlankPrimary)[y * 2];
        val = (arg2 - y) & 0x1FF;
        for (; y < end; y++) {
            *cursor++ = arg8;
            *cursor++ = val--;
        }
    }

    gFlags |= FLAGS_EXECUTE_HBLANK_COPY;
    gHBlankCopyTarget = (void *)((u8 *)&REG_BG0HOFS + (bg << 2));
    gHBlankCopySize = 4;

    {
        s32 dy = arg7 - arg3;
        s32 dy8;
        s32 divRes;
        s32 xBase;
        u8 y;

        cursor = &((u16 *)gBgOffsetsHBlankPrimary)[arg3 * 2];
        dy8 = dy << 8;
        divRes = ((dy << 16) / (s16)uArg5) >> 8;

        if (dir != -1) {
            xBase = arg6 - divRes;
        } else {
            xBase = arg6 + divRes;
        }

        val = (xBase - arg3) & 0x1FF;
        rem = dy8 - (s16)uArg5 * divRes;
        if ((s16)rem != 0) {
            val -= dir;
            rem = (s16)uArg5 - (s16)rem;
        }

        if ((s16)uArg5 > 256) {
            for (y = arg3; y < arg4; y++) {
                *cursor++ = arg8;
                *cursor++ = val;
                val--;
                rem += 256;
                while ((s16)rem > (s16)uArg5) {
                    val += dir;
                    rem -= (s16)uArg5;
                }
                val &= 0x1FF;
            }
        } else {
            s16 step;
            u32 d = ((u32)0x10000 / (u32)(s16)uArg5) >> 8;
            u16 d16;
            d &= 0xFF;
            step = 256 - d * (s16)uArg5;
            d16 = d - 1;
            if (dir == -1) {
                d16 = -(((s32)d16 << 16) + 0x20000) >> 16;
            }
            for (y = arg3; y < arg4; y++) {
                *cursor++ = arg8;
                *cursor++ = val;
                val += d16;
                rem += step;
                while ((s16)rem > (s16)uArg5) {
                    val += dir;
                    rem -= (s16)uArg5;
                }
                val &= 0x1FF;
            }
        }
    }
}
#endif

#if PORTABLE
static inline void WriteWinScanline(int_vcount *baseCursor, s32 y, s16 left, s16 right)
{
    if (y >= 0 && y < (s32)DISPLAY_HEIGHT) {
        int_vcount *row = IncCursor(baseCursor, y * gHBlankCopySize);
        row[0] = (int_vcount)CLAMP(right, 0, (s32)DISPLAY_WIDTH);
        row[1] = (int_vcount)CLAMP(left, 0, (s32)DISPLAY_WIDTH);
    }
}

void sa2__sub_8005FB4(u8 bg, s16 param1, s16 param2, s16 param3, s16 param4)
{
    int_vcount *baseCursor;
    s32 r1, r2, r4, r5, r7, r8;
    s32 y = param2;

    gFlags |= FLAGS_EXECUTE_HBLANK_COPY;

    if (bg >= 2) {
        gHBlankCopySize = sizeof(winreg_t) * 2;
        baseCursor = (bg & 1) ? &((int_vcount *)gBgOffsetsHBlankPrimary)[2] : &((int_vcount *)gBgOffsetsHBlankPrimary)[0];
        gHBlankCopyTarget = (void *)&REG_WIN0H;
    } else {
        gHBlankCopySize = sizeof(winreg_t);
        baseCursor = &((int_vcount *)gBgOffsetsHBlankPrimary)[0];
        gHBlankCopyTarget = (bg & 1) ? (void *)&REG_WIN1H : (void *)&REG_WIN0H;
    }

    r1 = (param3 - param1);
    r4 = (param4 - param2);
    r5 = (param4 - param2);

    r2 = r1;
    r8 = ABS(r2) * 2;
    r7 = ABS(r4) * 2;

    if (ABS(r2) > ABS(r4)) {
        r4 = -r2;

        if (r2 > 0) {
            s16 startX = param1;
            for (r2 = 0; r2 < ABS(r1); r2++) {
                param1++;
                r4 += r7;

                if (r4 >= 0) {
                    r4 -= r8;
                    WriteWinScanline(baseCursor, y, startX, param1);
                    y++;
                    startX = param1;
                }
            }
            WriteWinScanline(baseCursor, y, startX, param1);
        } else {
            s16 endX = param1;
            for (r2 = 0; r2 < ABS(r1); r2++) {
                param1--;
                r4 += r7;

                if (r4 >= 0) {
                    r4 -= r8;
                    WriteWinScanline(baseCursor, y, param1, endX);
                    y++;
                    endX = param1;
                }
            }
            WriteWinScanline(baseCursor, y, param1, endX);
        }
    } else {
        r4 = -r4;
        if (r2 > 0) {
            for (r2 = 0; r2 < ABS(r5); r2++) {
                WriteWinScanline(baseCursor, y, param1, param1 + 1);
                y++;
                r4 += r8;
                if (r4 >= 0) {
                    param1++;
                    r4 -= r7;
                }
            }
        } else {
            for (r2 = 0; r2 < ABS(r5); r2++) {
                WriteWinScanline(baseCursor, y, param1, param1 + 1);
                y++;
                r4 += r8;
                if (r4 >= 0) {
                    param1--;
                    r4 -= r7;
                }
            }
        }
    }
}

void SA2_LABEL(sub_8006228)(u8 bg, s16 param1, s16 param2, s16 param3, s16 param4, s16 param5)
{
    int_vcount *baseCursor;
    s32 r1, r2, r4, r5, r7, r8;
    s32 y = param2;

    gFlags |= FLAGS_EXECUTE_HBLANK_COPY;

    if (bg >= 2) {
        gHBlankCopySize = sizeof(winreg_t) * 2;
        baseCursor = (bg & 1) ? &((int_vcount *)gBgOffsetsHBlankPrimary)[2] : &((int_vcount *)gBgOffsetsHBlankPrimary)[0];
        gHBlankCopyTarget = (void *)&REG_WIN0H;
    } else {
        gHBlankCopySize = sizeof(winreg_t);
        baseCursor = &((int_vcount *)gBgOffsetsHBlankPrimary)[0];
        gHBlankCopyTarget = (bg & 1) ? (void *)&REG_WIN1H : (void *)&REG_WIN0H;
    }

    r1 = (param3 - param1);
    r4 = (param4 - param2);
    r5 = (param4 - param2);

    r2 = r1;
    r8 = ABS(r2) * 2;
    r7 = ABS(r4) * 2;

    if (ABS(r2) > ABS(r4)) {
        r4 = -r2;

        if (r2 > 0) {
            for (r2 = 0; r2 < ABS(r1); r2++) {
                param1++;
                r4 += r7;

                if (r4 >= 0) {
                    r4 -= r8;
                    WriteWinScanline(baseCursor, y, param5, param1);
                    y++;
                }
            }
            WriteWinScanline(baseCursor, y, param5, param1);
        } else {
            s16 endX = param1;
            for (r2 = 0; r2 < ABS(r1); r2++) {
                param1--;
                r4 += r7;

                if (r4 >= 0) {
                    r4 -= r8;
                    WriteWinScanline(baseCursor, y, param5, endX);
                    y++;
                    endX = param1;
                }
            }
            WriteWinScanline(baseCursor, y, param5, endX);
        }
    } else {
        r4 = -r4;
        if (r2 > 0) {
            for (r2 = 0; r2 < ABS(r5); r2++) {
                WriteWinScanline(baseCursor, y, param5, param1 + 1);
                y++;
                r4 += r8;
                if (r4 >= 0) {
                    param1++;
                    r4 -= r7;
                }
            }
        } else {
            for (r2 = 0; r2 < ABS(r5); r2++) {
                WriteWinScanline(baseCursor, y, param5, param1 + 1);
                y++;
                r4 += r8;
                if (r4 >= 0) {
                    param1--;
                    r4 -= r7;
                }
            }
        }
    }
}

void SA2_LABEL(sub_80064A8)(u8 bg, s16 param1, s16 param2, s16 param3, s16 param4, s16 param5)
{
    int_vcount *baseCursor;
    s32 r1, r2, r4, r5, r7, r8;
    s32 y = param2;

    gFlags |= FLAGS_EXECUTE_HBLANK_COPY;

    if (bg >= 2) {
        gHBlankCopySize = sizeof(winreg_t) * 2;
        baseCursor = (bg & 1) ? &((int_vcount *)gBgOffsetsHBlankPrimary)[2] : &((int_vcount *)gBgOffsetsHBlankPrimary)[0];
        gHBlankCopyTarget = (void *)&REG_WIN0H;
    } else {
        gHBlankCopySize = sizeof(winreg_t);
        baseCursor = &((int_vcount *)gBgOffsetsHBlankPrimary)[0];
        gHBlankCopyTarget = (bg & 1) ? (void *)&REG_WIN1H : (void *)&REG_WIN0H;
    }

    r1 = (param3 - param1);
    r4 = (param4 - param2);
    r5 = (param4 - param2);

    r2 = r1;
    r8 = ABS(r2) * 2;
    r7 = ABS(r4) * 2;

    if (ABS(r2) > ABS(r4)) {
        r4 = -r2;

        if (r2 > 0) {
            s16 startX = param1;
            for (r2 = 0; r2 < ABS(r1); r2++) {
                param1++;
                r4 += r7;

                if (r4 >= 0) {
                    r4 -= r8;
                    WriteWinScanline(baseCursor, y, startX, param5);
                    y++;
                    startX = param1;
                }
            }
            WriteWinScanline(baseCursor, y, startX, param5);
        } else {
            for (r2 = 0; r2 < ABS(r1); r2++) {
                param1--;
                r4 += r7;

                if (r4 >= 0) {
                    r4 -= r8;
                    WriteWinScanline(baseCursor, y, param1, param5);
                    y++;
                }
            }
            WriteWinScanline(baseCursor, y, param1, param5);
        }
    } else {
        r4 = -r4;
        if (r2 > 0) {
            for (r2 = 0; r2 < ABS(r5); r2++) {
                WriteWinScanline(baseCursor, y, param1, param5);
                y++;
                r4 += r8;
                if (r4 >= 0) {
                    param1++;
                    r4 -= r7;
                }
            }
        } else {
            for (r2 = 0; r2 < ABS(r5); r2++) {
                WriteWinScanline(baseCursor, y, param1, param5);
                y++;
                r4 += r8;
                if (r4 >= 0) {
                    param1--;
                    r4 -= r7;
                }
            }
        }
    }
}
#else
void sa2__sub_8005FB4(u8 bg, u8 param1, u8 param2, u8 param3, u8 param4)
{
    int_vcount *cursor;
    s16 r1, r2, r4, r5, r7, r8;

    gFlags |= FLAGS_EXECUTE_HBLANK_COPY;

    if (bg >= 2) {
        gHBlankCopySize = sizeof(REG_WIN0H) * 2;

        if (bg & 1) {
            cursor = (int_vcount *)gBgOffsetsHBlankPrimary + sizeof(REG_WIN0H);
            gHBlankCopyTarget = (void *)&REG_WIN0H;
        } else {
            cursor = (int_vcount *)gBgOffsetsHBlankPrimary;
            gHBlankCopyTarget = (void *)&REG_WIN0H;
        }
    } else {
        volatile winreg_t *reg;
        gHBlankCopySize = sizeof(REG_WIN0H);
        cursor = (int_vcount *)gBgOffsetsHBlankPrimary;

        // Required for match
        reg = &REG_WIN1H;
        if (bg & 1) {
            gHBlankCopyTarget = (void *)reg;
        } else {
            gHBlankCopyTarget = (void *)&REG_WIN0H;
        }
    }

    r1 = (param3 - param1);
    r4 = (param4 - param2);
    r5 = (param4 - param2);

    r2 = r1;
    r8 = ABS(r2) * 2;
    r7 = ABS(r4) * 2;

    cursor = IncCursor(cursor, param2 * gHBlankCopySize);

    if (ABS(r2) > ABS(r4)) {
        r4 = -r2;

        if (r2 > 0) {
            cursor[1] = param1;

            for (r2 = 0; r2 < ABS(r1); r2++) {
                param1++;
                r4 += r7;

                if (r4 >= 0) {
                    r4 -= r8;
                    cursor[0] = param1;
                    cursor = IncCursor(cursor, gHBlankCopySize);
                    cursor[1] = param1;
                }
            }
            cursor[0] = param1;
        } else {
            cursor[0] = param1;
            cursor++;

            for (r2 = 0; r2 < ABS(r1); r2++) {
                param1--;
                r4 += r7;

                if (r4 >= 0) {
                    r4 -= r8;
                    *cursor = param1;
                    cursor = ({
                        uintptr_t r0 = (gHBlankCopySize);
                        r0 += (uintptr_t)cursor;
                        (void *)(r0 - 1);
                    });
                    *cursor = param1;
#ifndef NON_MATCHING
                    asm("" : "=r"(cursor));
#endif
                    cursor++;
                }
            }
            *cursor = param1;
        }
    } else {
        r4 = -r4;
        if (r2 > 0) {
            for (r2 = 0; r2 < ABS(r5); r2++) {
                *cursor = param1 + 1;
                cursor++;
                *cursor = param1;
                cursor = ({
                    uintptr_t r0 = (gHBlankCopySize);
                    r0 += (uintptr_t)cursor;
                    (void *)(r0 - 1);
                });

                r4 += r8;

                if (r4 >= 0) {
                    param1++;
                    r4 -= r7;
                }
            }
        } else {
            for (r2 = 0; r2 < ABS(r5); r2++) {
                *cursor = param1 + 1;
                cursor++;
                *cursor = param1;

                cursor = ({
                    uintptr_t r0 = (gHBlankCopySize);
                    r0 += (uintptr_t)cursor;
                    (void *)(r0 - 1);
                });

                r4 += r8;

                if (r4 >= 0) {
                    param1--;
                    r4 -= r7;
                }
            }
        }
    }
}

void SA2_LABEL(sub_8006228)(u8 bg, u8 param1, u8 param2, u8 param3, u8 param4, u8 param5)
{
    int_vcount *cursor;
    s16 r1, r2, r4, r5, r7, r8;

    gFlags |= FLAGS_EXECUTE_HBLANK_COPY;

    if (bg >= 2) {
        gHBlankCopySize = sizeof(REG_WIN0H) * 2;

        if (bg & 1) {
            cursor = (int_vcount *)gBgOffsetsHBlankPrimary + sizeof(REG_WIN0H);
            gHBlankCopyTarget = (void *)&REG_WIN0H;
        } else {
            cursor = (int_vcount *)gBgOffsetsHBlankPrimary;
            gHBlankCopyTarget = (void *)&REG_WIN0H;
        }
    } else {
        volatile winreg_t *reg;
        gHBlankCopySize = sizeof(REG_WIN0H);
        cursor = (int_vcount *)gBgOffsetsHBlankPrimary;

        // Required for match
        reg = &REG_WIN1H;
        if (bg & 1) {
            gHBlankCopyTarget = (void *)reg;
        } else {
            gHBlankCopyTarget = (void *)&REG_WIN0H;
        }
    }

    r1 = (param3 - param1);
    r4 = (param4 - param2);
    r5 = (param4 - param2);

    r2 = r1;
    r8 = ABS(r2) * 2;
    r7 = ABS(r4) * 2;

    cursor = IncCursor(cursor, param2 * gHBlankCopySize);

    if (ABS(r2) > ABS(r4)) {
        r4 = -r2;

        if (r2 > 0) {
            cursor[1] = param5;

            for (r2 = 0; r2 < ABS(r1); r2++) {
                param1++;
                r4 += r7;

                if (r4 >= 0) {
                    r4 = ((r4 << 16) >> 16) - r8;
                    cursor[0] = param1;
                    cursor = IncCursor(cursor, gHBlankCopySize);
                    cursor[1] = param5;
                }
            }
            cursor[0] = param1;
        } else {
            cursor[0] = param1;
            cursor++;

            for (r2 = 0; r2 < ABS(r1); r2++) {
                param1--;
                r4 += r7;

                if (r4 >= 0) {
                    r4 -= r8;
                    *cursor = param5;
                    cursor = ({
                        uintptr_t r0 = (gHBlankCopySize);
                        r0 += (uintptr_t)cursor;
                        (void *)(r0 - 1);
                    });
                    *cursor = param1;
#ifndef NON_MATCHING
                    asm("" : "=r"(cursor));
#endif
                    cursor++;
                }
            }
            *cursor = param5;
        }

    } else {
        r4 = -r4;
        if (r2 > 0) {
            for (r2 = 0; r2 < ABS(r5); r2++) {
                *cursor = param1 + 1;
                cursor++;
                *cursor = param5;
                cursor = ({
                    uintptr_t r0 = (gHBlankCopySize);
                    r0 += (uintptr_t)cursor;
                    (void *)(r0 - 1);
                });

                r4 += r8;

                if (r4 >= 0) {
                    param1++;
                    r4 -= r7;
                }
            }
        } else {
            for (r2 = 0; r2 < ABS(r5); r2++) {
                *cursor = param1 + 1;
                cursor++;
                *cursor = param5;

                cursor = ({
                    uintptr_t r0 = (gHBlankCopySize);
                    r0 += (uintptr_t)cursor;
                    (void *)(r0 - 1);
                });

                r4 += r8;

                if (r4 >= 0) {
                    param1--;
                    r4 -= r7;
                }
            }
        }
    }
}

void SA2_LABEL(sub_80064A8)(u8 bg, u8 param1, u8 param2, u8 param3, u8 param4, u8 param5)
{
    int_vcount *cursor;
    s16 r1, r2, r4, r5, r7, r8;

    gFlags |= FLAGS_EXECUTE_HBLANK_COPY;

    if (bg >= 2) {
        gHBlankCopySize = sizeof(REG_WIN0H) * 2;

        if (bg & 1) {
            cursor = (int_vcount *)gBgOffsetsHBlankPrimary + sizeof(winreg_t);
            gHBlankCopyTarget = (void *)&REG_WIN0H;
        } else {
            cursor = (int_vcount *)gBgOffsetsHBlankPrimary;
            gHBlankCopyTarget = (void *)&REG_WIN0H;
        }
    } else {
        volatile winreg_t *reg;
        gHBlankCopySize = sizeof(REG_WIN0H);
        cursor = (int_vcount *)gBgOffsetsHBlankPrimary;

        // Required for match
        reg = &REG_WIN1H;
        if (bg & 1) {
            gHBlankCopyTarget = (void *)reg;
        } else {
            gHBlankCopyTarget = (void *)&REG_WIN0H;
        }
    }

    r1 = (param3 - param1);
    r4 = (param4 - param2);
    r5 = (param4 - param2);

    r2 = r1;
    r8 = ABS(r2) * 2;
    r7 = ABS(r4) * 2;

    cursor = IncCursor(cursor, param2 * gHBlankCopySize);

    if (ABS(r2) > ABS(r4)) {
        r4 = -r2;

        if (r2 > 0) {
            cursor[1] = param1;

            for (r2 = 0; r2 < ABS(r1); r2++) {
                param1++;
                r4 += r7;

                if (r4 >= 0) {
                    r4 -= r8;
                    cursor[0] = param5;
                    cursor = IncCursor(cursor, gHBlankCopySize);
                    cursor[1] = param1;
                }
            }
            cursor[0] = param5;
        } else {
            cursor[0] = param5;
            cursor++;

            for (r2 = 0; r2 < ABS(r1); r2++) {
                param1--;
                r4 += r7;

                if (r4 >= 0) {
                    r4 -= r8;
                    *cursor = param1;
                    cursor = ({
                        uintptr_t r0 = (gHBlankCopySize);
                        r0 += (uintptr_t)cursor;
                        (void *)(r0 - 1);
                    });
                    *cursor = param5;
#ifndef NON_MATCHING
                    asm("" : "=r"(cursor));
#endif
                    cursor++;
                }
            }
            *cursor = param1;
        }

    } else {
        r4 = -r4;
        if (r2 > 0) {
            for (r2 = 0; r2 < ABS(r5); r2++) {
                *cursor = param5;
                cursor++;
                *cursor = param1;
                cursor = ({
                    uintptr_t r0 = (gHBlankCopySize);
                    r0 += (uintptr_t)cursor;
                    (void *)(r0 - 1);
                });

                r4 += r8;

                if (r4 >= 0) {
                    param1++;
                    r4 -= r7;
                }
            }
        } else {
            for (r2 = 0; r2 < ABS(r5); r2++) {
                *cursor = param5;
                cursor++;
                *cursor = param1;

                cursor = ({
                    uintptr_t r0 = (gHBlankCopySize);
                    r0 += (uintptr_t)cursor;
                    (void *)(r0 - 1);
                });

                r4 += r8;

                if (r4 >= 0) {
                    param1--;
                    r4 -= r7;
                }
            }
        }
    }
}
#endif

void sa2__sub_800672C(u8 bg, TriParam1 *arg1)
{
    s16 sp0[2];
    s16 sp4[2];
    s16 sp8[2];
    s16 spC[2];
    s16 sp10[2];
    int_vcount sp14[2];
    int_vcount *cursor;
    int_vcount y;
    int_vcount maxVal;

    gFlags |= FLAGS_EXECUTE_HBLANK_COPY;

    if (bg > 1) {
        gHBlankCopySize = sizeof(REG_WIN0H) * 2;

        if (bg & 1) {
            cursor = &((int_vcount *)gBgOffsetsHBlankPrimary)[2];
            gHBlankCopyTarget = (void *)&REG_WIN0H;
        } else {
            cursor = &((int_vcount *)gBgOffsetsHBlankPrimary)[0];
            gHBlankCopyTarget = (void *)&REG_WIN0H;
        }
    } else {
        gHBlankCopySize = sizeof(REG_WIN0H);
        cursor = &((int_vcount *)gBgOffsetsHBlankPrimary)[0];

        if (bg & 1) {
            gHBlankCopyTarget = (void *)&REG_WIN1H;
        } else {
            gHBlankCopyTarget = (void *)&REG_WIN0H;
        }
    }

    sp0[0] = (arg1->unk2 - arg1->unk0);
    sp4[0] = (arg1->unk3 - arg1->unk1);
    spC[0] = (ABS(sp0[0]) * 2);
    sp10[0] = (ABS(sp4[0]) * 2);
    sp0[1] = (arg1->unk4 - arg1->unk0);
    sp4[1] = (arg1->unk5 - arg1->unk1);
    spC[1] = (ABS(sp0[1]) * 2);
    // TODO: Fake-match (swaps [sp+0x24]/[sp+0x28] spill slots)
    MATCH_BREAK;
    sp10[1] = (ABS(sp4[1]) * 2);

    sp14[1] = arg1->unk0;
    sp14[0] = arg1->unk0;
    y = arg1->unk1;
    cursor = IncCursor(cursor, y * gHBlankCopySize);
    sp8[0] = -sp4[0];
    sp8[1] = -sp4[1];

    maxVal = MIN(arg1->unk3, arg1->unk5);

    while (y < maxVal) {
        cursor[0] = sp14[1];
        cursor[1] = sp14[0];
        sp8[0] += spC[0];
        sp8[1] += spC[1];

        while (sp8[0] >= 0) {
            if (sp0[0] > 0) {
                sp14[0]++;
                sp8[0] -= sp10[0];
            } else {
                if (sp14[0] != 0)
                    sp14[0]--;
                sp8[0] -= sp10[0];
                if (sp8[0] >= 0) {
                    cursor[1] = sp14[0];
                }
            }
            MATCH_BREAK;
        }

        while (sp8[1] >= 0) {
            if (sp0[1] > 0) {
                sp14[1]++;
                sp8[1] -= sp10[1];
                if (sp8[1] >= 0) {
                    cursor[0] = (sp14[1] + 1);
                }
            } else {
                if (sp14[1] != 0)
                    sp14[1]--;
                sp8[1] -= sp10[1];
            }
            MATCH_BREAK;
        }

        cursor = IncCursor(cursor, gHBlankCopySize);
        y++;
    }

    if (arg1->unk3 != arg1->unk5) {
        if (maxVal == arg1->unk3) {
            sp0[0] = arg1->unk6 - arg1->unk2;
            sp4[0] = arg1->unk7 - arg1->unk3;
            spC[0] = (ABS(sp0[0]) * 2);
            sp10[0] = (ABS(sp4[0]) * 2);
            sp8[0] = -sp4[0];
            sp14[0] = arg1->unk2;
            maxVal = arg1->unk5;

            while (y < maxVal) {
                cursor[0] = sp14[1];
                cursor[1] = sp14[0];
                sp8[0] += spC[0];
                sp8[1] += spC[1];

                while (sp8[0] >= 0) {
                    if (sp0[0] > 0) {
                        sp14[0]++;
                        sp8[0] -= sp10[0];
                    } else {
                        if (sp14[0] != 0)
                            sp14[0]--;
                        sp8[0] -= sp10[0];
                        if (sp8[0] >= 0) {
                            cursor[1] = sp14[0];
                        }
                    }
                    MATCH_BREAK;
                }

                while (sp8[1] >= 0) {
                    if (sp0[1] > 0) {
                        sp14[1]++;
                        sp8[1] -= sp10[1];
                        if (sp8[1] >= 0) {
                            cursor[0] = (sp14[1] + 1);
                        }
                    } else {
                        if (sp14[1] != 0)
                            sp14[1]--;
                        sp8[1] -= sp10[1];
                    }
                    MATCH_BREAK;
                }

                cursor = IncCursor(cursor, gHBlankCopySize);
                y++;
            }

            sp0[1] = arg1->unk6 - arg1->unk4;
            sp4[1] = arg1->unk7 - arg1->unk5;
            spC[1] = (ABS(sp0[1]) * 2);
            MATCH_BREAK;
            sp10[1] = (ABS(sp4[1]) * 2);
            sp8[1] = -sp4[1];
            sp14[1] = arg1->unk4;
            maxVal = arg1->unk7;
        } else {
            sp0[1] = arg1->unk6 - arg1->unk4;
            sp4[1] = arg1->unk7 - arg1->unk5;
            spC[1] = (ABS(sp0[1]) * 2);
            MATCH_BREAK;
            sp10[1] = (ABS(sp4[1]) * 2);
            sp8[1] = -sp4[1];
            sp14[1] = arg1->unk4;
            maxVal = arg1->unk3;

            while (y < maxVal) {
                cursor[0] = sp14[1];
                cursor[1] = sp14[0];
                sp8[0] += spC[0];
                sp8[1] += spC[1];

                while (sp8[0] >= 0) {
                    if (sp0[0] > 0) {
                        sp14[0]++;
                        sp8[0] -= sp10[0];
                    } else {
                        if (sp14[0] != 0)
                            sp14[0]--;
                        sp8[0] -= sp10[0];
                        if (sp8[0] >= 0) {
                            cursor[1] = sp14[0];
                        }
                    }
                    MATCH_BREAK;
                }

                while (sp8[1] >= 0) {
                    if (sp0[1] > 0) {
                        sp14[1]++;
                        sp8[1] -= sp10[1];
                        if (sp8[1] >= 0) {
                            cursor[0] = (sp14[1] + 1);
                        }
                    } else {
                        if (sp14[1] != 0)
                            sp14[1]--;
                        sp8[1] -= sp10[1];
                    }
                    MATCH_BREAK;
                }

                cursor = IncCursor(cursor, gHBlankCopySize);
                y++;
            }

            sp0[0] = arg1->unk6 - arg1->unk2;
            sp4[0] = arg1->unk7 - arg1->unk3;
            spC[0] = (ABS(sp0[0]) * 2);
            sp10[0] = (ABS(sp4[0]) * 2);
            sp8[0] = -sp4[0];
            sp14[0] = arg1->unk2;
            maxVal = arg1->unk7;
        }
    } else {
        sp0[0] = arg1->unk6 - arg1->unk2;
        sp4[0] = arg1->unk7 - arg1->unk3;
        spC[0] = (ABS(sp0[0]) * 2);
        sp10[0] = (ABS(sp4[0]) * 2);
        sp8[0] = -sp4[0];
        sp14[0] = arg1->unk2;
        sp0[1] = arg1->unk6 - arg1->unk4;
        sp4[1] = arg1->unk7 - arg1->unk5;
        spC[1] = (ABS(sp0[1]) * 2);
        MATCH_BREAK;
        sp10[1] = (ABS(sp4[1]) * 2);
        sp8[1] = -sp4[1];
        sp14[1] = arg1->unk4;
        maxVal = arg1->unk7;
    }

    while (y < maxVal) {
        cursor[0] = sp14[1];
        cursor[1] = sp14[0];
        sp8[0] += spC[0];
        sp8[1] += spC[1];

        while (sp8[0] >= 0) {
            if (sp0[0] > 0) {
                sp14[0]++;
                sp8[0] -= sp10[0];
            } else {
                if (sp14[0] != 0)
                    sp14[0]--;
                sp8[0] -= sp10[0];
                if (sp8[0] >= 0) {
                    cursor[1] = sp14[0];
                }
            }
            MATCH_BREAK;
        }

        while (sp8[1] >= 0) {
            if (sp0[1] > 0) {
                sp14[1]++;
                sp8[1] -= sp10[1];
                if (sp8[1] >= 0) {
                    cursor[0] = (sp14[1] + 1);
                }
            } else {
                if (sp14[1] != 0)
                    sp14[1]--;
                sp8[1] -= sp10[1];
            }
            MATCH_BREAK;
        }

        cursor = IncCursor(cursor, gHBlankCopySize);
        y++;
    }
}

#if PORTABLE
void SA2_LABEL(sub_8006DB4)(u8 bg, int_vcount *arg1, s32 unused, s32 arg3)
{
    s16 sp0[2];
    s16 sp4[2] = { 1, 1 };
    s16 sp8[2];
    s16 spC[2] = { 0 };
    s16 sp10[2] = { 0 };
    int_vcount sp14[2];
    int_vcount maxVal;
    int_vcount minVal;
    int_vcount *cursor;
#else
void SA2_LABEL(sub_8006DB4)(u8 bg, u8 *arg1, s32 unused, s32 arg3)
{
    s16 sp0[2];
    s16 sp4[2] = { 1, 1 };
    s16 sp8[2];
    s16 spC[2] = { 0 };
    s16 sp10[2] = { 0 };
    u8 sp14[2];
    s16 maxVal2;
    s32 var_r0_5;
    u8 var_r0_6;
    u8 maxVal;
    u8 minVal;
    int_vcount *cursor;
#endif

    gFlags |= FLAGS_EXECUTE_HBLANK_COPY;

    if (bg >= 2) {
        gHBlankCopySize = sizeof(winreg_t) * 2;

        if (bg & 1) {
            cursor = &((int_vcount *)gBgOffsetsHBlankPrimary)[2];
            gHBlankCopyTarget = (void *)&REG_WIN0H;
        } else {
            cursor = &((int_vcount *)gBgOffsetsHBlankPrimary)[0];
            gHBlankCopyTarget = (void *)&REG_WIN0H;
        }
    } else {
        gHBlankCopySize = sizeof(winreg_t);
        cursor = &((int_vcount *)gBgOffsetsHBlankPrimary)[0];

        if (bg & 1) {
            gHBlankCopyTarget = (void *)&REG_WIN1H;
        } else {
            gHBlankCopyTarget = (void *)&REG_WIN0H;
        }
    }

    minVal = MIN(arg1[1], arg1[5]);
    maxVal = MAX(arg1[1], arg1[5]);
#if PORTABLE
    if (maxVal > DISPLAY_HEIGHT) {
        maxVal = DISPLAY_HEIGHT;
    }
#endif

    cursor = IncCursor(cursor, minVal * gHBlankCopySize);
    sp0[0] = (arg1[2] - arg1[0]);
    sp4[0] = (arg1[3] - arg1[1]);
    spC[0] = (ABS(sp0[0]) * 2);
    sp10[0] = (ABS(sp4[0]) * 2);
    sp0[1] = (arg1[6] - arg1[4]);
    sp4[1] = (arg1[7] - arg1[5]);

    spC[1] = (ABS(sp0[1]) * 2);
    sp10[1] = (ABS(sp4[1]) * 2);
    sp14[0] = arg1[0];
    sp14[1] = arg1[4];
    sp8[0] = -sp4[0];
    sp8[1] = -sp4[1];

    if ((minVal != maxVal) && (arg1[1] < arg1[5])) {
        while (minVal < maxVal) {
            cursor[0] = arg3;
            cursor[1] = sp14[0];
            sp8[0] += spC[0];

            while (sp8[0] >= 0) {
                if (sp0[0] > 0) {
                    if (arg3 > sp14[0]) {
                        sp14[0]++;
                    }
                    sp8[0] -= sp10[0];
                } else {
                    if (sp14[0] != 0) {
                        sp14[0]--;
                    }

                    sp8[0] -= sp10[0];
                    if (sp8[0] >= 0) {
                        cursor[1] = sp14[0];
                    }
                }
                MATCH_BREAK;
            }

            cursor = IncCursor(cursor, gHBlankCopySize);
            minVal++;
        }
    } else {
        while (minVal < maxVal) {
            cursor[0] = sp14[1];
            cursor[1] = 0;
            sp8[1] += spC[1];
            if (sp8[1] >= 0) {
                while (sp8[1] >= 0) {
                    if (sp0[1] > 0) {
                        if (arg3 > sp14[1]) {
                            sp14[1]++;
                        }

                        sp8[1] -= sp10[1];
                        if (sp8[1] >= 0) {
                            cursor[0] = (sp14[1] + 1);
                        }
                    } else {
                        if (sp14[1] != 0) {
                            sp14[1]--;
                        }
                        sp8[1] -= sp10[1];
                    }

                    MATCH_BREAK;
                }
            }

            cursor = IncCursor(cursor, gHBlankCopySize);
            minVal++;
        }
    }

#if PORTABLE
    if (maxVal > DISPLAY_HEIGHT) {
        maxVal = DISPLAY_HEIGHT;
    }
#endif
    while (minVal < maxVal) {
        cursor[0] = sp14[1];
        cursor[1] = sp14[0];
        sp8[0] += spC[0];
        sp8[1] += spC[1];

        while (sp8[0] >= 0) {
            if (sp0[0] > 0) {
                if (arg3 > sp14[0]) {
                    sp14[0]++;
                }
                sp8[0] -= sp10[0];
            } else {
                if (sp14[0] != 0) {
                    sp14[0]--;
                }

                sp8[0] -= sp10[0];
                if (sp8[0] >= 0) {
                    cursor[1] = sp14[0];
                }
            }
            MATCH_BREAK;
        }
        while (sp8[1] >= 0) {
            if (sp0[1] > 0) {
                if (arg3 > sp14[1]) {
                    sp14[1]++;
                }

                sp8[1] -= sp10[1];
                if (sp8[1] >= 0) {
                    cursor[0] = (sp14[1] + 1);
                }
            } else {
                if (sp14[1] != 0) {
                    sp14[1]--;
                }
                sp8[1] -= sp10[1];
            }
            MATCH_BREAK;
        }

        cursor = IncCursor(cursor, gHBlankCopySize);
        minVal++;
    }

    maxVal = MAX(arg1[3], arg1[7]);
#if PORTABLE
    if (maxVal > DISPLAY_HEIGHT) {
        maxVal = DISPLAY_HEIGHT;
    }
#endif

    if (arg1[3] <= arg1[7]) {
        while (minVal < maxVal) {
            cursor[0] = sp14[1];
            cursor[1] = 0;
            sp8[1] += spC[1];

            while (sp8[1] >= 0) {
                if (sp0[1] > 0) {
                    if (arg3 > sp14[1]) {
                        sp14[1]++;
                    }
                    sp8[1] -= sp10[1];
                    if (sp8[1] >= 0) {
                        cursor[0] = (sp14[1] + 1);
                    }
                } else {
                    if (sp14[1] != 0) {
                        sp14[1]--;
                    }
                    sp8[1] -= sp10[1];
                }
                MATCH_BREAK;
            }

            cursor = IncCursor(cursor, gHBlankCopySize);
            minVal++;
        }
    } else {
        while (minVal < maxVal) {
            cursor[0] = arg3;
            cursor[1] = sp14[0];
            sp8[0] += spC[0];

            while (sp8[0] >= 0) {
                if (sp0[0] > 0) {
                    if (arg3 > sp14[0]) {
                        sp14[0]++;
                    }
                    sp8[0] = (sp8[0] - sp10[0]);
                } else {
                    if (sp14[0] != 0) {
                        sp14[0]--;
                    }
                    sp8[0] -= sp10[0];
                    if (sp8[0] >= 0) {
                        cursor[1] = sp14[0];
                    }
                }
                MATCH_BREAK;
            }

            cursor = IncCursor(cursor, gHBlankCopySize);
            minVal++;
        }
    }
}

// When this function is called, the background layer that is
// "lightened" by spot lights is fully lit.
void SA2_LABEL(sub_800724C)(u8 bg, TriParam1 *arg1)
{
    s16 sp0[2];
    s16 sp4[2] = { 1, 1 };
    s16 sp8[2];
    s16 spC[2] = { 0 };
    s16 sp10[2] = { 0 };
    int_vcount sp14[2];
    int_vcount *cursor;
    int_vcount minVal;
    int_vcount maxVal;

    gFlags |= FLAGS_EXECUTE_HBLANK_COPY;

    if (bg >= 2) {
        gHBlankCopySize = sizeof(REG_WIN0H) * 2;

        if (bg & 1) {
            cursor = &((int_vcount *)gBgOffsetsHBlankPrimary)[2];
            gHBlankCopyTarget = (void *)&REG_WIN0H;
        } else {
            cursor = &((int_vcount *)gBgOffsetsHBlankPrimary)[0];
            gHBlankCopyTarget = (void *)&REG_WIN0H;
        }
    } else {
        gHBlankCopySize = sizeof(REG_WIN0H);
        cursor = &((int_vcount *)gBgOffsetsHBlankPrimary)[0];

        if (bg & 1) {
            gHBlankCopyTarget = (void *)&REG_WIN1H;
        } else {
            gHBlankCopyTarget = (void *)&REG_WIN0H;
        }
    }

    minVal = MIN(arg1->unk1, arg1->unk5);
    maxVal = MAX(arg1->unk1, arg1->unk5);

    cursor = IncCursor(cursor, minVal * gHBlankCopySize);
    sp0[0] = (arg1->unk2 - arg1->unk0);
    sp4[0] = (arg1->unk3 - arg1->unk1);
    spC[0] = (ABS(sp0[0]) * 2);
    sp10[0] = (ABS(sp4[0]) * 2);
    sp0[1] = (arg1->unk6 - arg1->unk4);
    sp4[1] = (arg1->unk7 - arg1->unk5);

    spC[1] = (ABS(sp0[1]) * 2);
    sp10[1] = (ABS(sp4[1]) * 2);
    sp14[0] = arg1->unk0;
    sp14[1] = arg1->unk4;
    sp8[0] = -sp4[0];
    sp8[1] = -sp4[1];

    if ((minVal != maxVal) && (arg1->unk1 < arg1->unk5)) {
        while (minVal < maxVal) {
            cursor[0] = DISPLAY_WIDTH;
            cursor[1] = sp14[0];
            sp8[0] += spC[0];

            while (sp8[0] >= 0) {
                if (sp0[0] > 0) {
                    sp14[0]++;
                    sp8[0] -= sp10[0];
                } else {
                    sp14[0]--;

                    sp8[0] -= sp10[0];
                    if (sp8[0] >= 0) {
                        cursor[1] = sp14[0];
                    }
                }
                MATCH_BREAK;
            }

            cursor = IncCursor(cursor, gHBlankCopySize);
            minVal++;
        }
    } else {
        while (minVal < maxVal) {
            cursor[0] = sp14[1];
            cursor[1] = 0;
            sp8[1] += spC[1];
            if (sp8[1] >= 0) {
                while (sp8[1] >= 0) {
                    if (sp0[1] > 0) {
                        sp14[1]++;

                        sp8[1] -= sp10[1];
                        if (sp8[1] >= 0) {
                            cursor[0] = (sp14[1] + 1);
                        }
                    } else {
                        sp14[1]--;
                        sp8[1] -= sp10[1];
                    }

                    MATCH_BREAK;
                }
            }

            cursor = IncCursor(cursor, gHBlankCopySize);
            minVal++;
        }
    }

    maxVal = MIN(arg1->unk3, arg1->unk7);

    while (minVal < maxVal) {
        cursor[0] = sp14[1];
        cursor[1] = sp14[0];
        sp8[0] += spC[0];
        sp8[1] += spC[1];

        while (sp8[0] >= 0) {
            if (sp0[0] > 0) {
                sp14[0]++;
                sp8[0] -= sp10[0];
            } else {
                sp14[0]--;

                sp8[0] -= sp10[0];
                if (sp8[0] >= 0) {
                    cursor[1] = sp14[0];
                }
            }
            MATCH_BREAK;
        }

        while (sp8[1] >= 0) {
            if (sp0[1] > 0) {
                sp14[1]++;

                sp8[1] -= sp10[1];
                if (sp8[1] >= 0) {
                    cursor[0] = (sp14[1] + 1);
                }
            } else {
                sp14[1]--;
                sp8[1] -= sp10[1];
            }
            MATCH_BREAK;
        }

        cursor = IncCursor(cursor, gHBlankCopySize);
        minVal++;
    }
}

// TODO: param2 might be horizontal
#if PORTABLE
void sa2__sub_80075D0(u8 bg, s16 param1, s16 param2, s16 param3, s16 param4, u16 param5)
{
    int_vcount *cursor;
    s32 r1;
    u32 sb = (u32)param5 * (u32)param5;

    gFlags |= FLAGS_EXECUTE_HBLANK_COPY;

    if (bg >= 2) {
        gHBlankCopySize = sizeof(winreg_t) * 2;
        cursor = (bg & 1) ? &((int_vcount *)gBgOffsetsHBlankPrimary)[2] : &((int_vcount *)gBgOffsetsHBlankPrimary)[0];
        gHBlankCopyTarget = (void *)&REG_WIN0H;
    } else {
        gHBlankCopySize = sizeof(winreg_t);
        cursor = &((int_vcount *)gBgOffsetsHBlankPrimary)[0];
        gHBlankCopyTarget = (bg & 1) ? (void *)&REG_WIN1H : (void *)&REG_WIN0H;
    }

    r1 = param4;
    if ((r1 - param1) > (s32)param5) {
        param1 = param4 - param5;
    }
    if ((param2 - r1) > (s32)param5) {
        param2 = param4 + param5;
    }

    if (param1 < 0) {
        param1 = 0;
    }
    if (param2 > (s16)DISPLAY_HEIGHT) {
        param2 = DISPLAY_HEIGHT;
    }

    cursor = IncCursor(cursor, param1 * gHBlankCopySize);

    for (; param1 < param2; param1++) {
        s32 num = param1 - param4;
        s32 sqrtRes = Sqrt(sb - (u32)(num * num));

        r1 = param3 + sqrtRes;
        cursor[0] = (int_vcount)CLAMP(r1, 0, (s32)DISPLAY_WIDTH);

        r1 = param3 - sqrtRes;
        cursor[1] = (int_vcount)CLAMP(r1, 0, (s32)DISPLAY_WIDTH);

        cursor = IncCursor(cursor, gHBlankCopySize);
    }
}
#else
void sa2__sub_80075D0(u8 bg, u8 param1, u8 param2, s16 param3, s16 param4, u16 param5)
{
    int_vcount *cursor;
    s16 r1;
    u16 sb = (param5 * param5);

    gFlags |= FLAGS_EXECUTE_HBLANK_COPY;

    if (bg >= 2) {
        gHBlankCopySize = 4;

        if (bg & 1) {
            cursor = &((int_vcount *)gBgOffsetsHBlankPrimary)[2];
            gHBlankCopyTarget = (void *)&REG_WIN0H;
        } else {
            cursor = &((int_vcount *)gBgOffsetsHBlankPrimary)[0];
            gHBlankCopyTarget = (void *)&REG_WIN0H;
        }
    } else {
        gHBlankCopySize = 2;
        cursor = &((int_vcount *)gBgOffsetsHBlankPrimary)[0];

        if (bg & 1) {
            gHBlankCopyTarget = (void *)&REG_WIN1H;
        } else {
            gHBlankCopyTarget = (void *)&REG_WIN0H;
        }
    }

    r1 = param4;

    if ((r1 - param1) > param5) {
        param1 = (param4 - param5);
    }

    if ((param2 - r1) > param5) {
        param2 = (param4 + param5);
    }

    cursor += (gHBlankCopySize * param1);

    for (; param1 < param2; param1++) {
        s16 num = param1 - param4;
        s16 sqrtRes;

        num = num * num;
        sqrtRes = Sqrt(sb - num);

        r1 = param3 + sqrtRes;
        if (r1 < 0) {
            *cursor = 0;
            cursor++;
        } else if (r1 > DISPLAY_WIDTH) {
            *cursor = DISPLAY_WIDTH;
            cursor++;
        } else {
            *cursor = r1;
            cursor++;
        }

        r1 = param3 - sqrtRes;
        if (r1 > DISPLAY_WIDTH) {
            *cursor = DISPLAY_WIDTH;
            cursor++;
        } else if (r1 < 0) {
            *cursor = 0;
            cursor++;
        } else {
            *cursor = r1;
            cursor++;
        }

        cursor += (gHBlankCopySize - 2);
    }
}
#endif

void sa2__sub_8007738(u8 bg, int_vcount minY, int_vcount maxY, u16 param3, u8 param4, u8 param5, u16 param6, u8 param7, u8 param8,
                      s16 param9, s16 param10)
{
    u16 *cursor;

    gFlags |= FLAGS_EXECUTE_HBLANK_COPY;

    gHBlankCopyTarget = (void *)&((u8 *)&REG_BG0HOFS)[bg * 4];
    gHBlankCopySize = 4;

    cursor = &((u16 *)gBgOffsetsHBlankPrimary)[minY * 2];

    while (minY < maxY) {
        *cursor = (((SIN(param3 & ONE_CYCLE) * param4) >> 14) + param9) & 0x1FF;
        cursor++;
        *cursor = (((SIN(param6 & ONE_CYCLE) * param7) >> 14) + param10) & 0x1FF;
        cursor++;

        param3 += param5;
        param6 += param8;

        minY++;
    }
}

void sa2__sub_8007858(u8 param0, int_vcount minY, int_vcount maxY, u16 param3, u16 param4)
{
    u16 *cursor;

    gFlags |= FLAGS_EXECUTE_HBLANK_COPY;

    gHBlankCopyTarget = (void *)&((u8 *)&REG_BG0HOFS)[param0 * 4];
    gHBlankCopySize = 4;

    cursor = &((u16 *)gBgOffsetsHBlankPrimary)[minY * 2];

    param4 = (param4 - minY) & 0x1FF;
    param3 &= 0x1FF;

    while (minY < maxY) {
        *cursor = param3;
        cursor++;
        *cursor = param4--;
        cursor++;

        minY++;
    }
}

void sa2__sub_80078D4(u8 bg, int_vcount minY, int_vcount maxY, u16 offsetEven, u16 offsetOdd)
{
    s32 fillVal;

    gFlags |= FLAGS_EXECUTE_HBLANK_COPY;

    gHBlankCopyTarget = (void *)&((u8 *)&REG_BG0HOFS)[bg * 4];
    gHBlankCopySize = 4;

    if (minY < maxY) {
        fillVal = (offsetEven %= 512u) | ((offsetOdd % 512u) << 16);

        DmaFill32(3, fillVal, &((u16 *)gBgOffsetsHBlankPrimary)[minY * 2], (maxY - minY) * 4);
    }
}

void sa2__sub_8007958(u8 bg, int_vcount minY, int_vcount maxY, s16 param3, s8 param4, u16 param5, u16 param6)
{
    u16 *cursor;

    gFlags |= FLAGS_EXECUTE_HBLANK_COPY;

    gHBlankCopyTarget = (void *)&((u8 *)&REG_BG0HOFS)[bg * 4];
    gHBlankCopySize = 4;

    cursor = &((u16 *)gBgOffsetsHBlankPrimary)[minY * 2];

    while (minY < maxY) {
        *cursor = (param3 + param5) & 0x1FF;
        cursor++;
        *cursor = param6;
        cursor++;

        param3 = -(param3 + param4);
        param4 = -param4;

        minY++;
    }
}

#if PORTABLE
void sa2__sub_8007A08(u8 bg, s16 param1, s16 param2, s16 param3, s16 param4)
{
    int_vcount *cursor;

    gFlags |= FLAGS_EXECUTE_HBLANK_COPY;

    if (bg >= 2) {
        gHBlankCopySize = sizeof(winreg_t) * 2;
        cursor = (bg & 1) ? &((int_vcount *)gBgOffsetsHBlankPrimary)[2] : &((int_vcount *)gBgOffsetsHBlankPrimary)[0];
        gHBlankCopyTarget = (void *)&REG_WIN0H;
    } else {
        gHBlankCopySize = sizeof(winreg_t);
        cursor = &((int_vcount *)gBgOffsetsHBlankPrimary)[0];
        gHBlankCopyTarget = (bg & 1) ? (void *)&REG_WIN1H : (void *)&REG_WIN0H;
    }

    param1 = CLAMP(param1, 0, (s32)DISPLAY_WIDTH);
    param3 = CLAMP(param3, 0, (s32)DISPLAY_WIDTH);
    param2 = CLAMP(param2, 0, (s32)DISPLAY_HEIGHT);
    param4 = CLAMP(param4, 0, (s32)DISPLAY_HEIGHT);

    cursor = IncCursor(cursor, param2 * gHBlankCopySize);
    while (param2 < param4) {
        cursor[0] = (int_vcount)param3;
        cursor[1] = (int_vcount)param1;
        cursor = IncCursor(cursor, gHBlankCopySize);
        param2++;
    }
}
#else
void sa2__sub_8007A08(u8 bg, u8 param1, u8 param2, u8 param3, u8 param4)
{
    u8 *cursor;

    gFlags |= FLAGS_EXECUTE_HBLANK_COPY;

    if (bg >= 2) {
        gHBlankCopySize = 4;

        if (bg & 1) {
            cursor = &((u8 *)gBgOffsetsHBlankPrimary)[2];
            gHBlankCopyTarget = (void *)&REG_WIN0H;
        } else {
            cursor = &((u8 *)gBgOffsetsHBlankPrimary)[0];
            gHBlankCopyTarget = (void *)&REG_WIN0H;
        }
    } else {
        gHBlankCopySize = 2;
        cursor = &((u8 *)gBgOffsetsHBlankPrimary)[0];

        if (bg & 1) {
            gHBlankCopyTarget = (void *)&REG_WIN1H;
        } else {
            gHBlankCopyTarget = (void *)&REG_WIN0H;
        }
    }

    cursor += param2 * gHBlankCopySize;
    while (param2 < param4) {
#ifndef NON_MATCHING
        register u8 v asm("r0");
#else
        u8 v;
#endif
        u8 *p;
        *cursor = param3;
        cursor++;

        *cursor = param1;

        v = gHBlankCopySize;
#ifndef NON_MATCHING
        asm("add %0, %0, %2" : "=r"(p) : "r"(v), "r"(cursor));
#else
        p = v + cursor;
#endif
        cursor = p - 1;

        param2++;
    }
}
#endif

#if ((GAME == GAME_SA1) || (GAME == GAME_SA2))
void sa2__sub_8007AC0(u8 affineBg, int_vcount minY, int_vcount maxY)
{
    u16 *cursor;
    u16 affine;
    void **ptr;
    u32 bg = affineBg;

    gFlags |= FLAGS_EXECUTE_HBLANK_COPY;

    ptr = &gHBlankCopyTarget;

    bg *= 16;
#ifndef NON_MATCHING
    asm("sub %0, #0x20" ::"r"(bg));
#else
    bg -= 0x20;
#endif
    *ptr = (void *)(REG_ADDR_BG2PA + bg);

    gHBlankCopySize = 2;

    cursor = &((u16 *)gBgOffsetsHBlankPrimary)[minY];

#ifdef NON_MATCHING
    // assert(affineBg < NUM_AFFINE_BACKGROUNDS);
#endif

    affine = gBgAffineRegs[affineBg].pa;

    while (minY < maxY) {
        *cursor = affine + ((maxY - minY) * 4);

        cursor++;
        minY++;
    }
}
#endif
