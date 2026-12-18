; Hollowdeep: a top-down mining and crafting game for the NES (MMC3). The game logic lives in inc/.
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
:	cmp #ST_CRAFT
	bne :+
	jsr craft_frame
	jmp wait
:	cmp #ST_TITLE
	bne :+
	jsr title_frame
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
	jsr daynight_frame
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
	bne :+
	jmp done
:
	lda #0
	sta OAMADDR
	lda #>oam
	sta OAMDMA
	lda pal_dirty
	beq nopal
	bit PPUSTATUS
	lda #$3F
	sta PPUADDR
	lda #$00
	sta PPUADDR
	ldx #0
:	lda pal_buf,x
	sta PPUDATA
	inx
	cpx #16
	bne :-
	lda #0
	sta pal_dirty
nopal:
	lda hud_dirty
	beq novq_hud
	bit PPUSTATUS
	lda hud_hi
	sta PPUADDR
	lda hud_lo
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
.include "inc/daynight.s"
.include "inc/craft.s"
.include "inc/screens.s"

.segment "RODATA"
; Blocks, see tools/blocks.py: tiles BASE+4N .. BASE+4N+3 make block N.
BLOCK_BASE = 128
NBLOCKS    = 19
mt_tl:    .repeat NBLOCKS, i
	.byte BLOCK_BASE + 4 * i
	.endrepeat
mt_tr:    .repeat NBLOCKS, i
	.byte BLOCK_BASE + 4 * i + 1
	.endrepeat
mt_bl:    .repeat NBLOCKS, i
	.byte BLOCK_BASE + 4 * i + 2
	.endrepeat
mt_br:    .repeat NBLOCKS, i
	.byte BLOCK_BASE + 4 * i + 3
	.endrepeat
;                  grass tall tree water sand dirt stone coal iron crys cfl  cwall plnk bnch furn torch stair gate brick
mt_pal:   .byte    0,    0,   0,   1,    2,   2,   3,    3,   2,   1,   3,   3,    2,   2,   3,   2,    3,    1,   3
mt_solid: .byte    0,    0,   1,   1,    0,   0,   1,    1,   1,   1,   0,   1,    1,   1,   1,   0,    0,    1,   1

.include "world.inc"
.include "music.inc"

palette:
	.byte $0F, $09, $19, $29,  $0F, $02, $12, $32,  $0F, $06, $17, $37,  $0F, $00, $10, $30
	.byte $0F, $27, $16, $07,  $0F, $0F, $00, $30,  $0F, $25, $14, $03,  $0F, $00, $10, $30

.segment "VECTORS"
	.word nmi, reset, irq

.segment "CHARS"
	.incbin "../build/game/tiles.chr"
