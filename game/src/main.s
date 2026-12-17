; Emberwatch: milestone 0 skeleton. MMC3 init, NMI loop, a hero sprite moved with the d-pad.
.setcpu "6502"

PPUCTRL   = $2000
PPUMASK   = $2001
PPUSTATUS = $2002
OAMADDR   = $2003
PPUSCROLL = $2005
PPUADDR   = $2006
PPUDATA   = $2007
OAMDMA    = $4014
JOY1      = $4016

MMC3_SELECT  = $8000
MMC3_DATA    = $8001
MMC3_MIRROR  = $A000
MMC3_RAMPROT = $A001
MMC3_IRQOFF  = $E000

BTN_A      = $80
BTN_B      = $40
BTN_SELECT = $20
BTN_START  = $10
BTN_UP     = $08
BTN_DOWN   = $04
BTN_LEFT   = $02
BTN_RIGHT  = $01

.segment "HEADER"
	.byte "NES", $1A
	.byte 2             ; 2 x 16 KiB PRG
	.byte 1             ; 1 x 8 KiB CHR
	.byte $42           ; mapper 4 (low nibble), battery
	.byte $00           ; mapper high nibble
	.res 8, 0

.segment "ZEROPAGE"
nmi_ready: .res 1
pad:       .res 1
hero_x:    .res 1
hero_y:    .res 1

.segment "OAM"
oam: .res 256

.segment "CODE"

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
	; clear RAM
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
	; hide all sprites
	lda #$FF
:	sta oam,x
	inx
	bne :-
:	bit PPUSTATUS
	bpl :-

	; MMC3: horizontal mirroring, PRG-RAM on, CHR 1 KiB banks identity, PRG banks 0 and 1
	lda #1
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

	jsr load_palette
	jsr draw_background

	lda #120
	sta hero_x
	sta hero_y
	bit PPUSTATUS
	lda #0
	sta PPUSCROLL
	sta PPUSCROLL
	lda #%10001000      ; NMI on, background at $0000, sprites at $1000
	sta PPUCTRL
	lda #%00011110
	sta PPUMASK

main_loop:
	jsr read_pad
	jsr move_hero
	jsr build_oam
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

; First nametable: grass with a tree border, all attributes palette 0.
.proc draw_background
	bit PPUSTATUS
	lda #$20
	sta PPUADDR
	lda #$00
	sta PPUADDR
	ldy #0
row:
	ldx #0
col:
	lda #1
	cpy #0
	beq tree
	cpy #29
	beq tree
	cpx #0
	beq tree
	cpx #31
	bne put
tree:
	lda #2
put:
	sta PPUDATA
	inx
	cpx #32
	bne col
	iny
	cpy #30
	bne row
	ldx #64
	lda #0
:	sta PPUDATA
	dex
	bne :-
	rts
.endproc

.proc read_pad
	lda #1
	sta JOY1
	sta pad
	lsr a
	sta JOY1
:	lda JOY1
	lsr a
	rol pad
	bcc :-
	rts
.endproc

.proc move_hero
	lda pad
	and #BTN_RIGHT
	beq :+
	lda hero_x
	cmp #224
	bcs :+
	inc hero_x
:	lda pad
	and #BTN_LEFT
	beq :+
	lda hero_x
	cmp #9
	bcc :+
	dec hero_x
:	lda pad
	and #BTN_DOWN
	beq :+
	lda hero_y
	cmp #208
	bcs :+
	inc hero_y
:	lda pad
	and #BTN_UP
	beq :+
	lda hero_y
	cmp #9
	bcc :+
	dec hero_y
:	rts
.endproc

; 2x2 metasprite from sprite-table tiles 0..3, palette 0.
.proc build_oam
	lda hero_y
	sta oam+0
	sta oam+4
	clc
	adc #8
	sta oam+8
	sta oam+12
	lda #0
	sta oam+1
	lda #1
	sta oam+5
	lda #2
	sta oam+9
	lda #3
	sta oam+13
	lda #0
	sta oam+2
	sta oam+6
	sta oam+10
	sta oam+14
	lda hero_x
	sta oam+3
	sta oam+11
	clc
	adc #8
	sta oam+7
	sta oam+15
	rts
.endproc

.proc nmi
	pha
	lda nmi_ready
	beq done
	lda #0
	sta OAMADDR
	lda #>oam
	sta OAMDMA
	lda #0
	sta PPUSCROLL
	sta PPUSCROLL
	sta nmi_ready
done:
	pla
	rti
.endproc

.proc irq
	rti
.endproc

.segment "RODATA"
palette:
	.byte $0F, $1A, $2A, $07,  $0F, $00, $10, $30,  $0F, $00, $10, $30,  $0F, $00, $10, $30
	.byte $0F, $27, $16, $07,  $0F, $00, $10, $30,  $0F, $00, $10, $30,  $0F, $00, $10, $30

.segment "VECTORS"
	.word nmi, reset, irq

.segment "CHARS"
	.incbin "../build/game/tiles.chr"
