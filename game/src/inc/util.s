; Small helpers: random numbers, the controller, box overlap, numbers as text.

; 8-bit Galois LFSR. Returns A, touches nothing else.
.proc rand
	lda rng
	asl a
	bcc :+
	eor #$1D
:	sta rng
	rts
.endproc

.proc read_pad
	lda pad
	pha
	lda #1
	sta JOY1
	sta pad
	lsr a
	sta JOY1
:	lda JOY1
	lsr a
	rol pad
	bcc :-
	pla
	eor #$FF
	and pad
	sta pad_new
	rts
.endproc

; C set when |ax-bx| < thr and |ay-by| < thr.
.proc hit
	lda ax
	sec
	sbc bx
	bcs :+
	eor #$FF
	adc #1
:	cmp thr
	bcs no
	lda ay
	sec
	sbc by
	bcs :+
	eor #$FF
	adc #1
:	cmp thr
	bcs no
	sec
	rts
no:	clc
	rts
.endproc

; Facing from (bx,by) towards the hero, as the dominant axis: result in tmp4, C set when both axes are < 80.
.proc dir_to_hero
	lda hero_x
	sec
	sbc bx
	sta tmp
	bcs :+
	eor #$FF
	adc #1
:	sta tmp2            ; |dx|
	lda hero_y
	sec
	sbc by
	sta tmp3
	bcs :+
	eor #$FF
	adc #1
:	sta tmp3            ; |dy|
	lda tmp2
	cmp tmp3
	bcc vertical
	lda hero_x
	cmp bx
	bcc :+
	lda #3
	.byte $2C           ; bit abs: skips the next lda
:	lda #2
	sta tmp4
	jmp range
vertical:
	lda hero_y
	cmp by
	bcc :+
	lda #1
	.byte $2C
:	lda #0
	sta tmp4
range:
	lda tmp2
	cmp #80
	bcs far
	lda tmp3
	cmp #80
	bcs far
	sec
	rts
far:	clc
	rts
.endproc

; --- text buffer ---

.proc clear_tbuf
	lda #$20
	ldx #63
:	sta tbuf,x
	dex
	bpl :-
	rts
.endproc

; A/Y = string address (low/high), X = offset in tbuf
.proc put_str
	sta ptr
	sty ptr+1
	ldy #0
:	lda (ptr),y
	beq :+
	sta tbuf,x
	inx
	iny
	bne :-
:	rts
.endproc

; A = value (clamped to 99), X = offset: two digits into tbuf
.proc put_num2
	cmp #100
	bcc :+
	lda #99
:	ldy #'0'
:	cmp #10
	bcc :+
	sbc #10
	iny
	bne :-
:	clc
	adc #'0'
	sta tbuf+1,x
	tya
	sta tbuf,x
	rts
.endproc

.proc put_num1
	clc
	adc #'0'
	sta tbuf,x
	rts
.endproc

; copies the 64 text bytes to the status bar on the next NMI
.proc commit_hud
	ldx #63
:	lda tbuf,x
	sta hud_buf,x
	dex
	bpl :-
	lda #1
	sta hud_dirty
	rts
.endproc

; --- wrapped text ---

; Breaks the text at ptr into a line of at most A characters at tbuf+X: whole words only, a '|' ends the line
; early, a word longer than the line is cut. ptr moves past the line and its separator. C set when more text follows.
; With wrapc non-zero the line is centred in its width.
.proc wrap_line
	sta wrapw
	stx wrapx
	lda #$FF
	sta wrapb
	ldy #0
scan:	lda (ptr),y
	beq stop
	cmp #'|'
	beq stop
	cmp #' '
	bne :+
	sty wrapb
:	cpy wrapw
	beq full
	iny
	bne scan
full:	lda wrapb
	cmp #$FF
	beq hard
	tay                     ; break at the last space
	lda #1
	bne emit
hard:	ldy wrapw               ; no space: cut the word
	lda #0
	beq emit
stop:	lda (ptr),y
	beq end
	lda #1                  ; the '|' goes too
	bne emit
end:	lda #0
emit:	sta wrapk
	sty wrapl
	ldx wrapx
	lda wrapc
	beq :+
	lda wrapw
	sec
	sbc wrapl
	lsr a
	clc
	adc wrapx
	tax
:	ldy #0
copy:	cpy wrapl
	beq copied
	lda (ptr),y
	sta tbuf,x
	inx
	iny
	bne copy
copied:	lda wrapl
	clc
	adc wrapk
	clc
	adc ptr
	sta ptr
	bcc :+
	inc ptr+1
:	ldy #0
	lda (ptr),y
	bne more
	clc
	rts
more:	sec
	rts
.endproc

; PPUADDR = $2400 + X * 32 + A: column A, row X of nametable 1 (the pages)
.proc ppu_nt1
	sta tmp
	txa
	lsr a
	lsr a
	lsr a
	ora #$24
	bit PPUSTATUS
	sta PPUADDR
	txa
	asl a
	asl a
	asl a
	asl a
	asl a
	ora tmp
	sta PPUADDR
	rts
.endproc

; Writes the text at ptr onto the page, wrapped to width A starting at column fbx, row fby, at most X lines
; (rendering is off). Lines are centred when wrapc is set.
.proc print_wrap
	sta fbw
	stx fbh
line:	jsr clear_tbuf
	lda fbw
	ldx #0
	jsr wrap_line
	php
	lda fbx
	ldx fby
	jsr ppu_nt1
	ldx #0
:	lda tbuf,x
	sta PPUDATA
	inx
	cpx fbw
	bne :-
	inc fby
	plp
	bcc done
	dec fbh
	bne line
done:	rts
.endproc

; Draws an empty framed box on the page: fbx, fby = top-left tile, fbw, fbh = size in tiles (rendering is off).
.proc draw_box
	lda #T_FTL
	sta fbl
	lda #T_FT
	sta fbm
	lda #T_FTR
	sta fbr
	ldx fby
	jsr box_row
	lda #T_FL
	sta fbl
	lda #' '
	sta fbm
	lda #T_FR
	sta fbr
	lda fby
	sta fbrow
:	inc fbrow
	ldx fbrow
	jsr box_row
	lda fby
	clc
	adc fbh
	sec
	sbc #2
	cmp fbrow
	bne :-
	lda #T_FBL
	sta fbl
	lda #T_FB
	sta fbm
	lda #T_FBR
	sta fbr
	ldx fbrow
	inx
	; falls through to the last row

box_row:
	lda fbx
	jsr ppu_nt1
	lda fbl
	sta PPUDATA
	ldy fbw
	dey
	dey
:	lda fbm
	sta PPUDATA
	dey
	bne :-
	lda fbr
	sta PPUDATA
	rts
.endproc
