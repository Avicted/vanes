; Crafting: the recipes, the tool and block tables, and the crafting page (nametable 1).

; recipe: station (1 workbench, 2 furnace), result, count, then up to three (item, count) pairs.
; Results of $80 + tier are pickaxes, $90 + tier swords.
NREC = 13
recipes:
	.byte 0, I_PLANK,   2,  I_WOOD, 1,    0, 0,         0, 0
	.byte 0, I_BENCH,   1,  I_PLANK, 4,   0, 0,         0, 0
	.byte 0, I_TORCH,   2,  I_WOOD, 1,    I_COAL, 1,    0, 0
	.byte 1, $81,       1,  I_PLANK, 3,   0, 0,         0, 0
	.byte 1, $91,       1,  I_PLANK, 2,   0, 0,         0, 0
	.byte 1, $82,       1,  I_STONE, 3,   I_PLANK, 2,   0, 0
	.byte 1, $92,       1,  I_STONE, 2,   I_PLANK, 1,   0, 0
	.byte 1, I_FURNACE, 1,  I_STONE, 6,   0, 0,         0, 0
	.byte 2, I_INGOT,   1,  I_IRON, 1,    I_COAL, 1,    0, 0
	.byte 2, I_COOKED,  1,  I_MEAT, 1,    I_WOOD, 1,    0, 0
	.byte 1, $83,       1,  I_INGOT, 3,   I_PLANK, 2,   0, 0
	.byte 1, $93,       1,  I_INGOT, 2,   I_PLANK, 1,   0, 0
	.byte 1, $84,       1,  I_CRYSTAL, 3, I_INGOT, 2,   I_PLANK, 2

rec_text:
	.word t0, t1, t2, t3, t4, t5, t6, t7, t8, t9, t10, t11, t12
t0:  .asciiz "  PLANK X2   1 WOOD"
t1:  .asciiz "  BENCH      4 PLANK"
t2:  .asciiz "  TORCH X2   1 WOOD 1 COAL"
t3:  .asciiz "B WOOD PICK   3 PLANK"
t4:  .asciiz "B WOOD SWORD  2 PLANK"
t5:  .asciiz "B STONE PICK  3 STONE 2 PLANK"
t6:  .asciiz "B STONE SWORD 2 STONE 1 PLANK"
t7:  .asciiz "B FURNACE     6 STONE"
t8:  .asciiz "F BAR         1 IRON 1 COAL"
t9:  .asciiz "F COOK MEAT   1 MEAT 1 WOOD"
t10: .asciiz "B IRON PICK   3 BAR 2 PLANK"
t11: .asciiz "B IRON SWORD  2 BAR 1 PLANK"
t12: .asciiz "B GEM PICK 3 GEM 2 BAR 2 PLANK"

; --- block tables, by block id ---
;        grass tall tree water sand dirt stone coal iron gem  cfl cwall plnk bnch furn torch stair gate brick
hard:      .byte 0,  6, 45,  0,  12, 12, 55,  65,  85, 110,  0,  70,  30,  30,  50,   4,    0,  100,  70
req:       .byte 0,  0,  0,  0,   0,  0,  1,   1,   2,   3,  0,   1,   0,   0,   1,   0,    0,   4,   1
drop_item: .byte 0,  0, I_WOOD, 0, I_SAND, I_DIRT, I_STONE, I_COAL, I_IRON, I_CRYSTAL, 0, I_STONE, I_PLANK, I_BENCH, I_FURNACE, I_TORCH, 0, 0, I_STONE
drop_n:    .byte 0,  0,  3,  0,   1,  1,  1,   1,   1,   1,  0,   1,   1,   1,   1,   1,    0,    0,   1
brk_to:    .byte 0,  0,  0,  0,   5,  0,  5,   5,   5,   5, 10,  10,   0,   0,   0,   0,    0,   10,   0
; the block an item places (0: it is not placeable), by item
place_block: .byte 0, 0, B_STONE, 0, 0, 0, B_PLANKS, 0, B_TORCH, 0, 0, B_DIRT, B_SAND, B_BENCH, B_FURNACE

; --- logic ---

; A = recipe number: ptr = its 9 bytes
.proc rec_ptr
	sta tmp
	asl a
	asl a
	asl a
	clc
	adc tmp
	clc
	adc #<recipes
	sta ptr
	lda #>recipes
	adc #0
	sta ptr+1
	rts
.endproc

; C set when the recipe at ptr can be made now
.proc can_craft
	ldy #0
	lda (ptr),y
	beq nostation
	and near
	beq no
nostation:
	ldy #1
	lda (ptr),y
	bpl items
	pha                     ; a tool: only an upgrade is worth making
	and #$0F
	sta tmp
	pla
	and #$10
	bne sw
	lda pick
	jmp cmpt
sw:	lda sword
cmpt:	cmp tmp
	bcs no
items:
	ldy #3
chk:
	lda (ptr),y
	beq yes
	tax
	iny
	lda inv,x
	cmp (ptr),y
	bcc no
	iny
	cpy #9
	bcc chk
yes:	sec
	rts
no:	clc
	rts
.endproc

; Takes the ingredients of the recipe at ptr and hands over the result.
.proc do_craft
	ldy #3
:	lda (ptr),y
	beq done
	tax
	iny
	lda inv,x
	sec
	sbc (ptr),y
	sta inv,x
	iny
	cpy #9
	bcc :-
done:
	ldy #2
	lda (ptr),y
	pha
	dey
	lda (ptr),y
	bmi tool
	tay
	pla
	jsr add_item
	jmp fix_sel
tool:
	pla                     ; the count is not needed
	lda (ptr),y
	and #$0F
	sta tmp
	lda (ptr),y
	and #$10
	bne sw
	lda tmp
	sta pick
	jmp fix_sel
sw:	lda tmp
	sta sword
	jmp fix_sel
.endproc

; near bit 0: a workbench within two blocks of the hero, bit 1: a furnace
.proc compute_near
	lda hero_x
	clc
	adc #8
	lsr a
	lsr a
	lsr a
	lsr a
	sta tmp
	lda hero_y
	clc
	adc #12
	lsr a
	lsr a
	lsr a
	lsr a
	sta tmp2
	lda #3
	sta thr
	lda #0
	sta near
	lda #B_BENCH
	jsr near_block
	bcc :+
	inc near
:	lda #B_FURNACE
	jsr near_block
	bcc :+
	lda near
	ora #2
	sta near
:	rts
.endproc

.macro ITEM off, text, it
	PUTS off, text
	lda inv + it
	ldx #off + .strlen(text) + 1
	jsr put_num2
.endmacro

; Draws the whole crafting page.
.proc draw_craft
	jsr page_begin
	PRINT $2400 + 2 * 32 + 12, "CRAFTING"
	lda #<$2480
	sta ptr2
	lda #>$2480
	sta ptr2+1
	lda #0
	sta tmp3                ; recipe number
line:
	jsr clear_tbuf
	lda tmp3
	asl a
	tax
	lda rec_text,x
	pha
	ldy rec_text+1,x
	pla
	ldx #1
	jsr put_str
	lda tmp3
	jsr rec_ptr
	jsr can_craft
	bcc :+
	lda #'+'
	sta tbuf+31
:	lda ptr2+1
	ldx ptr2
	jsr flush_line
	lda ptr2
	clc
	adc #32
	sta ptr2
	bcc :+
	inc ptr2+1
:	inc tmp3
	lda tmp3
	cmp #NREC
	bne line
	jsr clear_tbuf
	ITEM 1, "WOOD", I_WOOD
	ITEM 10, "STONE", I_STONE
	ITEM 20, "COAL", I_COAL
	lda #$26
	ldx #<(19 * 32)
	jsr flush_line
	jsr clear_tbuf
	ITEM 1, "IRON", I_IRON
	ITEM 10, "GEM", I_CRYSTAL
	ITEM 18, "PLANK", I_PLANK
	lda #$26
	ldx #<(20 * 32)
	jsr flush_line
	jsr clear_tbuf
	ITEM 1, "BAR", I_INGOT
	ITEM 10, "MEAT", I_MEAT
	ITEM 19, "COOKED", I_COOKED
	lda #$26
	ldx #<(21 * 32)
	jsr flush_line
	jsr clear_tbuf
	PUTS 1, "PICK"
	lda pick
	ldx #6
	jsr put_num1
	PUTS 10, "SWORD"
	lda sword
	ldx #16
	jsr put_num1
	lda near
	and #1
	beq :+
	PUTS 20, "BENCH"
:	lda near
	and #2
	beq :+
	PUTS 26, "FURN"
:	lda #$26
	ldx #<(22 * 32)
	jsr flush_line
	PRINT $2400 + 25 * 32 + 1, "A CRAFT  B BACK  + MEANS READY"
	PRINT $2400 + 26 * 32 + 1, "B NEEDS A WORKBENCH NEARBY"
	PRINT $2400 + 27 * 32 + 1, "F NEEDS A FURNACE NEARBY"
	jmp page_end
.endproc

.proc open_craft
	lda #ST_CRAFT
	sta state
	jsr compute_near
	jmp draw_craft
.endproc

.proc craft_frame
	lda pad_new
	and #(BTN_B | BTN_START)
	beq :+
	jmp close_craft
:	lda pad_new
	and #BTN_UP
	beq :+
	lda cur
	bne dec1
	lda #NREC
dec1:	sec
	sbc #1
	sta cur
:	lda pad_new
	and #BTN_DOWN
	beq :+
	inc cur
	lda cur
	cmp #NREC
	bcc :+
	lda #0
	sta cur
:	lda pad_new
	and #BTN_A
	beq draw
	lda cur
	jsr rec_ptr
	jsr can_craft
	bcc draw
	jsr do_craft
	lda #SFX_LEVEL
	jsr sfx_play
	jsr draw_craft
draw:
	; the cursor
	lda cur
	asl a
	asl a
	asl a
	clc
	adc #31
	sta oam
	lda #80
	sta oam+1
	lda #3
	sta oam+2
	lda #0
	sta oam+3
	rts
.endproc

.proc close_craft
	lda #0
	sta PPUMASK
	lda #%10001000
	sta ppuctrl_v
	sta PPUCTRL
	lda #%00011110
	sta PPUMASK
	lda #ST_PLAY
	sta state
	lda #1
	sta hud_redo
	rts
.endproc
