; Emberwatch: an action-RPG for the NES (MMC3). The game logic lives in inc/.
.setcpu "6502"
.include "inc/defs.s"

.segment "HEADER"
	.byte "NES", $1A
	.byte 2             ; 2 x 16 KiB PRG
	.byte 1             ; 1 x 8 KiB CHR
	.byte $42           ; mapper 4 (low nibble), battery
	.byte $00           ; mapper high nibble
	.res 8, 0

.segment "CODE"

.include "inc/sound.s"

.proc reset
	sei
	cld
	ldx #$40
	stx $4017           ; APU frame IRQ off
	ldx #$FF
	txs
	inx
	stx PPUCTRL
	stx PPUMASK
	stx $4010
	stx MMC3_IRQOFF     ; MMC3 IRQ off
	bit PPUSTATUS
:	bit PPUSTATUS
	bpl :-
	lda #0
	tax
:	sta $0000,x
	sta $0100,x
	sta $0300,x
	sta $0400,x
	sta $0500,x
	sta $0600,x
	sta $0700,x
	inx
	bne :-
	lda #$FF
:	sta oam,x
	inx
	bne :-
:	bit PPUSTATUS
	bpl :-

	; MMC3: vertical mirroring (nametable 1 holds the full-screen pages), PRG-RAM on, identity CHR banks
	lda #0
	sta MMC3_MIRROR
	lda #$80
	sta MMC3_RAMPROT
	ldx #0
:	stx MMC3_SELECT
	lda chr_banks,x
	sta MMC3_DATA
	inx
	cpx #8
	bne :-

	lda #$A7
	sta rng
	jsr sound_init
	jsr load_palette
	lda #0
	sta tmp
	jsr title_screen

main_loop:
	jsr read_pad
	inc frame
	jsr sound_update
	lda state
	cmp #ST_PLAY
	bne :+
	jsr play_frame
	jmp wait
:	cmp #ST_DIALOG
	bne :+
	jsr dialog_frame
	jmp wait
:	cmp #ST_TITLE
	bne :+
	jsr title_frame
	jmp wait
:	cmp #ST_STATUS
	bne :+
	jsr status_frame
	jmp wait
:	cmp #ST_OVER
	bne :+
	jsr over_frame
	jmp wait
:	jsr win_frame
wait:
	inc nmi_ready
:	lda nmi_ready
	bne :-
	jmp main_loop
.endproc

chr_banks: .byte 0, 2, 4, 5, 6, 7, 0, 1   ; R0..R5 CHR, R6/R7 PRG

.proc load_palette
	bit PPUSTATUS
	lda #$3F
	sta PPUADDR
	lda #$00
	sta PPUADDR
	ldx #0
:	lda palette,x
	sta PPUDATA
	inx
	cpx #32
	bne :-
	rts
.endproc

.proc play_frame
	jsr hero_update
	lda state
	cmp #ST_PLAY
	bne out
	jsr ents_update
	lda state
	cmp #ST_PLAY
	bne out
	jsr render
	lda hud_redo
	beq out
	lda #0
	sta hud_redo
	jsr build_hud
	jmp commit_hud
out:	rts
.endproc

.proc nmi
	pha
	txa
	pha
	tya
	pha
	lda nmi_ready
	beq done
	lda #0
	sta OAMADDR
	lda #>oam
	sta OAMDMA
	lda hud_dirty
	beq novq_hud
	bit PPUSTATUS
	lda #$23
	sta PPUADDR
	lda #$80
	sta PPUADDR
	ldx #0
:	lda hud_buf,x
	sta PPUDATA
	inx
	cpx #64
	bne :-
	lda #0
	sta hud_dirty
novq_hud:
	ldx vq_n
	beq noq
	ldy #0
:	lda vq_buf,y
	sta PPUADDR         ; latch is clear: the HUD copy and every patch write whole addresses
	lda vq_buf+1,y
	sta PPUADDR
	lda vq_buf+2,y
	sta PPUDATA
	iny
	iny
	iny
	dex
	bne :-
	lda #0
	sta vq_n
noq:
	lda #0
	sta PPUSCROLL
	sta PPUSCROLL
	lda ppuctrl_v
	sta PPUCTRL
	lda #0
	sta nmi_ready
done:
	pla
	tay
	pla
	tax
	pla
	rti
.endproc

.proc irq
	rti
.endproc

.include "inc/util.s"
.include "inc/world.s"
.include "inc/hero.s"
.include "inc/ents.s"
.include "inc/npc.s"
.include "inc/screens.s"

.segment "RODATA"
; Metatiles: 0 grass, 1 tree, 2 water, 3 path, 4 wall, 5 crypt floor, 6 crypt brick, 7 door, 8 locked door
mt_tl:    .byte 1, 2, 3, 4, 5, 6, 7,  8, 12
mt_tr:    .byte 1, 2, 3, 4, 5, 6, 7,  9, 13
mt_bl:    .byte 1, 2, 3, 4, 5, 6, 7, 10, 14
mt_br:    .byte 1, 2, 3, 4, 5, 6, 7, 11, 15
mt_pal:   .byte 0, 0, 1, 2, 3, 3, 3,  2,  2
mt_solid: .byte 0, 1, 1, 0, 1, 0, 1,  0,  1

.include "rooms.inc"
.include "music.inc"

palette:
	.byte $0F, $1A, $2A, $07,  $0F, $21, $11, $31,  $0F, $17, $27, $37,  $0F, $00, $10, $30
	.byte $0F, $27, $16, $07,  $0F, $2A, $1A, $0A,  $0F, $25, $14, $03,  $0F, $00, $10, $30

.segment "VECTORS"
	.word nmi, reset, irq

.segment "CHARS"
	.incbin "../build/game/tiles.chr"
