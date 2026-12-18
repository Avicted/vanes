; The world: one array in PRG-RAM (surface 96x56 blocks, then caves 64x42). A screen is a 16x14 window of it; room_buf
; holds a copy of the screen on view, and every edit goes to both.

; scr = address of the top-left block of screen (gx,gy)
.proc set_scr
	lda gy
	asl a
	tax
	lda scr_rows,x
	sta scr
	lda scr_rows+1,x
	sta scr+1
	lda gx
	asl a
	asl a
	asl a
	asl a
	clc
	adc scr
	sta scr
	bcc :+
	inc scr+1
:	rts
.endproc

scr_rows:
	.word WORLD, WORLD + 14 * SURF_W, WORLD + 28 * SURF_W, WORLD + 42 * SURF_W, 0
	.word WORLD_C, WORLD_C + 14 * CAVE_W, WORLD_C + 28 * CAVE_W

; Copies the 14 block rows of screen (gx,gy) into room_buf.
.proc load_room
	jsr set_scr
	lda scr
	sta ptr
	lda scr+1
	sta ptr+1
	ldx #0
	lda #14
	sta tmp
row:
	ldy #0
:	lda (ptr),y
	sta room_buf,x
	inx
	iny
	cpy #16
	bne :-
	lda #SURF_W
	ldy gy
	cpy #5
	bcc :+
	lda #CAVE_W
:	clc
	adc ptr
	sta ptr
	bcc :+
	inc ptr+1
:	dec tmp
	bne row
	rts
.endproc

; Unpacks world_data (one byte per run: (length-1) << 5 | block) into the world. Rendering must be off or the title up.
.proc gen_world
	lda #<world_data
	sta ptr
	lda #>world_data
	sta ptr+1
	lda #<WORLD
	sta ptr2
	lda #>WORLD
	sta ptr2+1
	ldy #0
next:
	lda (ptr),y
	sta tmp2
	and #$1F
	sta tmp
	lda tmp2
	lsr a
	lsr a
	lsr a
	lsr a
	lsr a
	tax
	inx                 ; run length 1-8
	inc ptr
	bne :+
	inc ptr+1
:	lda tmp
:	sta (ptr2),y
	inc ptr2
	bne :+
	inc ptr2+1
:	dex
	bne :--
	lda ptr2+1
	cmp #>(WORLD_C + CAVE_W * 42)
	bcc next
	lda ptr2
	cmp #<(WORLD_C + CAVE_W * 42)
	bcc next
	rts
.endproc

; Draws block rows row0 .. row0+rows-1 from the 16-wide array at ptr into nametable nt_hi, attributes included.
; Rendering must be off.
.proc draw_blocks
	ldx #63
	lda #0
:	sta attrbuf,x
	dex
	bpl :-
	lda row0
	sta my
row:
	lda #0
	sta tmp
half:
	lda my
	lsr a
	lsr a
	ora nt_hi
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
	lda row0
	clc
	adc rows
	cmp my
	beq finish
	jmp row
finish:
	lda nt_hi
	ora #$03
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

; Queues the redraw of the block at room_buf index X with id A: four tiles and its attribute quadrant.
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
	sty tmp4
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
	; attribute byte: attrbuf index = (row / 2) * 8 + column / 2, quadrant = (row & 1) * 2 + (column & 1)
	lda tmp
	and #$0F
	lsr a
	sta mx
	lda my
	lsr a
	asl a
	asl a
	asl a
	ora mx
	sta tmp3
	lda my
	and #1
	asl a
	sta mx
	lda tmp
	and #1
	ora mx
	asl a
	tax                 ; shift 0, 2, 4 or 6
	ldy mt
	lda mt_pal,y
	sta tmp2
	lda #3
	sta mx
:	cpx #0
	beq :+
	asl tmp2
	asl mx
	dex
	jmp :-
:	lda mx
	eor #$FF
	ldx tmp3
	and attrbuf,x
	ora tmp2
	sta attrbuf,x
	ldy tmp4
	sta vq_buf+14,y
	lda #$23
	sta vq_buf+12,y
	lda tmp3
	ora #$C0
	sta vq_buf+13,y
	lda vq_n
	clc
	adc #5
	sta vq_n
	rts
.endproc

; X = room_buf index, A = block id: changes the block on screen and in the world.
.proc set_block
	sta room_buf,x
	stx tmp4
	sta tmp3
	lda scr
	sta ptr
	lda scr+1
	sta ptr+1
	txa
	lsr a
	lsr a
	lsr a
	lsr a
	tay
	beq cols
	lda #SURF_W
	ldx gy
	cpx #5
	bcc :+
	lda #CAVE_W
:	sta tmp2
rowl:
	lda ptr
	clc
	adc tmp2
	sta ptr
	bcc :+
	inc ptr+1
:	dey
	bne rowl
cols:
	lda tmp4
	and #15
	clc
	adc ptr
	sta ptr
	bcc :+
	inc ptr+1
:	ldy #0
	lda tmp3
	sta (ptr),y
	ldx tmp4
	lda tmp3
	jmp patch_metatile
.endproc

; Loads, draws and populates the screen (gx,gy), saves the game. Rendering is off meanwhile.
.proc enter_room
	lda #0
	sta PPUMASK
	sta PPUCTRL
	sta vq_n
	sta mine_prog
	sta mine_on
	jsr load_room
	lda #<room_buf
	sta ptr
	lda #>room_buf
	sta ptr+1
	lda #$20
	sta nt_hi
	lda #0
	sta row0
	lda #14
	sta rows
	jsr draw_blocks
	bit PPUSTATUS
	lda #$23
	sta PPUADDR
	lda #$F8
	sta PPUADDR
	ldx #0
:	lda hud_attr,x
	sta PPUDATA
	inx
	cpx #8
	bne :-
	jsr palette_for_view
	jsr spawn_room
	lda #0
	sta atk_t
	lda ppuctrl_v
	sta PPUCTRL
	lda #%00011110
	sta PPUMASK
	jsr music_for_room
	lda #1
	sta hud_redo
	jmp save_game
.endproc

; palettes for the HUD rows: hearts and the clock in palette 2, the rest palette 3
hud_attr: .byte $FA, $FA, $FE, $FF, $FF, $FF, $FF, $FF

; Walks off the edge of the screen in direction A (0 up, 1 down, 2 left, 3 right). Nothing happens at the edge of the world.
.proc do_transition
	sta tmp4
	ldx gx
	stx ogx
	ldx gy
	stx ogy
	ldx hero_x
	stx ohx
	ldx hero_y
	stx ohy
	lda gy
	cmp #5
	bcs cave
	lda #5
	sta tmp             ; last column
	lda #0
	sta tmp2            ; first row
	lda #3
	sta tmp3            ; last row
	bne go
cave:
	lda #3
	sta tmp
	lda #5
	sta tmp2
	lda #7
	sta tmp3
go:
	lda tmp4
	beq up
	cmp #1
	beq down
	cmp #2
	beq left
	lda gx
	cmp tmp
	bcs none
	inc gx
	lda #0
	sta hero_x
	jmp enter
left:
	lda gx
	beq none
	dec gx
	lda #240
	sta hero_x
	jmp enter
up:
	lda gy
	cmp tmp2
	beq none
	dec gy
	lda #208
	sta hero_y
	jmp enter
down:
	lda gy
	cmp tmp3
	bcs none
	inc gy
	lda #0
	sta hero_y
enter:
	jsr check_dest
	bcc :+
	lda ogx                 ; the way in is blocked (a wall was dug open on one side only): stay
	sta gx
	lda ogy
	sta gy
	lda ohx
	sta hero_x
	lda ohy
	sta hero_y
	rts
:	jmp enter_room
none:	rts
.endproc

; C set when the hero's body at (hero_x,hero_y) would overlap a solid block of screen (gx,gy), judged from the world
.proc check_dest
	ldy #3
loop:
	sty rcnt
	lda hero_x
	clc
	adc corner_x,y
	sta cx
	lda hero_y
	clc
	adc corner_y,y
	sta cy
	jsr world_at
	tax
	lda mt_solid,x
	bne blocked
	ldy rcnt
	dey
	bpl loop
	clc
	rts
blocked:
	sec
	rts
.endproc

corner_x: .byte 2, 13, 2, 13
corner_y: .byte 8, 8, 15, 15

; A = the world's block of screen (gx,gy) under pixel (cx,cy)
.proc world_at
	jsr set_scr
	lda scr
	sta ptr
	lda scr+1
	sta ptr+1
	lda cy
	lsr a
	lsr a
	lsr a
	lsr a
	tay
	beq col
	lda #SURF_W
	ldx gy
	cpx #5
	bcc :+
	lda #CAVE_W
:	sta tmp2
rowl:
	lda ptr
	clc
	adc tmp2
	sta ptr
	bcc :+
	inc ptr+1
:	dey
	bne rowl
col:
	lda cx
	lsr a
	lsr a
	lsr a
	lsr a
	tay
	lda (ptr),y
	rts
.endproc

; Standing on stairs takes the hero to the other level.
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
	cmp #B_STAIRS
	bne out
	lda gy
	cmp #5
	bcs up
	lda #0
	sta gx
	lda #5
	sta gy
	lda #CAVE_ST_TX * 16
	sta hero_x
	lda #(CAVE_ST_TY + 1) * 16
	sta hero_y
	jmp enter_room
up:
	lda #SURF_ST_GX
	sta gx
	lda #SURF_ST_GY
	sta gy
	lda #SURF_ST_TX * 16
	sta hero_x
	lda #(SURF_ST_TY + 1) * 16
	sta hero_y
	jmp enter_room
out:	rts
.endproc
