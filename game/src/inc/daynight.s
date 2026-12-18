; The day/night clock, the palettes that go with it, and where creatures appear.

; frames per phase: day, dusk, night, dawn
ph_len_lo: .byte <7200, <600, <3000, <600
ph_len_hi: .byte >7200, >600, >3000, >600

.proc clock_tick
	inc clock
	bne :+
	inc clock+1
:	ldx phase
	lda clock+1
	cmp ph_len_hi,x
	bcc out
	bne next
	lda clock
	cmp ph_len_lo,x
	bcc out
next:
	lda #0
	sta clock
	sta clock+1
	inx
	cpx #4
	bne :+
	ldx #0
	lda days
	cmp #99
	bcs :+
	inc days
:	stx phase
	lda #1
	sta hud_redo
	cpx #0
	bne :+
	jsr dawn_cleanup
:	jmp music_for_room
out:	rts
.endproc

; Night creatures are gone with the sun (on the surface).
.proc dawn_cleanup
	lda gy
	cmp #5
	bcs out
	ldx #NENT - 1
:	lda e_type,x
	cmp #E_WOLF
	bne :+
	lda #0
	sta e_type,x
:	dex
	bpl :--
out:	rts
.endproc

; The palette set for what is on view: caves always use the day set.
.proc palette_for_view
	lda gy
	cmp #5
	bcs day
	ldx phase
	cpx #3
	bne :+
	ldx #1
:	txa
	jmp set_palette
day:	lda #0
.endproc

; A = palette set (0 day, 1 dusk, 2 night): copies it for the NMI
.proc set_palette
	cmp pal_shown
	beq out
	sta pal_shown
	asl a
	asl a
	asl a
	asl a
	tax
	ldy #0
:	lda pal_sets,x
	sta pal_buf,y
	inx
	iny
	cpy #16
	bne :-
	lda #1
	sta pal_dirty
out:	rts
.endproc

pal_sets:
	.byte $0F, $09, $19, $29,  $0F, $02, $12, $32,  $0F, $06, $17, $37,  $0F, $00, $10, $30
	.byte $0F, $08, $18, $28,  $0F, $02, $11, $21,  $0F, $06, $16, $27,  $0F, $00, $10, $20
	.byte $0F, $01, $0B, $1B,  $0F, $01, $02, $21,  $0F, $06, $08, $27,  $0F, $0F, $00, $20

; C set when block A lies within thr cells (both axes) of cell (tmp,tmp2) on the screen
.proc near_block
	sta tmp4
	ldx #0
loop:
	lda room_buf,x
	cmp tmp4
	bne next
	txa
	and #15
	sec
	sbc tmp
	bcs :+
	eor #$FF
	adc #1
:	cmp thr
	bcs next
	txa
	lsr a
	lsr a
	lsr a
	lsr a
	sec
	sbc tmp2
	bcs :+
	eor #$FF
	adc #1
:	cmp thr
	bcs next
	sec
	rts
next:
	inx
	cpx #224
	bne loop
	clc
	rts
.endproc

; sp_x, sp_y = a random open cell of the screen, away from the hero and from torches. C set when found.
.proc rand_cell
	lda #40
	sta mx
again:
	jsr rand
	and #15
	sta tmp
	jsr rand
	and #15
	cmp #14
	bcs retry
	sta tmp2
	asl a
	asl a
	asl a
	asl a
	ora tmp
	tax
	ldy room_buf,x
	lda mt_solid,y
	bne retry
	cpy #B_STAIRS
	beq retry
	lda tmp
	asl a
	asl a
	asl a
	asl a
	sta sp_x
	sec
	sbc hero_x
	bcs :+
	eor #$FF
	adc #1
:	cmp #64
	bcs far
	lda tmp2
	asl a
	asl a
	asl a
	asl a
	sta sp_y
	sec
	sbc hero_y
	bcs :+
	eor #$FF
	adc #1
:	cmp #64
	bcc retry
far:
	lda tmp2
	asl a
	asl a
	asl a
	asl a
	sta sp_y
	lda #5
	sta thr
	lda #B_TORCH
	jsr near_block
	bcs retry
	sec
	rts
retry:
	dec mx
	bne again
	clc
	rts
.endproc

; A = type, X = aux: puts a creature in a random open cell.
.proc spawn_mob
	sta sp_type
	stx sp_aux
	lda #1
	sta sp_dir
	jsr rand_cell
	bcc out
	jmp spawn_ent
out:	rts
.endproc

; Populates the screen that was just entered.
.proc spawn_room
	ldx #NENT - 1
	lda #0
:	sta e_type,x
	dex
	bpl :-
	lda gy
	cmp #5
	bcs cave
	lda phase
	cmp #2
	beq night
	jsr rand
	and #3
	cmp #3
	bcc :+
	lda #2
:	sta tmp3
	beq out
:	lda #E_SLIME
	ldx #0
	jsr spawn_mob
	dec tmp3
	bne :-
out:	rts
night:
	jsr rand
	and #1
	sta tmp3
	inc tmp3
:	lda #E_WOLF
	ldx #0
	jsr spawn_mob
	dec tmp3
	bne :-
	rts
cave:
	cmp #7
	bne mobs
	lda gx
	cmp #3
	bne mobs
	lda flags
	and #F_BOSS
	bne mobs
	lda #112
	sta sp_x
	lda #96
	sta sp_y
	lda #E_BOSS
	sta sp_type
	lda #0
	sta sp_aux
	lda #1
	sta sp_dir
	jmp spawn_ent
mobs:
	jsr rand
	and #1
	clc
	adc #2
	sta tmp3
again:
	jsr rand
	and #3
	beq slime
	cmp #1
	beq wolf
	lda #E_CULT
	ldx #0
	jmp go
slime:	lda #E_SLIME
	ldx #1
	jmp go
wolf:	lda #E_WOLF
	ldx #0
go:	jsr spawn_mob
	dec tmp3
	bne again
	rts
.endproc

; Every frame: the clock, the palette, and a trickle of night creatures on the surface.
.proc daynight_frame
	jsr clock_tick
	jsr palette_for_view
	lda gy
	cmp #5
	bcs out
	lda phase
	cmp #2
	bne out
	lda frame
	and #$7F
	bne out
	ldx #NENT - 1
	ldy #0
:	lda e_type,x
	cmp #E_WOLF
	bne :+
	iny
:	dex
	bpl :--
	cpy #3
	bcs out
	lda #E_WOLF
	ldx #0
	jmp spawn_mob
out:	rts
.endproc
