| SPDX-License-Identifier: GPL-2.0-or-later
| Adaptation of JohanStache PLAY+ 0.4 glue, upper bound extended to 29.
        .text
        .globl play_fmt_s
play_fmt_s:
        move.l 8(%sp),-(%sp)
        jsr play_seen
        addq.l #4,%sp
        move.l 8(%sp),%d0
        asr.l #8,%d0
        moveq #4,%d1
        cmp.l %d1,%d0
        blt.s 1f
        moveq #29,%d1
        cmp.l %d1,%d0
        bgt.s 1f
        subq.l #4,%d0
        lsl.l #3,%d0
        lea play_names,%a0
        adda.l %d0,%a0
        move.l 12(%sp),%d0
        move.l %d0,4(%sp)
        move.l %a0,8(%sp)
        jmp 0x40000e82
1:      move.l %d2,-(%sp)
        moveq #1,%d2
        move.l 12(%sp),%d0
        jmp 0x4005f924
        .globl play_icon_s
play_icon_s:
        move.l 8(%sp),%d0
        asr.l #8,%d0
        moveq #3,%d1
        cmp.l %d1,%d0
        ble.s 1f
        jmp play_icon_c
1:      lea -12(%sp),%sp
        move.l 20(%sp),%d0
        jmp 0x40060612
