; The status bar, and the full-screen pages on nametable 1: title, status, game over, victory.

; Tiles of the HUD icons: items use item + 2
T_HEART  = 1
T_HEART0 = 2
T_PICK   = 17
T_SWORDI = 18
T_SUN    = 19
T_MOON   = 20

; Two tile rows under the playfield: hearts, the selected item, tools and the clock, then the stock of resources.
.proc build_hud
	jsr clear_tbuf
	ldx #0
:	lda #T_HEART0
	cpx hp
	bcs :+
	lda #T_HEART
:	sta tbuf,x
	inx
	cpx #10
	bne :--
	lda sel
	beq nosel
	clc
	adc #2
	sta tbuf+11
	lda #'X'
	sta tbuf+12
	ldx sel
	lda inv,x
	ldx #13
	jsr put_num2
nosel:
	lda #T_PICK
	sta tbuf+17
	lda pick
	ldx #18
	jsr put_num1
	lda #T_SWORDI
	sta tbuf+20
	lda sword
	ldx #21
	jsr put_num1
	lda #T_SUN
	ldx phase
	cpx #2
	bne :+
	lda #T_MOON
:	sta tbuf+24
	; second row: a message, or the day count
	lda msg_t
	beq day
	lda msg_id
	asl a
	tax
	lda msg_text,x
	ldy msg_text+1,x
	ldx #32
	jsr put_str
	jmp stock
day:
	PUTS 32, "DAY"
	lda days
	ldx #36
	jsr put_num2
stock:
	ldy #1
:	sty tmp
	tya
	clc
	adc #2
	sta tmp3                ; icon tile
	tya
	sec
	sbc #1
	sta tmp2
	asl a
	clc
	adc tmp2                ; (item - 1) * 3
	clc
	adc #32 + 10
	tax
	lda tmp3
	sta tbuf,x
	inx
	lda inv,y
	jsr put_num2
	ldy tmp
	iny
	cpy #8
	bne :-
	rts
.endproc

MSG_WEAK    = 1
MSG_BLOCKED = 2
msg_text: .word 0, m_weak, m_blocked
m_weak:    .asciiz "WEAK PICK"
m_blocked: .asciiz "NO ROOM"

; --- full pages on nametable 1 ---

.proc page_begin
	lda #0
	sta PPUMASK
	sta PPUCTRL
	lda #$FF
	ldx #0
:	sta oam,x
	inx
	bne :-
	; clear nametable 1 and make every attribute palette 3
	bit PPUSTATUS
	lda #$24
	sta PPUADDR
	lda #0
	sta PPUADDR
	ldy #4
	ldx #240
:	lda #$20
	sta PPUDATA
	dex
	bne :-
	ldx #240
	dey
	bne :-
	ldx #64
	lda #$FF
:	sta PPUDATA
	dex
	bne :-
	rts
.endproc

.proc page_end
	lda #%10001001
	sta ppuctrl_v
	sta PPUCTRL
	lda #%00011110
	sta PPUMASK
	rts
.endproc

.proc title_screen
	lda #ST_TITLE
	sta state
	lda #0
	jsr set_palette
	jsr page_begin
	; the logo: ten big letters, four tiles each
	ldx #0
:	stx tmp
	lda #$24
	sta PPUADDR
	txa
	asl a
	clc
	adc #6 + 4 * 32         ; column 6 + 2n, row 4
	sta PPUADDR
	ldy tmp
	lda logo_word,y
	sta PPUDATA
	clc
	adc #1
	sta PPUDATA
	lda #$24
	sta PPUADDR
	lda tmp
	asl a
	clc
	adc #6 + 5 * 32
	sta PPUADDR
	ldy tmp
	lda logo_word,y
	clc
	adc #2
	sta PPUDATA
	adc #1
	sta PPUDATA
	ldx tmp
	inx
	cpx #10
	bne :-
	PRINT $2400 + 8 * 32 + 6, "MINE  CRAFT  SURVIVE"
	PRINT $2400 + 11 * 32 + 9, "START: NEW WORLD"
	PRINT $2400 + 13 * 32 + 9, "SELECT: CONTINUE"
	lda #<title_scene
	sta ptr
	lda #>title_scene
	sta ptr+1
	lda #$24
	sta nt_hi
	lda #9
	sta row0
	lda #6
	sta rows
	jsr draw_blocks
	bit PPUSTATUS
	lda #$27
	sta PPUADDR
	lda #$C0
	sta PPUADDR
	lda #$FF
	ldx #32
:	sta PPUDATA
	dex
	bne :-
	jsr page_end
	jsr music_title
	rts
.endproc

; first tile of each big letter: H O L L O W D E E P
logo_word: .byte 167, 171, 175, 175, 171, 179, 183, 187, 187, 191

; six rows of blocks: the surface, the ground, and a cave with a torch and a gem
title_scene:
	.byte 0, 2, 0, 1, 0, 0, 2, 0, 13, 0, 1, 2, 0, 0, 2, 0
	.byte 5, 5, 5, 5, 5, 5, 5, 5, 16, 5, 5, 5, 5, 5, 5, 5
	.byte 6, 6, 7, 6, 6, 6, 6, 8, 6, 6, 6, 7, 6, 6, 9, 6
	.byte 6, 11, 11, 11, 10, 10, 10, 10, 10, 10, 10, 11, 11, 11, 6, 6
	.byte 11, 11, 10, 10, 15, 10, 10, 10, 10, 10, 10, 10, 9, 10, 11, 11
	.byte 11, 11, 11, 11, 11, 11, 11, 11, 11, 11, 11, 11, 11, 11, 11, 11

.proc game_over
	lda #ST_OVER
	sta state
	jsr page_begin
	PRINT $2400 + 11 * 32 + 12, "YOU FELL."
	PRINT $2400 + 13 * 32 + 7, "THE DARK TAKES ITS TOLL."
	PRINT $2400 + 17 * 32 + 9, "PRESS START TO RETURN"
	jsr page_end
	jsr music_stop
	lda #SFX_DEATH
	jmp sfx_play
.endproc

.proc win_screen
	lda #ST_WIN
	sta state
	jsr page_begin
	PRINT $2400 + 9 * 32 + 6, "THE CORE GUARDIAN FALLS"
	PRINT $2400 + 12 * 32 + 5, "YOU BROKE THE SEAL AND REACHED"
	PRINT $2400 + 13 * 32 + 5, "THE HEART OF HOLLOWDEEP."
	PRINT $2400 + 17 * 32 + 6, "THANKS FOR PLAYING"
	PRINT $2400 + 20 * 32 + 5, "PRESS START TO KEEP EXPLORING"
	jsr page_end
	jmp music_title
.endproc

; Text line helper for the pages: prints tbuf[0..31] at PPU address A (high) / X (low)
.proc flush_line
	bit PPUSTATUS
	sta PPUADDR
	stx PPUADDR
	ldx #0
:	lda tbuf,x
	sta PPUDATA
	inx
	cpx #32
	bne :-
	rts
.endproc

; --- starting and restarting ---

.proc init_game
	lda #10
	sta maxhp
	sta hp
	lda #0
	sta pick
	sta sword
	sta sel
	sta flags
	sta days
	sta phase
	sta clock
	sta clock+1
	ldx #15
:	sta inv,x
	dex
	bpl :-
	sta pal_shown
	rts
.endproc

; the hero at the start of the world (or where the save left off), full of beans
.proc start_world
	lda #%10001000
	sta ppuctrl_v
	lda #0
	sta hero_inv
	sta hero_hurt
	sta atk_t
	sta msg_t
	sta mine_prog
	lda #ST_PLAY
	sta state
	jmp enter_room
.endproc

.proc new_game
	jsr init_game
	jsr gen_world
	lda #112
	sta hero_x
	lda #176
	sta hero_y
	lda #1
	sta hero_dir
	lda #START_GX
	sta gx
	lda #START_GY
	sta gy
	.ifdef START_ROOM
	lda #START_ROOM & 7
	sta gy
	.endif
	jmp start_world
.endproc

.proc title_frame
	lda pad_new
	and #BTN_START
	beq :+
	jmp new_game
:	lda pad_new
	and #BTN_SELECT
	beq out
	jsr init_game
	jsr load_game
	bcc out
	jmp start_world
out:	rts
.endproc

.proc over_frame
	lda pad_new
	and #BTN_START
	beq out
	lda maxhp
	sta hp
	lda #112
	sta hero_x
	lda #176
	sta hero_y
	lda #START_GX
	sta gx
	lda #START_GY
	sta gy
	jmp start_world
out:	rts
.endproc

.proc win_frame
	lda pad_new
	and #BTN_START
	beq out
	lda #%10001000
	sta ppuctrl_v
	lda #ST_PLAY
	sta state
	jmp enter_room
out:	rts
.endproc

; --- save block in PRG-RAM, after the world: magic, state, a sum ---

SAVE_LEN = 28

.proc save_game
	lda #$A5
	sta SAVE
	lda hp
	sta SAVE+1
	lda pick
	sta SAVE+2
	lda sword
	sta SAVE+3
	lda sel
	sta SAVE+4
	lda flags
	sta SAVE+5
	lda days
	sta SAVE+6
	lda phase
	sta SAVE+7
	lda gx
	sta SAVE+8
	lda gy
	sta SAVE+9
	lda hero_x
	sta SAVE+10
	lda hero_y
	sta SAVE+11
	lda clock
	sta SAVE+12
	lda clock+1
	sta SAVE+13
	ldx #14
:	lda inv,x
	sta SAVE+13,x
	dex
	bne :-
	jsr save_sum
	sta SAVE+SAVE_LEN
	rts
.endproc

; A = sum of SAVE+1 .. SAVE+SAVE_LEN-1
.proc save_sum
	lda #$5A
	ldx #SAVE_LEN - 1
:	clc
	adc SAVE,x
	dex
	bne :-
	rts
.endproc

; C set when a valid save was loaded
.proc load_game
	lda SAVE
	cmp #$A5
	bne bad
	jsr save_sum
	cmp SAVE+SAVE_LEN
	bne bad
	lda SAVE+1
	sta hp
	lda SAVE+2
	sta pick
	lda SAVE+3
	sta sword
	lda SAVE+4
	sta sel
	lda SAVE+5
	sta flags
	lda SAVE+6
	sta days
	lda SAVE+7
	sta phase
	lda SAVE+8
	sta gx
	lda SAVE+9
	sta gy
	lda SAVE+10
	sta hero_x
	lda SAVE+11
	sta hero_y
	lda SAVE+12
	sta clock
	lda SAVE+13
	sta clock+1
	ldx #14
:	lda SAVE+13,x
	sta inv,x
	dex
	bne :-
	lda #1
	sta hero_dir
	sec
	rts
bad:	clc
	rts
.endproc
