; Sound driver: music on all four channels, one sound effect at a time stealing pulse 2 or the noise channel.
; Streams and tables come from tools/music.py (build/game/music.inc).
SFX_SWORD = 0
SFX_FIRE  = 1
SFX_HIT   = 2
SFX_KILL  = 3
SFX_PICK  = 4
SFX_LEVEL = 5
SFX_HURT  = 6
SFX_HEAL  = 7
SFX_OPEN  = 8
SFX_DEATH = 9
SFX_DIG   = 10
SFX_BREAK = 11
SFX_PLACE = 12

chan_reg: .byte $00, $04, $08, $0C

.proc sound_init
	lda #$0F
	sta $4015
	lda #$FF
	sta mus_cur
	lda #0
	sta mus_on
	sta sfx_len
	rts
.endproc

; A = song number; restarts only when it is not already playing
.proc music_play
	cmp mus_cur
	beq out
	sta mus_cur
	asl a
	asl a
	asl a
	tax
	ldy #0
:	lda track_table,x
	sta mus_slo,y
	sta mus_lo,y
	lda track_table+1,x
	sta mus_shi,y
	sta mus_hi,y
	lda #1
	sta mus_cnt,y
	lda #0
	sta mus_vol,y
	inx
	inx
	iny
	cpy #4
	bne :-
	lda #1
	sta mus_on
out:	rts
.endproc

.proc music_stop
	lda #0
	sta mus_on
	lda #$FF
	sta mus_cur
	lda #$30
	sta $4000
	sta $4004
	sta $400C
	lda #$80
	sta $4008
	sta $400B
	rts
.endproc

.proc music_title
	lda #MUS_TITLE
	jmp music_play
.endproc

.proc music_for_room
	lda gy
	cmp #5
	bcc surface
	cmp #7
	bne cave
	lda gx
	cmp #3
	bne cave
	lda flags
	and #F_BOSS
	bne cave
	lda #MUS_BOSS
	jmp music_play
cave:	lda #MUS_CRYPT
	jmp music_play
surface:
	lda phase
	cmp #2
	beq night
	lda #MUS_OVERWORLD
	jmp music_play
night:	lda #MUS_CRYPT
	jmp music_play
.endproc

; A = effect number
.proc sfx_play
	asl a
	tax
	lda sfx_table,x
	sta snd0
	lda sfx_table+1,x
	sta snd1
	ldy #0
	lda (snd0),y
	sta sfx_ch
	iny
	lda (snd0),y
	sta sfx_len
	lda snd0
	clc
	adc #2
	sta sfx_lo
	lda snd1
	adc #0
	sta sfx_hi
	rts
.endproc

; X = channel, A = note index (0 = rest): starts a note
.proc play_note
	stx snd3
	sta snd2
	cpx #3
	beq noise
	cpx #2
	beq tri
	; pulse
	lda sfx_len
	beq :+
	cpx sfx_ch
	beq pulse_done      ; an effect owns this channel
:	lda snd2
	beq rest
	lda #12
	sta mus_vol,x
	lda chan_reg,x
	tay
	ldx snd2
	lda period_lo,x
	sta $4002,y
	lda period_hi,x
	ora #$08
	sta $4003,y
	rts
rest:	lda #0
	sta mus_vol,x
pulse_done:
	rts
tri:
	lda snd2
	beq trest
	tax
	lda period_lo,x
	sta $400A
	lda period_hi,x
	ora #$08
	sta $400B
	lda #$FF
	sta $4008
	rts
trest:	lda #$80
	sta $4008
	sta $400B
	rts
noise:
	lda sfx_len
	beq :+
	lda sfx_ch
	cmp #3
	beq nend
:	lda snd2
	beq nrest
	tax
	lda noise_period-1,x
	sta $400E
	lda noise_vol-1,x
	ldx snd3
	sta mus_vol,x
	lda #0
	sta $400F
	rts
nrest:	lda #0
	sta mus_vol,x
nend:	rts
.endproc

noise_period: .byte $0D, $07, $03   ; kick, snare, hat
noise_vol:    .byte 13, 11, 7

.proc sound_update
	lda mus_on
	bne :+
	jmp sfx
:	ldx #0
chan:
	dec mus_cnt,x
	bne env
fetch:
	lda mus_lo,x
	sta snd0
	lda mus_hi,x
	sta snd1
	ldy #0
	lda (snd0),y
	cmp #$FF
	bne got
	lda mus_slo,x
	sta mus_lo,x
	lda mus_shi,x
	sta mus_hi,x
	jmp fetch
got:
	pha
	iny
	lda (snd0),y
	sta mus_cnt,x
	lda mus_lo,x
	clc
	adc #2
	sta mus_lo,x
	bcc :+
	inc mus_hi,x
:	pla
	jsr play_note
	ldx snd3
env:
	cpx #2
	beq next
	; pulse and noise volume envelopes
	lda mus_vol,x
	beq write
	cpx #3
	beq fast
	lda frame
	and #3
	bne write
	lda mus_vol,x
	cmp #5
	bcc write
	dec mus_vol,x
	jmp write
fast:
	dec mus_vol,x
write:
	lda sfx_len
	beq :+
	cpx sfx_ch
	beq next            ; owned by an effect
:	cpx #3
	beq nz
	lda chan_reg,x
	tay
	lda mus_vol,x
	cpx #0
	beq :+
	ora #$B0
	bne put
:	ora #$70
put:	sta $4000,y
	jmp next
nz:	lda mus_vol,x
	ora #$30
	sta $400C
next:
	inx
	cpx #4
	beq :+
	jmp chan
:
sfx:
	lda sfx_len
	beq out
	lda sfx_lo
	sta snd0
	lda sfx_hi
	sta snd1
	ldy #0
	lda sfx_ch
	cmp #3
	beq noise
	lda (snd0),y
	sta $4004
	iny
	lda (snd0),y
	sta $4006
	iny
	lda (snd0),y
	sta $4007
	lda sfx_lo
	clc
	adc #3
	jmp adv
noise:
	lda (snd0),y
	sta $400C
	iny
	lda (snd0),y
	sta $400E
	lda #0
	sta $400F
	lda sfx_lo
	clc
	adc #2
adv:
	sta sfx_lo
	bcc :+
	inc sfx_hi
:	dec sfx_len
	bne out
	lda #$30            ; effect over: silence its channel, the music takes it back on the next note
	ldx sfx_ch
	cpx #3
	beq :+
	sta $4004
	rts
:	sta $400C
out:	rts
.endproc
