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
t0:  .asciiz "Plank x2"
t1:  .asciiz "Bench"
t2:  .asciiz "Torch x2"
t3:  .asciiz "Wood Pick"
t4:  .asciiz "Wood Sword"
t5:  .asciiz "Stone Pick"
t6:  .asciiz "Stone Sword"
t7:  .asciiz "Furnace"
t8:  .asciiz "Iron Bar"
t9:  .asciiz "Cooked Meat"
t10: .asciiz "Iron Pick"
t11: .asciiz "Iron Sword"
t12: .asciiz "Gem Pick"

s_bench:   .asciiz "Bench"
s_furnace: .asciiz "Furnace"
s_cost:    .asciiz "Cost: "

item_names: .word 0, n1, n2, n3, n4, n5, n6, n7, n8, n9, n10, n11, n12, n13, n14
n1:  .asciiz "Wood"
n2:  .asciiz "Stone"
n3:  .asciiz "Coal"
n4:  .asciiz "Iron"
n5:  .asciiz "Gem"
n6:  .asciiz "Plank"
n7:  .asciiz "Bar"
n8:  .asciiz "Torch"
n9:  .asciiz "Meat"
n10: .asciiz "Cooked"
n11: .asciiz "Dirt"
n12: .asciiz "Sand"
n13: .asciiz "Bench"
n14: .asciiz "Furnace"

why_text: .word w0, w1, w2, w3, w4
w0: .asciiz "Press A to craft"
w1: .asciiz "Needs a Workbench nearby"
w2: .asciiz "Needs a Furnace nearby"
w3: .asciiz "You already have better"
w4: .asciiz "Not enough materials"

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

; C set when the recipe at ptr can be made now; `why` says what is missing otherwise
.proc can_craft
	ldy #0
	lda (ptr),y
	sta why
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
	bcc items
	lda #3
	sta why
	clc
	rts
items:
	ldy #3
chk:
	lda (ptr),y
	beq yes
	tax
	iny
	lda inv,x
	cmp (ptr),y
	bcc lack
	iny
	cpy #9
	bcc chk
yes:	lda #0
	sta why
	sec
	rts
lack:	lda #4
	sta why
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

; one inventory entry on the page: icon tile, two digits; X = offset of the icon in tbuf
.proc put_stock
	sty tmp                 ; item
	tya
	clc
	adc #2
	sta tbuf,x
	inx
	lda inv,y
	jmp put_num2
.endproc

; Clears tbuf and gives it the sides of a box, for the rows of the crafting page
.proc side_row
	jsr clear_tbuf
	lda #T_FL
	sta tbuf+1
	lda #T_FR
	sta tbuf+30
	rts
.endproc

; Draws the whole crafting page.
.proc draw_craft
	jsr page_begin
	WRAP 4, 1, 24, 1, 1, "Crafting"
	BOX 1, 3, 30, 15
	BOX 1, 18, 30, 4
	BOX 1, 22, 30, 5
	lda #0
	sta tmp3                ; recipe number
line:
	jsr side_row
	lda tmp3
	asl a
	tax
	lda rec_text,x
	pha
	ldy rec_text+1,x
	pla
	ldx #5
	jsr put_str
	lda tmp3
	jsr rec_ptr
	jsr can_craft
	bcc :+
	lda #'+'
	sta tbuf+3
:	ldy #0
	lda (ptr),y             ; the station, on the right
	beq nost
	cmp #1
	bne fur
	lda #<s_bench
	ldy #>s_bench
	ldx #24
	bne puts
fur:	lda #<s_furnace
	ldy #>s_furnace
	ldx #22
puts:	jsr put_str
nost:	lda tmp3
	clc
	adc #4
	tax
	jsr flush_row
	inc tmp3
	lda tmp3
	cmp #NREC
	bne line
	; what the hero carries, seven entries a row
	jsr side_row
	ldy #1
	ldx #3
:	jsr put_stock
	inx
	inx
	inx
	ldy tmp
	iny
	cpy #8
	bne :-
	ldx #23
	jsr flush_row
	jsr side_row
	ldy #8
	ldx #3
:	jsr put_stock
	inx
	inx
	inx
	ldy tmp
	iny
	cpy #15
	bne :-
	ldx #24
	jsr flush_row
	jsr side_row
	lda #T_PICK
	sta tbuf+3
	lda pick
	ldx #4
	jsr put_num1
	lda #T_SWORDI
	sta tbuf+7
	lda sword
	ldx #8
	jsr put_num1
	lda near
	and #1
	beq :+
	PUTS 13, "Bench near"
:	lda near
	and #2
	beq :+
	PUTS 24, "Furnace"
:	ldx #25
	jsr flush_row
	WRAP 4, 27, 24, 1, 1, "A Craft   B Back"
	jsr craft_detail
	jmp page_end
.endproc

; The two rows under the list: what the selected recipe costs, and whether it can be made. They go out through the
; status bar's copy in the NMI, so the cursor can move while the page is showing.
.proc craft_detail
	lda cur
	jsr rec_ptr
	jsr can_craft
	ldx #0
	ldy #0
:	lda s_cost,y
	beq :+
	sta txt,x
	inx
	iny
	bne :-
:	ldy #3                  ; the ingredients, "3 Stone, 2 Plank"
pair:	lda (ptr),y
	beq pdone
	sta tmp2
	iny
	lda (ptr),y
	clc
	adc #'0'
	sta txt,x
	inx
	lda #' '
	sta txt,x
	inx
	sty tmp3
	lda tmp2
	asl a
	tay
	lda item_names,y
	sta ptr2
	lda item_names+1,y
	sta ptr2+1
	ldy #0
:	lda (ptr2),y
	beq :+
	sta txt,x
	inx
	iny
	bne :-
:	ldy tmp3
	iny
	cpy #9
	bcs pdone
	lda (ptr),y
	beq pdone
	lda #','
	sta txt,x
	inx
	lda #' '
	sta txt,x
	inx
	jmp pair
pdone:	lda #'|'
	sta txt,x
	inx
	lda why
	asl a
	tay
	lda why_text,y
	sta ptr2
	lda why_text+1,y
	sta ptr2+1
	ldy #0
:	lda (ptr2),y
	beq :+
	sta txt,x
	inx
	iny
	bne :-
:	lda #0
	sta txt,x
	jsr side_row
	lda #<txt
	sta ptr
	lda #>txt
	sta ptr+1
	lda #0
	sta wrapc
	lda #28
	ldx #2
	jsr wrap_line
	lda #28
	ldx #34
	jsr wrap_line
	lda #T_FL
	sta tbuf+33
	lda #T_FR
	sta tbuf+62
	jmp commit_hud
.endproc

.proc open_craft
	lda #ST_CRAFT
	sta state
	lda #$26
	sta hud_hi
	lda #$60
	sta hud_lo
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
	jsr craft_detail
:	lda pad_new
	and #BTN_DOWN
	beq :+
	inc cur
	lda cur
	cmp #NREC
	bcc moved
	lda #0
	sta cur
moved:	jsr craft_detail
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
	; the cursor, beside the selected recipe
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
	lda #16
	sta oam+3
	rts
.endproc

.proc close_craft
	lda #0
	sta PPUMASK
	lda #$23
	sta hud_hi
	lda #$60
	sta hud_lo
	lda #%10001000
	sta ppuctrl_v
	sta PPUCTRL
	lda #%00011110
	sta PPUMASK
	lda #ST_PLAY
	sta state
	jsr build_hud           ; the bar goes back at once, before the detail rows can land on it
	jmp commit_hud
.endproc
