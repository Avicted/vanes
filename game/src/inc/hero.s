; The hero: movement, mining, placing, eating, the sword, damage and drawing.

; One pixel step in direction A. Walking off an edge asks for a screen transition.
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
blocked:
	rts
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

; Turns to the d-pad direction without walking.
.proc face_pad
	lda pad
	and #BTN_UP
	beq :+
	lda #0
	sta hero_dir
:	lda pad
	and #BTN_DOWN
	beq :+
	lda #1
	sta hero_dir
:	lda pad
	and #BTN_LEFT
	beq :+
	lda #2
	sta hero_dir
:	lda pad
	and #BTN_RIGHT
	beq :+
	lda #3
	sta hero_dir
:	rts
.endproc

; The block next to the one the hero's body is in, in the facing direction: C set when there is one, with A = its id,
; blk_id and blk_idx set.
.proc target_cell
	lda hero_x
	clc
	adc #8
	sta cx
	lda hero_y
	clc
	adc #12
	sta cy
	lda hero_dir
	beq up
	cmp #1
	beq down
	cmp #2
	beq left
	lda cx
	clc
	adc #16
	bcs bad
	sta cx
	jmp got
left:
	lda cx
	sec
	sbc #16
	bcc bad
	sta cx
	jmp got
up:
	lda cy
	sec
	sbc #16
	bcc bad
	sta cy
	jmp got
down:
	lda cy
	clc
	adc #16
	sta cy
got:
	lda cy
	cmp #224
	bcs bad
	jsr get_cell
	sta blk_id
	sec
	rts
bad:	clc
	rts
.endproc

; Adds A of item Y to the inventory (at most 99) and selects it when nothing was selected.
.proc add_item
	clc
	adc inv,y
	cmp #100
	bcc :+
	lda #99
:	sta inv,y
	lda sel
	bne :+
	sty sel
:	lda #1
	sta hud_redo
	jmp save_game
.endproc

; A = message number, shown in the HUD for a moment
.proc set_msg
	cmp msg_id
	bne :+
	ldx msg_t
	bne out
:	sta msg_id
	lda #90
	sta msg_t
	lda #1
	sta hud_redo
out:	rts
.endproc

; Selects the next item you carry.
.proc cycle_item
	ldx sel
	ldy #NITEMS
next:
	inx
	cpx #NITEMS
	bcc :+
	ldx #1
:	lda inv,x
	bne found
	dey
	bne next
	ldx #0
found:
	stx sel
	lda #1
	sta hud_redo
	rts
.endproc

; B held with a minable block in front: C set when the frame was spent on it.
.proc do_mine
	ldx blk_id
	lda hard,x
	beq no
	lda req,x
	cmp pick
	beq ok
	bcc ok
	lda #MSG_WEAK
	jsr set_msg
	sec
	rts
ok:
	lda blk_idx
	cmp mine_idx
	beq same
	sta mine_idx
	lda #0
	sta mine_prog
same:
	lda #1
	sta mine_on
	lda pick
	sec
	adc mine_prog
	sta mine_prog
	lda frame
	and #7
	bne :+
	lda #SFX_DIG
	jsr sfx_play
:	ldx blk_id
	lda mine_prog
	cmp hard,x
	bcc done
	jsr break_block
done:	sec
	rts
no:	clc
	rts
.endproc

; The block at blk_idx (id blk_id) breaks: the drop goes to the inventory, ground is left.
.proc break_block
	ldx blk_id
	lda drop_item,x
	beq nodrop
	tay
	lda drop_n,x
	jsr add_item
nodrop:
	ldx blk_id
	lda brk_to,x
	ldy gy
	cpy #5
	bcc :+
	lda #B_CFLOOR
:	ldx blk_idx
	jsr set_block
	lda #0
	sta mine_prog
	lda #SFX_BREAK
	jmp sfx_play
.endproc

; A button: eat the selected food or place the selected block in front of the hero.
.proc use_item
	jmp start
out:	rts
start:
	ldx sel
	beq out
	lda inv,x
	beq out
	cpx #I_MEAT
	bne :+
	jmp eat2
:	cpx #I_COOKED
	bne :+
	jmp eat6
:	lda place_block,x
	beq out
	sta ax                  ; the block to place
	jsr target_cell
	bcc out
	cmp #B_WATER
	beq free
	cmp #B_STAIRS
	beq blocked
	tax
	lda mt_solid,x
	bne blocked
free:
	lda ax
	cmp #B_TORCH
	beq ok                  ; a torch never traps the hero
	lda blk_idx
	and #15
	sta tmp                 ; target column and row against the hero's body cells
	lda blk_idx
	lsr a
	lsr a
	lsr a
	lsr a
	sta tmp2
	lda hero_x
	clc
	adc #2
	lsr a
	lsr a
	lsr a
	lsr a
	sta tmp3
	lda hero_x
	clc
	adc #13
	lsr a
	lsr a
	lsr a
	lsr a
	sta tmp4
	lda tmp
	cmp tmp3
	bcc ok
	lda tmp4
	cmp tmp
	bcc ok
	lda hero_y
	clc
	adc #8
	lsr a
	lsr a
	lsr a
	lsr a
	sta tmp3
	lda hero_y
	clc
	adc #15
	lsr a
	lsr a
	lsr a
	lsr a
	sta tmp4
	lda tmp2
	cmp tmp3
	bcc ok
	lda tmp4
	cmp tmp2
	bcc ok
blocked:
	lda #MSG_BLOCKED
	jmp set_msg
ok:
	ldx blk_idx
	lda ax
	jsr set_block
	ldx sel
	dec inv,x
	jsr fix_sel
	lda #1
	sta hud_redo
	lda #SFX_PLACE
	jmp sfx_play
eat2:	lda #2
	.byte $2C
eat6:	lda #6
	sta tmp
	lda hp
	cmp maxhp
	bcc :+
	rts
:	clc
	adc tmp
	cmp maxhp
	bcc :+
	lda maxhp
:	sta hp
	dec inv,x
	jsr fix_sel
	lda #1
	sta hud_redo
	lda #SFX_HEAL
	jmp sfx_play
.endproc

.proc fix_sel
	ldx sel
	lda inv,x
	bne :+
	jsr cycle_item
:	jmp save_game
.endproc

.proc hero_update
	lda hero_inv
	beq :+
	dec hero_inv
:	lda msg_t
	beq :+
	dec msg_t
	bne :+
	lda #1
	sta hud_redo
:	lda #0
	sta mine_on
	lda hero_hurt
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
	jsr cycle_item
:	lda pad_new
	and #BTN_START
	beq :+
	jmp open_craft
:	lda pad_new
	and #BTN_A
	beq :+
	jsr use_item
:	lda pad
	and #BTN_B
	beq nob
	jsr face_pad
	jsr target_cell
	bcc swing
	jsr do_mine
	bcs warp
swing:
	lda pad_new
	and #BTN_B
	beq move
	lda #10
	sta atk_t
	lda #SFX_SWORD
	jsr sfx_play
	jmp warp
nob:
	lda #0
	sta mine_prog
move:
	jsr hero_walk
warp:
	jmp check_warp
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
	ora mine_on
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

; The cracks on the block being mined: three stages.
.proc draw_crack
	lda mine_on
	beq out
	lda mine_prog
	beq out
	ldx blk_id
	lda hard,x
	lsr a
	lsr a
	sta tmp                 ; a quarter of the way
	lda #68
	sta st
	lda mine_prog
	cmp tmp
	bcc out
	lda tmp
	asl a
	sta tmp2
	lda mine_prog
	cmp tmp2
	bcc draw
	lda #72
	sta st
	lda tmp2
	clc
	adc tmp
	sta tmp2
	lda mine_prog
	cmp tmp2
	bcc draw
	lda #76
	sta st
draw:
	lda blk_idx
	and #15
	asl a
	asl a
	asl a
	asl a
	sta sx
	lda blk_idx
	and #$F0
	sta sy
	lda #3
	sta sa
	lda #0
	sta sf
	jmp draw_meta16
out:	rts
.endproc
