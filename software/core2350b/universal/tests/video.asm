; MSX BASIC BLOAD "VIDEO.BIN",R  -- page 3 RAM, normal BIOS in page 0
.module video
.area RAM (ABS)
.org 0xbff9
.db 0xfe
.dw start,end-1,start
start:
    call identify
    jr nz,missing
    ld hl,#detected
    call puts
    ; Printing can take longer than identification. Start a fresh session.
    di
    call identify
    jr nz,missing
    ld a,#0x20
    out (0x6c),a
    ; 62 T per busy iteration + MSX fetch waits and cartridge /WAIT.
    ld de,#9500
poll:
    in a,(0x6c)
    cp #0xa5
    jr z,launch
    or a
    jr nz,missing
    dec de
    ld a,d
    or e
    jr nz,poll
missing:
    xor a
    out (0x6c),a
    ei
    ld hl,#failed
puts:
    ld a,(hl)
    or a
    ret z
    inc hl
    call 0x00a2
    jr puts
identify:
    xor a
    out (0x6c),a
    ld hl,#identity
    ld bc,#0x056c
    otir
    ld hl,#identity
    ld b,#6
    ld d,#0x10
selector:
    ld a,d
    out (0x6c),a
    in a,(0x6c)
    cp (hl)
    ret nz
    inc hl
    inc d
    djnz selector
    xor a
    ret
launch:
    ; Ready byte remains in A. First command byte immediately follows commit.
    ld bc,#0x04bf
    out (0x6c),a
    out (c),b
    ld a,#0x80
    out (0xbf),a
    ; Repeat Mode 4 setup, blank while uploading.
    ld hl,#registers
    ld bc,#0x0cbf
    otir
    ; Disable host VDP IRQ. H.KEYI runs from the BIOS IM1 handler.
    ld a,(0xf3e0)
    and #0xdf
    out (0x99),a
    ld a,#0x81
    out (0x99),a
    ld a,#0xc3
    ld (0xfd9a),a
    ld hl,#irq
    ld (0xfd9b),hl
    ld hl,#0xc000
    call address
    ld hl,#colors
    ld bc,#0x20be
    otir
    ld hl,#0x4000
    call address
    ld hl,#tiles
    ld bc,#0x40be
    otir
    ld hl,#0x7800
    call address
    ld bc,#1536
clear:
    xor a
    out (0xbe),a
    dec bc
    ld a,b
    or c
    jr nz,clear
    ld hl,#0x7f00
    call address
    ld a,#80
    out (0xbe),a
    ld a,#208
    out (0xbe),a
    ld hl,#0x7f80
    call address
    xor a
    out (0xbe),a
    inc a
    out (0xbe),a
    in a,(0xbf)
    ld a,#0x60
    out (0xbf),a
    ld a,#0x81
    out (0xbf),a
    im 1
    ei
loop:
    halt
    jr loop
address:
    ld a,l
    out (0xbf),a
    ld a,h
    out (0xbf),a
    ret
irq:
    push af
    push hl
    in a,(0xbf)
    and #128
    jr z,done
    ld hl,#0x7f80
    call address
    ld hl,#frames
    inc (hl)
    ld a,(hl)
    out (0xbe),a
done:
    pop hl
    pop af
    ret
frames: .db 0
identity: .db 0x4e,0x45,0x4f,0x53,2,3
registers: .db 4,0x80,0,0x81,14,0x82,0x7e,0x85,0,0x86,0,0x87
colors: .db 0,3,12,48,63,0,0,0,0,0,0,0,0,0,0,0
        .db 0,63,0,0,0,0,0,0,0,0,0,0,0,0,0,0
tiles:
.rept 4
    .db 0xf0,0x0f,0,0
.endm
.rept 4
    .db 0x0f,0xff,0,0
.endm
    .db 24,0,0,0,60,0,0,0,126,0,0,0,255,0,0,0
    .db 255,0,0,0,126,0,0,0,60,0,0,0,24,0,0,0
detected: .ascii "NEOS v2 SMS + shadow OK"
    .db 13,10,0
failed: .ascii "NEOS absent, incompatible or busy"
    .db 13,10,0
end:

