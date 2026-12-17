; Rooms: decoding, drawing, collision lookups, edge transitions, warps, doors.

; Decodes room number A (count, id pairs ended by a 0 count) into room_buf.
.proc load_room
	asl a
	tax
	lda room_table,x
	sta ptr
	lda room_table+1,x
	sta ptr+1
	ldx #0
	ldy #0
next:
	lda (ptr),y
	beq done
	sta tmp
	iny
	lda (ptr),y
	iny
:	sta room_buf,x
	inx
	dec tmp
	bne :-
	jmp next
done:
	rts
.endproc

; Draws the 16x14 metatile room into nametable 0; attributes from the metatile palettes (the status bar rows get palette 3).
.proc draw_background
	ldx #63
	lda #0
:	sta attrbuf,x
	dex
	bpl :-
	ldx #8
	lda #$FF
:	sta attrbuf+55,x
	dex
	bne :-
	lda #<room_buf
	sta ptr
	lda #>room_buf
	sta ptr+1
	lda #0
	sta my
row:
	lda #0
	sta tmp
half:
	lda my
	lsr a
	lsr a
	sta mt
	lda my
	asl a
	asl a
	asl a
	asl a
	asl a
	asl a
	ldx tmp
	beq :+
	ora #32
:	pha
	lda mt
	ora #$20
	bit PPUSTATUS
	sta PPUADDR
	pla
	sta PPUADDR
	ldy #0
	sty mx
col:
	ldy mx
	lda (ptr),y
	tax
	lda tmp
	bne bottom
	lda mt_tl,x
	sta PPUDATA
	lda mt_tr,x
	sta PPUDATA
	jmp next
bottom:
	lda mt_bl,x
	sta PPUDATA
	lda mt_br,x
	sta PPUDATA
next:
	inc mx
	lda mx
	cmp #16
	bne col
	inc tmp
	lda tmp
	cmp #2
	beq rowdone
	jmp half
rowdone:
	jsr attr_row
	clc
	lda ptr
	adc #16
	sta ptr
	bcc :+
	inc ptr+1
:	inc my
	lda my
	cmp #14
	beq finish
	jmp row
finish:
	lda #$23
	sta PPUADDR
	lda #$C0
	sta PPUADDR
	ldx #0
:	lda attrbuf,x
	sta PPUDATA
	inx
	cpx #64
	bne :-
	rts
.endproc

; Merges the palettes of the current map row (ptr, my) into attrbuf.
.proc attr_row
	lda my
	and #$FE
	asl a
	asl a
	sta mt
	ldy #0
loop:
	lda (ptr),y
	tax
	lda mt_pal,x
	sta tmp
	lda my
	and #1
	asl a
	sta mx
	tya
	and #1
	ora mx
	asl a
	tax
	lda tmp
:	cpx #0
	beq :+
	asl a
	dex
	jmp :-
:	sta tmp
	tya
	lsr a
	clc
	adc mt
	tax
	lda attrbuf,x
	ora tmp
	sta attrbuf,x
	iny
	cpy #16
	bne loop
	rts
.endproc

; Metatile id under pixel (cx,cy) in A.
.proc get_cell
	lda cy
	and #$F0
	sta tmp
	lda cx
	lsr a
	lsr a
	lsr a
	lsr a
	ora tmp
	tax
	stx blk_idx
	lda room_buf,x
	rts
.endproc

; Z clear when the cell under (cx,cy) is solid; remembers which cell in blk_id/blk_idx.
.proc solid_at
	jsr get_cell
	sta blk_id
	tax
	lda mt_solid,x
	rts
.endproc

; A = 0 when a hero-sized body at (px,py) overlaps no solid cell.
.proc box_free
	lda px
	clc
	adc #2
	sta cx
	lda py
	clc
	adc #8
	sta cy
	jsr solid_at
	bne blocked
	lda py
	clc
	adc #15
	sta cy
	jsr solid_at
	bne blocked
	lda px
	clc
	adc #13
	sta cx
	jsr solid_at
	bne blocked
	lda py
	clc
	adc #8
	sta cy
	jsr solid_at
	bne blocked
	lda #0
	rts
blocked:
	lda #1
	rts
.endproc

; Queues a redraw of the metatile at room_buf index X with id A (four tile patches).
.proc patch_metatile
	sta mt
	stx tmp
	txa
	lsr a
	lsr a
	lsr a
	lsr a
	sta my              ; row
	lda tmp
	and #$0F
	asl a
	sta mx              ; column * 2
	lda my
	and #3
	lsr a
	ror a
	ror a
	ora mx
	sta tmp2            ; low byte of the top-left address
	lda my
	lsr a
	lsr a
	ora #$20
	sta tmp3            ; high byte
	ldx mt
	lda vq_n
	clc
	adc vq_n
	adc vq_n            ; *3
	tay
	lda tmp3
	sta vq_buf,y
	sta vq_buf+3,y
	sta vq_buf+6,y
	sta vq_buf+9,y
	lda tmp2
	sta vq_buf+1,y
	clc
	adc #1
	sta vq_buf+4,y
	lda tmp2
	clc
	adc #32
	sta vq_buf+7,y
	adc #1
	sta vq_buf+10,y
	lda mt_tl,x
	sta vq_buf+2,y
	lda mt_tr,x
	sta vq_buf+5,y
	lda mt_bl,x
	sta vq_buf+8,y
	lda mt_br,x
	sta vq_buf+11,y
	lda vq_n
	clc
	adc #4
	sta vq_n
	rts
.endproc

; Unlocks the locked door cell hit last when the hero carries the key.
.proc try_unlock
	lda keyflag
	beq out
	lda room_id
	cmp #LOCK_ROOM
	bne out
	ldx blk_idx
	cpx #LOCK_IDX
	bne out
	lda #0
	sta keyflag
	lda flags
	ora #F_DOOR
	sta flags
	lda #7
	sta room_buf,x
	jsr patch_metatile
	lda #1
	sta hud_redo
	lda #SFX_OPEN
	jsr sfx_play
out:	rts
.endproc

; Loads, draws and populates room A. Rendering is off meanwhile.
.proc enter_room
	sta room_id
	asl a
	tax
	lda room_pos,x
	sta gx
	lda room_pos+1,x
	sta gy
	lda #0
	sta PPUMASK
	sta PPUCTRL
	sta vq_n
	lda room_id
	jsr load_room
	lda flags
	and #F_DOOR
	beq :+
	lda room_id
	cmp #LOCK_ROOM
	bne :+
	lda #7
	sta room_buf+LOCK_IDX
:	jsr draw_background
	jsr spawn_room
	lda #0
	sta atk_t
	lda ppuctrl_v
	sta PPUCTRL
	lda #%00011110
	sta PPUMASK
	jsr music_for_room
	rts
.endproc

; Walks off the edge of the room in direction A (0 up, 1 down, 2 left, 3 right).
.proc do_transition
	sta tmp4
	lda gy
	asl a
	asl a
	asl a
	clc
	adc gx
	tax
	lda tmp4
	beq up
	cmp #1
	beq down
	cmp #2
	beq left
	inx
	jmp look
left:	dex
	jmp look
up:	txa
	sec
	sbc #8
	tax
	jmp look
down:	txa
	clc
	adc #8
	tax
look:
	lda world_grid,x
	beq none
	sec
	sbc #1
	pha
	lda tmp4
	beq @u
	cmp #1
	beq @d
	cmp #2
	beq @l
	lda #0
	sta hero_x
	jmp enter
@l:	lda #240
	sta hero_x
	jmp enter
@u:	lda #208
	sta hero_y
	jmp enter
@d:	lda #0
	sta hero_y
enter:
	pla
	jsr enter_room
none:	rts
.endproc

; Standing on a door cell takes the hero through the room's warp.
.proc check_warp
	lda hero_x
	clc
	adc #8
	sta cx
	lda hero_y
	clc
	adc #12
	sta cy
	jsr get_cell
	cmp #7
	bne out
	lda room_id
	asl a
	clc
	adc room_id
	tax
	lda warp_table,x
	cmp #$FF
	beq out
	pha
	lda warp_table+1,x
	asl a
	asl a
	asl a
	asl a
	sta hero_x
	lda warp_table+2,x
	asl a
	asl a
	asl a
	asl a
	sta hero_y
	pla
	jsr enter_room
out:	rts
.endproc
