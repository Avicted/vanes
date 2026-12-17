; Entities: spawning, the AI for each kind, damage, drops, drawing.

ent_pad:  .byte 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 8     ; boss hit boxes are bigger, offset from the corner
ent_hp:   .byte 0, 2, 3, 3, 0, 0, 0, 0, 0, 0, 0, 20
ent_dmg:  .byte 0, 1, 2, 0, 0, 0, 0, 0, 0, 0, 0, 3
ent_xp:   .byte 0, 1, 3, 4, 0, 0, 0, 0, 0, 0, 0, 10
; drops by enemy kind (slime, wolf, cultist), four rolls each: 6 gold, 7 wood, 8 heart
drop_tbl: .byte 6, 6, 7, 8,  7, 7, 6, 8,  6, 6, 6, 8

.proc spawn_ent
	ldx #0
:	lda e_type,x
	beq found
	inx
	cpx #NENT
	bne :-
	sec
	rts
found:
	lda sp_type
	sta e_type,x
	tay
	lda sp_x
	sta e_x,x
	lda sp_y
	sta e_y,x
	lda ent_hp,y
	sta e_hp,x
	lda sp_aux
	sta e_aux,x
	lda sp_dir
	sta e_dir,x
	lda #1
	sta e_t,x
	lda #0
	sta e_inv,x
	lda #4
	sta e_kb,x
	clc
	rts
.endproc

.proc spawn_room
	ldx #NENT - 1
	lda #0
:	sta e_type,x
	dex
	bpl :-
	lda room_id
	asl a
	tax
	lda spawn_table,x
	sta ptr
	lda spawn_table+1,x
	sta ptr+1
	ldy #0
loop:
	lda (ptr),y
	cmp #$FF
	beq done
	cmp #E_KEY
	bne :+
	lda flags
	and #F_KEY_TAKEN
	bne skip
	lda #E_KEY
:	cmp #E_BOSS
	bne :+
	lda flags
	and #F_BOSS
	bne skip
	lda #E_BOSS
:	sta sp_type
	iny
	lda (ptr),y
	asl a
	asl a
	asl a
	asl a
	sta sp_x
	iny
	lda (ptr),y
	asl a
	asl a
	asl a
	asl a
	sta sp_y
	iny
	lda (ptr),y
	sta sp_aux
	iny
	lda #1
	sta sp_dir
	sty tmp4
	jsr spawn_ent
	ldy tmp4
	jmp loop
skip:
	iny
	iny
	iny
	iny
	jmp loop
done:	rts
.endproc

; X = slot, A = direction. One pixel if the way is free and stays inside the playfield. C set when moved.
.proc ent_step
	cmp #4
	bcs no
	sta tmp4
	lda e_x,x
	sta px
	lda e_y,x
	sta py
	lda tmp4
	beq up
	cmp #1
	beq down
	cmp #2
	beq left
	inc px
	jmp go
left:	dec px
	jmp go
up:	dec py
	jmp go
down:	inc py
go:
	lda px
	cmp #8
	bcc no
	cmp #233
	bcs no
	lda py
	cmp #8
	bcc no
	cmp #201
	bcs no
	stx ent_j
	jsr box_free
	ldx ent_j
	cmp #0
	bne no
	lda px
	sta e_x,x
	lda py
	sta e_y,x
	sec
	rts
no:	clc
	rts
.endproc

; Pickup bookkeeping.
.proc add_gold
	clc
	adc gold
	cmp #100
	bcc :+
	lda #99
:	sta gold
	lda #1
	sta hud_redo
	rts
.endproc

.proc add_wood
	clc
	adc lumber
	cmp #100
	bcc :+
	lda #99
:	sta lumber
	lda #1
	sta hud_redo
	rts
.endproc

.proc give_xp
	clc
	adc xp
	sta xp
again:
	lda level
	cmp #9
	bcs out
	asl a
	asl a
	clc
	adc #2
	sta tmp
	lda xp
	cmp tmp
	bcc out
	sbc tmp
	sta xp
	inc level
	inc maxhp
	inc maxhp
	inc maxmp
	lda maxhp
	sta hp
	lda maxmp
	sta mp
	lda #120
	sta lvlup_t
	lda #SFX_LEVEL
	jsr sfx_play
	jmp again
out:
	lda #1
	sta hud_redo
	rts
.endproc

; X = slot, A = damage, tmp4 = knock-back direction.
.proc damage_enemy
	sta tmp
	lda e_hp,x
	sec
	sbc tmp
	beq dead
	bcc dead
	sta e_hp,x
	lda #16
	sta e_inv,x
	lda tmp4
	sta e_kb,x
	lda #SFX_HIT
	jsr sfx_play
	rts
dead:
	; fall through
.endproc

.proc kill_enemy
	stx ent_j
	lda e_type,x
	sta tmp4
	tay
	lda e_x,x
	sta sp_x
	lda e_y,x
	sta sp_y
	lda #0
	sta e_type,x
	lda #SFX_KILL
	jsr sfx_play
	ldy tmp4
	cpy #E_WOLF
	bne :+
	lda wolves
	cmp #99
	bcs :+
	inc wolves
:	cpy #E_BOSS
	bne :+
	lda flags
	ora #F_BOSS
	sta flags
	lda #E_HEART
	bne drop
:	jsr rand
	and #3
	sta tmp
	dey
	tya
	asl a
	asl a
	ora tmp
	tax
	lda drop_tbl,x
drop:
	sta sp_type
	lda #0
	sta sp_aux
	sta sp_dir
	jsr spawn_ent
	bcs :+
	lda #255
	sta e_t,x
:	ldy tmp4
	lda ent_xp,y
	jsr give_xp
	ldx ent_j
	lda tmp4
	cmp #E_BOSS
	bne out
	lda #MSG_BOSS
	jmp show_message
out:	rts
.endproc

.proc ents_update
	lda #0
	sta ent_i
loop:
	ldx ent_i
	lda e_type,x
	beq next
	jsr dispatch
next:
	inc ent_i
	lda ent_i
	cmp #NENT
	bne loop
	rts
dispatch:
	tay
	lda ent_jh,y
	pha
	lda ent_jl,y
	pha
	rts
.endproc

.proc h_none
	rts
.endproc

ent_jl: .lobytes h_none-1, h_slime-1, h_wolf-1, h_cult-1, h_bolt-1, h_ebolt-1, h_pick-1, h_pick-1, h_pick-1, h_key-1, h_none-1, h_boss-1
ent_jh: .hibytes h_none-1, h_slime-1, h_wolf-1, h_cult-1, h_bolt-1, h_ebolt-1, h_pick-1, h_pick-1, h_pick-1, h_key-1, h_none-1, h_boss-1

; X = slot. Sets ax,ay (hero) and bx,by,thr from the entity (boss boxes are bigger).
.proc set_ab
	lda hero_x
	sta ax
	lda hero_y
	sta ay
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
	adc #12
	sta thr
	rts
.endproc

; Hurt frames, knock-back and contact damage. C set when the enemy is stunned and must not act.
.proc enemy_pre
	lda e_inv,x
	beq active
	sec
	sbc #1
	sta e_inv,x
	cmp #8
	bcc stunned
	ldy e_type,x
	cpy #E_BOSS
	beq stunned
	lda e_kb,x
	jsr ent_step
	ldx ent_i
	lda e_kb,x
	jsr ent_step
	ldx ent_i
stunned:
	sec
	rts
active:
	lda hero_inv
	bne ok
	jsr set_ab
	jsr hit
	bcc ok
	ldx ent_i
	ldy e_type,x
	lda ent_dmg,y
	jsr hurt_hero       ; bx,by are the enemy
ok:
	ldx ent_i
	clc
	rts
.endproc

; slime and cultist wander: X = slot, A = move every n frames minus one
.proc wander
	sta tmp3
	dec e_t,x
	bne move
	jsr rand
	and #3
	sta e_dir,x
	jsr rand
	and #$1F
	clc
	adc #24
	sta e_t,x
move:
	lda frame
	and tmp3
	bne out
	lda e_dir,x
	jsr ent_step
out:	ldx ent_i
	rts
.endproc

.proc h_slime
	jsr enemy_pre
	bcs out
	lda #1
	jmp wander
out:	rts
.endproc

.proc h_wolf
	jsr enemy_pre
	bcs out
	lda e_aux,x
	cmp #1
	beq charge
	cmp #2
	beq rest
	dec e_t,x
	bne move
	lda e_x,x
	sta bx
	lda e_y,x
	sta by
	jsr dir_to_hero
	ldx ent_i
	bcc roam
	lda tmp4
	sta e_dir,x
	lda #1
	sta e_aux,x
	lda #28
	sta e_t,x
	rts
roam:
	jsr rand
	and #3
	sta e_dir,x
	jsr rand
	and #$1F
	clc
	adc #20
	sta e_t,x
move:
	lda frame
	and #1
	bne out
	lda e_dir,x
	jsr ent_step
	rts
charge:
	dec e_t,x
	bne run
	lda #2
	sta e_aux,x
	lda #40
	sta e_t,x
	rts
run:
	lda e_dir,x
	jsr ent_step
	ldx ent_i
	lda e_dir,x
	jsr ent_step
	rts
rest:
	dec e_t,x
	bne out
	lda #0
	sta e_aux,x
	lda #1
	sta e_t,x
out:	rts
.endproc

.proc h_cult
	jsr enemy_pre
	bcs out
	inc e_aux,x
	lda e_aux,x
	cmp #110
	bcc walk
	lda #0
	sta e_aux,x
	lda e_x,x
	sta bx
	sta sp_x
	lda e_y,x
	sta by
	sta sp_y
	jsr dir_to_hero
	bcc walk
	lda tmp4
	sta sp_dir
	lda #E_EBOLT
	sta sp_type
	lda #0
	sta sp_aux
	jsr spawn_ent
	lda #SFX_FIRE
	jsr sfx_play
walk:
	ldx ent_i
	lda #3
	jmp wander
out:	rts
.endproc

; moves entity X by n pixels along its direction: A = pixels. C set when it left the field.
.proc bolt_move
	sta tmp3
loop:
	lda e_dir,x
	beq up
	cmp #1
	beq down
	cmp #2
	beq left
	inc e_x,x
	jmp chk
left:	dec e_x,x
	jmp chk
up:	dec e_y,x
	jmp chk
down:	inc e_y,x
chk:
	dec tmp3
	bne loop
	lda e_x,x
	cmp #8
	bcc gone
	cmp #245
	bcs gone
	lda e_y,x
	cmp #8
	bcc gone
	cmp #209
	bcs gone
	clc
	rts
gone:	sec
	rts
.endproc

; true (Z clear) when the bolt of slot X sits in a solid cell
.proc bolt_solid
	lda e_x,x
	clc
	adc #4
	sta cx
	lda e_y,x
	clc
	adc #4
	sta cy
	jmp solid_at
.endproc

.proc h_bolt
	lda #3
	jsr bolt_move
	bcs gone
	jsr bolt_solid
	bne gone
	ldx ent_i
	ldy #0
scan:
	sty ent_j
	lda e_type,y
	cmp #E_SLIME
	bcc next
	cmp #E_BOLT
	bcc enemy
	cmp #E_BOSS
	bne next
enemy:
	lda e_inv,y
	bne next
	tya
	tax
	jsr set_ab          ; thr, bx, by for the enemy
	ldx ent_i
	lda e_x,x
	sec
	sbc #4
	sta ax
	lda e_y,x
	sec
	sbc #4
	sta ay
	jsr hit
	bcc next
	ldx ent_j
	ldy ent_i
	lda e_dir,y
	sta tmp4
	lda #2
	jsr damage_enemy
	ldx ent_i
	lda #0
	sta e_type,x
	rts
next:
	ldy ent_j
	iny
	cpy #NENT
	bne scan
	rts
gone:
	ldx ent_i
	lda #0
	sta e_type,x
	rts
.endproc

.proc h_ebolt
	lda #2
	jsr bolt_move
	bcs gone
	jsr bolt_solid
	bne gone
	ldx ent_i
	lda hero_inv
	bne out
	lda hero_x
	sta ax
	lda hero_y
	sta ay
	lda e_x,x
	sec
	sbc #4
	sta bx
	lda e_y,x
	sec
	sbc #4
	sta by
	lda #12
	sta thr
	jsr hit
	bcc out
	lda #1
	jsr hurt_hero
gone:
	ldx ent_i
	lda #0
	sta e_type,x
out:	rts
.endproc

.proc h_pick
	lda frame
	and #3
	bne :+
	dec e_t,x
	beq gone
:	lda hero_x
	sta ax
	lda hero_y
	sta ay
	lda e_x,x
	sta bx
	lda e_y,x
	sta by
	lda #12
	sta thr
	jsr hit
	bcc out
	ldx ent_i
	lda e_type,x
	cmp #E_GOLD
	bne :+
	lda #2
	jsr add_gold
	jmp got
:	cmp #E_WOOD
	bne :+
	lda #1
	jsr add_wood
	jmp got
:	lda hp
	clc
	adc #2
	cmp maxhp
	bcc :+
	lda maxhp
:	sta hp
	lda #1
	sta hud_redo
got:
	lda #SFX_PICK
	jsr sfx_play
gone:
	ldx ent_i
	lda #0
	sta e_type,x
out:	rts
.endproc

.proc h_key
	lda hero_x
	sta ax
	lda hero_y
	sta ay
	lda e_x,x
	sta bx
	lda e_y,x
	sta by
	lda #12
	sta thr
	jsr hit
	bcc out
	ldx ent_i
	lda #0
	sta e_type,x
	lda #1
	sta keyflag
	lda flags
	ora #F_KEY_TAKEN
	sta flags
	lda #MSG_KEY
	jmp show_message
out:	rts
.endproc

.proc h_boss
	jsr enemy_pre
	bcc :+
	rts
:	lda e_hp,x
	cmp #11
	bcs slow
	lda #2
	.byte $2C
slow:	lda #1
	sta tmp3            ; pixels per frame
	lda frame
	and #1
	beq :+
	lda tmp3
	cmp #1
	beq still
:	; follow the hero horizontally
	lda hero_x
	sec
	sbc #8
	cmp e_x,x
	beq still
	bcc left
	lda e_x,x
	cmp #208
	bcs still
	inc e_x,x
	jmp still
left:	lda e_x,x
	cmp #24
	bcc still
	dec e_x,x
still:
	; bob up and down
	lda e_dir,x
	bne goup
	lda frame
	and #1
	bne :+
	inc e_y,x
:	lda e_y,x
	cmp #100
	bcc :+
	lda #1
	sta e_dir,x
:	jmp shoot
goup:
	lda frame
	and #1
	bne :+
	dec e_y,x
:	lda e_y,x
	cmp #40
	bcs shoot
	lda #0
	sta e_dir,x
shoot:
	inc e_aux,x
	lda e_aux,x
	ldy e_hp,x
	cpy #11
	bcs :+
	cmp #55
	jmp :++
:	cmp #90
:	bcc out
	lda #0
	sta e_aux,x
	lda #E_EBOLT
	sta sp_type
	lda #0
	sta sp_aux
	lda #1
	sta sp_dir
	lda e_y,x
	clc
	adc #28
	sta sp_y
	lda e_x,x
	clc
	adc #12
	sta sp_x
	jsr spawn_ent
	ldx ent_i
	lda e_hp,x
	cmp #11
	bcs sfx
	lda e_x,x
	sta sp_x
	lda #E_EBOLT
	sta sp_type
	lda e_y,x
	clc
	adc #28
	sta sp_y
	jsr spawn_ent
	ldx ent_i
	lda e_x,x
	clc
	adc #24
	sta sp_x
	lda #E_EBOLT
	sta sp_type
	jsr spawn_ent
sfx:
	lda #SFX_FIRE
	jsr sfx_play
out:	rts
.endproc

; --- drawing ---

.proc render
	lda #0
	sta oam_pos
	jsr draw_hero
	; entities, starting from a rotating slot so crowded scanlines flicker evenly
	lda rot
	clc
	adc #5
	cmp #NENT
	bcc :+
	sec
	sbc #NENT
:	sta rot
	tax
	lda #NENT
	sta rcnt
loop:
	stx ent_i
	lda e_type,x
	beq next
	jsr draw_ent
next:
	ldx ent_i
	inx
	cpx #NENT
	bcc :+
	ldx #0
:	dec rcnt
	bne loop
	; hide what is left
	ldx oam_pos
	lda #$FF
:	cpx #0
	beq out
	sta oam,x
	inx
	inx
	inx
	inx
	bne :-
out:	rts
.endproc

; X = slot
.proc draw_ent
	lda e_x,x
	sta sx
	lda e_y,x
	sta sy
	lda e_type,x
	cmp #E_BOLT
	bcs notbody
	; slime, wolf, cultist
	lda e_inv,x
	and #2
	beq :+
	rts
:	lda e_type,x
	cmp #E_SLIME
	bne :+
	lda frame
	lsr a
	lsr a
	lsr a
	lsr a
	and #1
	asl a
	asl a
	clc
	adc #24
	sta st
	lda #1
	jmp body
:	cmp #E_WOLF
	bne cult
	lda frame
	lsr a
	lsr a
	lsr a
	and #1
	asl a
	asl a
	clc
	adc #32
	sta st
	lda #3
	sta sa
	lda #0
	sta sf
	lda e_dir,x
	cmp #3
	bne :+
	inc sf
:	jmp draw_meta16
cult:
	lda #40
	sta st
	lda #2
	sta sa
	lda frame
	lsr a
	lsr a
	lsr a
	lsr a
	and #1
	sta sf
	jmp draw_meta16
body:
	sta sa
	lda #0
	sta sf
	jmp draw_meta16
notbody:
	cmp #E_GOLD
	bcs notbolt
	ldy #0
	cmp #E_EBOLT
	bne :+
	ldy #2
:	sty sa
	lda frame
	lsr a
	lsr a
	and #1
	clc
	adc #20
	sta st
	jmp draw_spr8
notbolt:
	cmp #E_NPC
	bcs notitem
	cmp #E_KEY
	beq show
	lda e_t,x
	cmp #50
	bcs show
	lda frame
	and #4
	bne nope
show:
	lda e_type,x
	sec
	sbc #E_GOLD
	clc
	adc #56
	sta st
	lda #0
	sta sa
	lda sx
	clc
	adc #4
	sta sx
	lda sy
	clc
	adc #4
	sta sy
	jmp draw_spr8
notitem:
	cmp #E_NPC
	bne boss
	lda e_aux,x
	tay
	lda npc_pal,y
	sta sa
	lda #0
	sta st
	sta sf
	jmp draw_meta16
boss:
	lda #2
	sta sa
	lda #48
	sta st
	lda #0
	sta sf
	lda e_inv,x
	and #2
	bne nope
	jsr draw_meta16
	lda sx
	clc
	adc #16
	sta sx
	inc sf
	jsr draw_meta16
	lda sy
	clc
	adc #16
	sta sy
	lda #52
	sta st
	jsr draw_meta16
	lda sx
	sec
	sbc #16
	sta sx
	lda #0
	sta sf
	jmp draw_meta16
nope:	rts
.endproc

npc_pal: .byte 3, 2, 1
