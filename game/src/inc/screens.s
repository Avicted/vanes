; The status bar, and the full-screen pages on nametable 1: title, status, game over, victory.

.proc build_hud
	jsr clear_tbuf
	PUTS 1, "HP"
	lda hp
	ldx #4
	jsr put_num2
	lda #'/'
	sta tbuf+6
	lda maxhp
	ldx #7
	jsr put_num2
	PUTS 11, "MP"
	lda mp
	ldx #14
	jsr put_num2
	lda #'/'
	sta tbuf+16
	lda maxmp
	ldx #17
	jsr put_num2
	PUTS 21, "LV"
	lda level
	ldx #24
	jsr put_num1
	PUTS 27, "XP"
	lda xp
	ldx #30
	jsr put_num2
	; second row
	PUTS 33, "GOLD"
	lda gold
	ldx #38
	jsr put_num2
	PUTS 42, "WOOD"
	lda lumber
	ldx #47
	jsr put_num2
	PUTS 51, "SWD"
	lda sword
	ldx #55
	jsr put_num1
	lda keyflag
	beq :+
	PUTS 58, "KEY"
:	lda lvlup_t
	beq :+
	PUTS 12 + 32, "LEVEL UP!"
:	rts
.endproc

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
	jsr page_begin
	PRINT $2400 + 6 * 32 + 11, "EMBERWATCH"
	PRINT $2400 + 9 * 32 + 6, "REBUILD THE OUTPOST AND"
	PRINT $2400 + 10 * 32 + 4, "PUSH BACK THE CORRUPTION"
	PRINT $2400 + 15 * 32 + 11, "START: NEW GAME"
	PRINT $2400 + 17 * 32 + 11, "SELECT: CONTINUE"
	PRINT $2400 + 21 * 32 + 5, "D-PAD MOVE   B SWORD"
	PRINT $2400 + 22 * 32 + 5, "A FIREBOLT  START HEAL"
	PRINT $2400 + 23 * 32 + 5, "SELECT STATUS"
	jsr page_end
	jsr music_title
	rts
.endproc

.proc game_over
	lda #ST_OVER
	sta state
	jsr page_begin
	PRINT $2400 + 11 * 32 + 11, "YOU FELL."
	PRINT $2400 + 13 * 32 + 7, "THE THORNWOOD CLOSES IN."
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
	PRINT $2400 + 9 * 32 + 8, "SLICE COMPLETE"
	PRINT $2400 + 12 * 32 + 5, "THE ASH WARDEN IS DEAD AND THE"
	PRINT $2400 + 13 * 32 + 5, "EMBER BURNS ON AT EMBERWATCH."
	PRINT $2400 + 17 * 32 + 8, "THANKS FOR PLAYING"
	PRINT $2400 + 20 * 32 + 8, "PRESS START"
	jsr page_end
	jmp music_title
.endproc

; Text line helper for the status page: prints tbuf[0..31] at PPU address A (high) / X (low)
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

.proc open_status
	lda #ST_STATUS
	sta state
	jsr page_begin
	PRINT $2400 + 3 * 32 + 12, "STATUS"
	; each line is built in tbuf, then flushed
	jsr clear_tbuf
	PUTS 3, "LEVEL"
	lda level
	ldx #10
	jsr put_num1
	PUTS 14, "XP"
	lda xp
	ldx #17
	jsr put_num2
	lda #$24
	ldx #<(5 * 32)
	jsr flush_line
	jsr clear_tbuf
	PUTS 3, "HP"
	lda hp
	ldx #6
	jsr put_num2
	lda #'/'
	sta tbuf+8
	lda maxhp
	ldx #9
	jsr put_num2
	PUTS 14, "MP"
	lda mp
	ldx #17
	jsr put_num2
	lda #'/'
	sta tbuf+19
	lda maxmp
	ldx #20
	jsr put_num2
	lda #$24
	ldx #<(7 * 32)
	jsr flush_line
	jsr clear_tbuf
	PUTS 3, "GOLD"
	lda gold
	ldx #8
	jsr put_num2
	PUTS 14, "WOOD"
	lda lumber
	ldx #19
	jsr put_num2
	lda #$25
	ldx #<(9 * 32)
	jsr flush_line
	jsr clear_tbuf
	PUTS 3, "SWORD TIER"
	lda sword
	ldx #14
	jsr put_num1
	lda #$25
	ldx #<(11 * 32)
	jsr flush_line
	jsr clear_tbuf
	PUTS 3, "WOLVES SLAIN"
	lda wolves
	ldx #16
	jsr put_num2
	lda #$25
	ldx #<(13 * 32)
	jsr flush_line
	jsr clear_tbuf
	lda flags
	and #F_HEAL
	beq :+
	PUTS 3, "SPELL: HEAL (START)"
:	lda #$25
	ldx #<(15 * 32)
	jsr flush_line
	jsr clear_tbuf
	lda keyflag
	beq :+
	PUTS 3, "YOU CARRY THE CRYPT KEY"
:	lda #$26
	ldx #<(17 * 32)
	jsr flush_line
	PRINT $2400 + 24 * 32 + 6, "PRESS SELECT TO RETURN"
	jmp page_end
.endproc

.proc status_frame
	lda pad_new
	and #(BTN_SELECT | BTN_B | BTN_START)
	beq out
	lda #0
	sta PPUMASK
	lda #%10001000
	sta ppuctrl_v
	sta PPUCTRL
	lda #%00011110
	sta PPUMASK
	lda #ST_PLAY
	sta state
out:	rts
.endproc

; --- starting and restarting ---

.proc init_stats
	lda #10
	sta maxhp
	sta hp
	lda #4
	sta maxmp
	sta mp
	lda #1
	sta level
	lda #0
	sta xp
	sta gold
	sta lumber
	sta sword
	sta keyflag
	sta quest
	sta wolves
	sta flags
	sta shrine
	sta lvlup_t
	rts
.endproc

; puts the hero in the outpost, full health
.proc start_world
	lda #%10001000
	sta ppuctrl_v
	lda #112
	sta hero_x
	lda #176
	sta hero_y
	lda #1
	sta hero_dir
	lda #0
	sta hero_inv
	sta hero_hurt
	sta atk_t
	lda #ST_PLAY
	sta state
	lda #ROOM_OUTPOST
	jsr enter_room
	lda #1
	sta hud_redo
	rts
.endproc

.proc title_frame
	lda pad_new
	and #BTN_START
	beq :+
	jsr init_stats
	jmp start_world
:	lda pad_new
	and #BTN_SELECT
	beq out
	jsr init_stats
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
	lda maxmp
	sta mp
	lda gold
	lsr a
	sta gold
	jmp start_world
out:	rts
.endproc

.proc win_frame
	lda pad_new
	and #BTN_START
	beq out
	jmp title_screen
out:	rts
.endproc
