@ Fixes for softap.skprx, written over debug code the plugin does not need.
@ r4 points into the plugin's data: [r4,#-0x18] = g_txpd_inject (>= 0 once the access point has been up
@ since the Vita booted), [r4] = g_rw, [r4,#0x41c] = g_rr, [r4,#0x40c] = g_pass_len.
.syntax unified
.thumb
.text
.org 0x288
logln:
.org 0x2e8
write_ready:

@ Before a new UAP_SYS_CONFIG: if the access point is already up (the app was closed and opened again),
@ stop it first. Without this the chip refuses the new configuration and the app waits forever.
.org 0x3dc
new_stop:
    push.w {r0,r1,r2,r3,r12,lr}
    ldr r3,[r4,#-0x18]
    cmp r3,#0
    blt 1f
    ldr r3,[r4]             @ forget old answers: g_rr = g_rw
    str.w r3,[r4,#0x41c]
    movs r0,#0xb2           @ send_cmd(UAP_BSS_STOP)
    movs r1,#0
    movs r2,#0
    bl send_cmd
    movw r0,#0x1388         @ watch(5000, 0x80b2, 0)
    movw r1,#0x80b2
    movs r2,#0
    bl watch
1:  pop.w {r0,r1,r2,r3,r12,lr}
    b.w logln
.org 0x40e
end_stop:
.org 0x490
watch:

.org 0x698
@ Never fall back to an open network when the WPA2 one has already worked: read g_pass_len as 0.
new_chk:
    ldr r3,[r4,#-0x18]
    cmp r3,#0
    ite ge
    movge r3,#0
    ldrlt.w r3,[r4,#0x40c]
    bx lr
@ The chip refused the configuration (r0 = 1) but the earlier network still runs: tell the app it is ready.
new_fail:
    ldr r3,[r4,#-0x18]
    cmp r3,#0
    blt 2f
    cmp r0,#1
    bne 2f
    movs r0,#0
    movs r1,#0
2:  b.w write_ready
.org 0x6bc
end_chk:
.org 0x6e8
send_cmd:
.org 0xf4a
wait_again:

@ The places that call the code above.
.org 0x1016
    bl new_stop
.org 0x1150
    bl new_chk
.org 0x116c
    bl new_fail
@ Once the network is up, wait for the next request at once instead of dumping memory and watching the
@ firmware for 10 minutes (a relaunch during that time was ignored).
.org 0x11c4
    b.w wait_again
.org 0x11c8
