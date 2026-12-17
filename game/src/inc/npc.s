; Dialogs, shops, quests and the save file. Text goes into the status bar rows.

MSG_KEY   = 0
MSG_BOSS  = 1
MSG_POOR  = 2
MSG_FORGE = 3
MSG_REST  = 4
MSG_GIFT  = 5

smith_g:  .byte 10, 25, 45
smith_w:  .byte 5, 12, 25
priest_g: .byte 10, 15, 15, 30

.proc begin_dialog
	lda #ST_DIALOG
	sta state
	lda #DK_MSG
	sta dlg_kind
	jmp clear_tbuf
.endproc

; A = message number
.proc show_message
	pha
	jsr begin_dialog
	pla
	cmp #MSG_KEY
	bne :+
	PUTS 1, "YOU FOUND THE CRYPT KEY!"
	PUTS 33, "IT FITS THE LOCKED DOOR."
	jmp commit_hud
:	cmp #MSG_BOSS
	bne :+
	PUTS 1, "THE ASH WARDEN FALLS!"
	PUTS 33, "TELL THE CAPTAIN."
	jmp commit_hud
:	cmp #MSG_POOR
	bne :+
	PUTS 1, "NOT ENOUGH GOLD OR WOOD."
	jmp commit_hud
:	cmp #MSG_FORGE
	bne :+
	PUTS 1, "THE BLADE IS REFORGED!"
	jmp commit_hud
:	cmp #MSG_REST
	bne :+
	PUTS 1, "YOU REST. PROGRESS SAVED."
	jmp commit_hud
:	PUTS 1, "THE EMBER GLOWS BRIGHTER."
	jmp commit_hud
.endproc

; Talks to a nearby NPC. C set when a dialog opened.
.proc try_talk
	ldx #0
loop:
	lda e_type,x
	cmp #E_NPC
	bne next
	stx ent_j
	lda hero_x
	sta ax
	lda hero_y
	sta ay
	lda e_x,x
	sta bx
	lda e_y,x
	sta by
	lda #26
	sta thr
	jsr hit
	bcc :+
	ldx ent_j
	lda e_aux,x
	jsr start_dialog
	sec
	rts
:	ldx ent_j
next:
	inx
	cpx #NENT
	bne loop
	clc
	rts
.endproc

; A = NPC number: 0 captain, 1 smith, 2 priestess
.proc start_dialog
	sta dlg_npc
	jsr begin_dialog
	lda dlg_npc
	beq captain
	cmp #1
	bne :+
	jmp smith
:	jmp priest

captain:
	lda flags
	and #F_BOSS
	beq :+
	lda #DK_WIN
	sta dlg_kind
	PUTS 1, "THE EMBER BURNS AGAIN!"
	PUTS 33, "EMBERWATCH IS SAVED."
	jmp commit_hud
:	lda quest
	bne :+
	lda #1
	sta quest
	PUTS 1, "CAPTAIN: WOLVES RAID US."
	PUTS 33, "CULL FIVE IN THE THORNWOOD."
	jmp commit_hud
:	cmp #1
	bne q2
	lda wolves
	cmp #5
	bcs :+
	PUTS 1, "CAPTAIN: WOLVES SLAIN"
	lda wolves
	ldx #23
	jsr put_num2
	PUTS 25, "/5"
	PUTS 33, "KEEP HUNTING."
	jmp commit_hud
:	lda #2
	sta quest
	lda #20
	jsr add_gold
	lda #10
	jsr add_wood
	PUTS 1, "WELL DONE! 20G AND 10 WOOD."
	PUTS 33, "FIND THE CRYPT KEY NORTH."
	jmp commit_hud
q2:	cmp #2
	bne q3
	lda keyflag
	bne :+
	lda flags
	and #F_KEY_TAKEN
	bne :+
	PUTS 1, "CAPTAIN: THE CRYPT IS LOCKED."
	PUTS 33, "SEARCH THE NORTH WOODS."
	jmp commit_hud
:	lda #3
	sta quest
	lda #15
	jsr add_gold
	PUTS 1, "THE KEY! TAKE 15G. THE CRYPT"
	PUTS 33, "LIES EAST. SLAY THE WARDEN."
	jmp commit_hud
q3:	PUTS 1, "SLAY THE ASH WARDEN IN THE"
	PUTS 33, "HOLLOW CRYPT, THEN RETURN."
	jmp commit_hud

smith:
	ldx sword
	cpx #3
	bcc :+
	PUTS 1, "SMITH: IT CANNOT BE BETTER."
	jmp commit_hud
:	lda #DK_SMITH
	sta dlg_kind
	PUTS 1, "SMITH: UPGRADE YOUR SWORD?"
	PUTS 33, "COST"
	ldx sword
	lda smith_g,x
	ldx #38
	jsr put_num2
	PUTS 40, "G"
	ldx sword
	lda smith_w,x
	ldx #42
	jsr put_num2
	PUTS 44, "W"
	PUTS 47, "A:BUY B:EXIT"
	jmp commit_hud

priest:
	lda #DK_PRIEST
	sta dlg_kind
	lda shrine
	cmp #4
	bcc :+
	PUTS 1, "PRIEST: NO MORE GIFTS."
	PUTS 33, "A:EXIT  B:REST AND SAVE"
	jmp commit_hud
:	PUTS 1, "PRIEST:"
	lda shrine
	bne :+
	PUTS 9, "LEARN THE HEAL SPELL"
	jmp cost
:	cmp #2
	beq mpup
	PUTS 9, "MAX HP +4"
	jmp cost
mpup:	PUTS 9, "MAX MP +4"
cost:
	ldx shrine
	lda priest_g,x
	ldx #29
	jsr put_num2
	PUTS 31, "G"
	PUTS 33, "A:BUY  B:REST AND SAVE"
	jmp commit_hud
.endproc

.proc dialog_frame
	lda pad_new
	and #(BTN_A | BTN_B)
	bne :+
	rts
:	lda dlg_kind
	bne :+
	jmp close
:	cmp #DK_WIN
	bne :+
	jmp win_screen
:	cmp #DK_SMITH
	beq smith
	; priestess
	lda pad_new
	and #BTN_B
	beq buy_gift
	lda maxhp
	sta hp
	lda maxmp
	sta mp
	jsr save_game
	jsr begin_dialog
	lda #MSG_REST
	jmp show_message
buy_gift:
	ldx shrine
	cpx #4
	bcs close
	lda gold
	cmp priest_g,x
	bcc poor
	sec
	sbc priest_g,x
	sta gold
	txa
	beq learn
	cmp #2
	beq mpgift
	lda maxhp
	clc
	adc #4
	sta maxhp
	sta hp
	jmp gifted
mpgift:	lda maxmp
	clc
	adc #4
	sta maxmp
	sta mp
	jmp gifted
learn:	lda flags
	ora #F_HEAL
	sta flags
gifted:	inc shrine
	lda #SFX_LEVEL
	jsr sfx_play
	lda #MSG_GIFT
	jmp show_message
smith:
	lda pad_new
	and #BTN_A
	beq close
	ldx sword
	lda gold
	cmp smith_g,x
	bcc poor
	lda lumber
	cmp smith_w,x
	bcc poor
	lda gold
	sec
	sbc smith_g,x
	sta gold
	lda lumber
	sec
	sbc smith_w,x
	sta lumber
	inc sword
	lda #SFX_LEVEL
	jsr sfx_play
	lda #MSG_FORGE
	jmp show_message
poor:	lda #MSG_POOR
	jmp show_message
close:
	lda #ST_PLAY
	sta state
	lda #1
	sta hud_redo
	rts
.endproc

; --- save file in PRG-RAM: magic, the stats, a sum ---

.proc save_game
	lda #$A5
	sta SAVE
	ldx #0
	lda maxhp
	sta SAVE+1
	lda maxmp
	sta SAVE+2
	lda level
	sta SAVE+3
	lda xp
	sta SAVE+4
	lda gold
	sta SAVE+5
	lda lumber
	sta SAVE+6
	lda sword
	sta SAVE+7
	lda keyflag
	sta SAVE+8
	lda quest
	sta SAVE+9
	lda wolves
	sta SAVE+10
	lda flags
	sta SAVE+11
	lda shrine
	sta SAVE+12
	jsr save_sum
	sta SAVE+13
	rts
.endproc

; A = sum of the bytes SAVE+1 .. SAVE+12
.proc save_sum
	lda #$5A
	ldx #12
:	clc
	adc SAVE,x
	dex
	bne :-
	rts
.endproc

; C set when a valid save was loaded into the stats
.proc load_game
	lda SAVE
	cmp #$A5
	bne bad
	jsr save_sum
	cmp SAVE+13
	bne bad
	lda SAVE+1
	sta maxhp
	sta hp
	lda SAVE+2
	sta maxmp
	sta mp
	lda SAVE+3
	sta level
	lda SAVE+4
	sta xp
	lda SAVE+5
	sta gold
	lda SAVE+6
	sta lumber
	lda SAVE+7
	sta sword
	lda SAVE+8
	sta keyflag
	lda SAVE+9
	sta quest
	lda SAVE+10
	sta wolves
	lda SAVE+11
	sta flags
	lda SAVE+12
	sta shrine
	sec
	rts
bad:	clc
	rts
.endproc
