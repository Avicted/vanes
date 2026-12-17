; The hero: movement, sword, fire bolt, heal, damage and drawing.

; One pixel step in direction A. Walking off an edge asks for a room transition.
.proc hero_step
	sta tmp4
	lda hero_x
	sta px
	lda hero_y
	sta py
	lda tmp4
	beq up
	cmp #1
	beq down
	cmp #2
	beq left
	lda hero_x
	cmp #240
	bcs edge
	inc px
	jmp try
left:	lda hero_x
	beq edge
	dec px
	jmp try
up:	lda hero_y
	beq edge
	dec py
	jmp try
down:	lda hero_y
	cmp #208
	bcs edge
	inc py
try:
	jsr box_free
	bne blocked
	lda px
	sta hero_x
	lda py
	sta hero_y
	rts
blocked:
	lda blk_id
	cmp #8
	bne :+
	jsr try_unlock
:	rts
edge:
	lda tmp4
	jmp do_transition
.endproc

.proc hero_walk
	lda pad
	and #$0F
	bne :+
	rts
:	inc hero_anim
	ldy #1
	lda frame
	and #1
	bne :+
	iny
:	sty walkc
loop:
	lda pad
	and #BTN_UP
	beq :+
	lda #0
	sta hero_dir
	jsr hero_step
:	lda pad
	and #BTN_DOWN
	beq :+
	lda #1
	sta hero_dir
	jsr hero_step
:	lda pad
	and #BTN_LEFT
	beq :+
	lda #2
	sta hero_dir
	jsr hero_step
:	lda pad
	and #BTN_RIGHT
	beq :+
	lda #3
	sta hero_dir
	jsr hero_step
:	dec walkc
	bne loop
	rts
.endproc

.proc hero_update
	lda hero_inv
	beq :+
	dec hero_inv
:	lda lvlup_t
	beq :+
	dec lvlup_t
	bne :+
	lda #1
	sta hud_redo
:	lda frame
	and #$3F
	bne :+
	lda mp
	cmp maxmp
	bcs :+
	inc mp
	lda #1
	sta hud_redo
:	lda hero_hurt
	beq free
	dec hero_hurt
	lda hero_kb
	jsr hero_step
	lda hero_kb
	jsr hero_step
	jmp warp
free:
	lda atk_t
	beq noatk
	dec atk_t
	jsr sword_hits
	jmp warp
noatk:
	lda pad_new
	and #BTN_SELECT
	beq :+
	jmp open_status
:	lda pad_new
	and #BTN_START
	beq :+
	jsr cast_heal
:	lda pad_new
	and #(BTN_A | BTN_B)
	beq move
	jsr try_talk
	bcs out
	lda pad_new
	and #BTN_B
	beq :+
	lda #10
	sta atk_t
	lda #SFX_SWORD
	jsr sfx_play
:	lda pad_new
	and #BTN_A
	beq move
	jsr cast_fire
move:
	jsr hero_walk
warp:
	jsr check_warp
out:	rts
.endproc

; Sword box in front of the hero, against every living enemy.
.proc sword_hits
	lda hero_x
	sta ax
	lda hero_y
	sta ay
	lda hero_dir
	bne :+
	lda ay
	sec
	sbc #12
	sta ay
	jmp scan
:	cmp #1
	bne :+
	lda ay
	clc
	adc #12
	sta ay
	jmp scan
:	cmp #2
	bne :+
	lda ax
	sec
	sbc #12
	sta ax
	jmp scan
:	lda ax
	clc
	adc #12
	sta ax
scan:
	ldx #0
loop:
	stx ent_j
	lda e_type,x
	cmp #E_SLIME
	bcc next
	cmp #E_BOLT
	bcc enemy
	cmp #E_BOSS
	bne next
enemy:
	lda e_inv,x
	bne next
	ldy e_type,x
	lda ent_pad,y
	pha
	clc
	adc e_x,x
	sta bx
	pla
	pha
	clc
	adc e_y,x
	sta by
	pla
	clc
	adc #14
	sta thr
	jsr hit
	bcc next
	ldx ent_j
	lda hero_dir
	sta tmp4
	lda sword
	clc
	adc #1
	jsr damage_enemy
next:
	ldx ent_j
	inx
	cpx #NENT
	bne loop
	rts
.endproc

.proc cast_fire
	lda mp
	cmp #2
	bcc out
	lda hero_x
	clc
	adc #4
	sta sp_x
	lda hero_y
	clc
	adc #4
	sta sp_y
	lda hero_dir
	sta sp_dir
	lda #E_BOLT
	sta sp_type
	jsr spawn_ent
	bcs out
	dec mp
	dec mp
	lda #1
	sta hud_redo
	lda #SFX_FIRE
	jsr sfx_play
out:	rts
.endproc

.proc cast_heal
	lda flags
	and #F_HEAL
	beq out
	lda mp
	cmp #4
	bcc out
	lda hp
	cmp maxhp
	bcs out
	lda mp
	sec
	sbc #4
	sta mp
	lda hp
	clc
	adc #6
	cmp maxhp
	bcc :+
	lda maxhp
:	sta hp
	lda #1
	sta hud_redo
	lda #SFX_HEAL
	jsr sfx_play
out:	rts
.endproc

; A = damage, (bx,by) = where it came from. Knocks the hero back and starts the invulnerability frames.
.proc hurt_hero
	sta tmp
	lda hero_inv
	bne out
	lda hp
	sec
	sbc tmp
	bcs :+
	lda #0
:	sta hp
	lda #60
	sta hero_inv
	lda #8
	sta hero_hurt
	jsr dir_to_hero     ; direction from the source towards the hero
	lda tmp4
	sta hero_kb
	lda #1
	sta hud_redo
	lda #SFX_HURT
	jsr sfx_play
	lda hp
	bne out
	jmp game_over
out:	rts
.endproc

; --- drawing ---

; 16x16 metasprite: sx, sy, base tile st, attribute sa, sf non-zero = mirrored
.proc draw_meta16
	ldx oam_pos
	lda sa
	ldy sf
	beq :+
	ora #$40
:	sta oam+2,x
	sta oam+6,x
	sta oam+10,x
	sta oam+14,x
	lda sy
	sta oam,x
	sta oam+4,x
	clc
	adc #8
	sta oam+8,x
	sta oam+12,x
	lda sx
	sta oam+3,x
	sta oam+11,x
	clc
	adc #8
	sta oam+7,x
	sta oam+15,x
	lda sf
	bne flip
	lda st
	sta oam+1,x
	clc
	adc #1
	sta oam+5,x
	adc #1
	sta oam+9,x
	adc #1
	sta oam+13,x
	jmp fin
flip:
	lda st
	sta oam+5,x
	clc
	adc #1
	sta oam+1,x
	adc #1
	sta oam+13,x
	adc #1
	sta oam+9,x
fin:
	txa
	clc
	adc #16
	sta oam_pos
	rts
.endproc

; one 8x8 sprite: sx, sy, st, sa
.proc draw_spr8
	ldx oam_pos
	lda sy
	sta oam,x
	lda st
	sta oam+1,x
	lda sa
	sta oam+2,x
	lda sx
	sta oam+3,x
	inx
	inx
	inx
	inx
	stx oam_pos
	rts
.endproc

.proc draw_hero
	lda hero_inv
	and #4
	beq :+
	rts
:	lda hero_x
	sta sx
	lda hero_y
	sta sy
	lda #0
	sta sa
	sta sf
	lda hero_anim
	lsr a
	lsr a
	lsr a
	and #1
	sta tmp             ; walking frame
	lda hero_dir
	beq up
	cmp #1
	beq down
	cmp #2
	beq left
	lda #1
	sta sf              ; right = mirrored left
left:
	lda tmp
	asl a
	asl a
	clc
	adc #8
	sta st
	jmp meta
up:	lda #4
	.byte $2C
down:	lda #0
	sta st
	lda tmp
	sta sf              ; legs swap by mirroring
meta:	jsr draw_meta16
	lda atk_t
	bne sw
out:	rts
sw:
; sword, 2 sprites in front of the hero
	lda hero_dir
	bne :+
	lda hero_x
	clc
	adc #4
	sta sx
	lda hero_y
	sec
	sbc #12
	sta sy
	lda #16
	sta st
	lda #3
	sta sa
	jsr draw_spr8
	lda sy
	clc
	adc #8
	sta sy
	lda #17
	sta st
	jmp draw_spr8
:	cmp #1
	bne :+
	lda hero_x
	clc
	adc #4
	sta sx
	lda hero_y
	clc
	adc #12
	sta sy
	lda #17
	sta st
	lda #3 | $80
	sta sa
	jsr draw_spr8
	lda sy
	clc
	adc #8
	sta sy
	lda #16
	sta st
	jmp draw_spr8
:	cmp #2
	bne right
	lda hero_x
	sec
	sbc #12
	sta sx
	lda hero_y
	clc
	adc #4
	sta sy
	lda #18
	sta st
	lda #3
	sta sa
	jsr draw_spr8
	lda sx
	clc
	adc #8
	sta sx
	lda #19
	sta st
	jmp draw_spr8
right:
	lda hero_x
	clc
	adc #12
	sta sx
	lda hero_y
	clc
	adc #4
	sta sy
	lda #19
	sta st
	lda #3 | $40
	sta sa
	jsr draw_spr8
	lda sx
	clc
	adc #8
	sta sx
	lda #18
	jmp :+
:	sta st
	jmp draw_spr8
.endproc
