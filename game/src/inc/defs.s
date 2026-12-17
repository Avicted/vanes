; Hardware registers, constants and memory layout.
PPUCTRL   = $2000
PPUMASK   = $2001
PPUSTATUS = $2002
OAMADDR   = $2003
PPUSCROLL = $2005
PPUADDR   = $2006
PPUDATA   = $2007
OAMDMA    = $4014
JOY1      = $4016

MMC3_SELECT  = $8000
MMC3_DATA    = $8001
MMC3_MIRROR  = $A000
MMC3_RAMPROT = $A001
MMC3_IRQOFF  = $E000

BTN_A      = $80
BTN_B      = $40
BTN_SELECT = $20
BTN_START  = $10
BTN_UP     = $08
BTN_DOWN   = $04
BTN_LEFT   = $02
BTN_RIGHT  = $01

; game states
ST_TITLE  = 0
ST_PLAY   = 1
ST_DIALOG = 2
ST_STATUS = 3
ST_OVER   = 4
ST_WIN    = 5

; entity types
E_NONE  = 0
E_SLIME = 1
E_WOLF  = 2
E_CULT  = 3
E_BOLT  = 4      ; hero fire bolt
E_EBOLT = 5      ; enemy bolt
E_GOLD  = 6
E_WOOD  = 7
E_HEART = 8
E_KEY   = 9
E_NPC   = 10
E_BOSS  = 11
NENT    = 12

; progress flags
F_HEAL      = $01
F_KEY_TAKEN = $02
F_DOOR      = $04
F_BOSS      = $08

; dialog kinds
DK_MSG    = 0
DK_SMITH  = 1
DK_PRIEST = 2
DK_WIN    = 3

SAVE = $6000     ; battery-backed PRG-RAM

.segment "ZEROPAGE"
nmi_ready: .res 1
ppuctrl_v: .res 1
pad:       .res 1
pad_new:   .res 1
frame:     .res 1
rng:       .res 1
state:     .res 1
hud_dirty: .res 1
hud_redo:  .res 1
vq_n:      .res 1
oam_pos:   .res 1
rot:       .res 1
; hero
hero_x:    .res 1
hero_y:    .res 1
hero_dir:  .res 1       ; 0 up, 1 down, 2 left, 3 right
hero_anim: .res 1
hero_inv:  .res 1
hero_hurt: .res 1
hero_kb:   .res 1
atk_t:     .res 1
; stats and progress
hp:        .res 1
maxhp:     .res 1
mp:        .res 1
maxmp:     .res 1
level:     .res 1
xp:        .res 1
gold:      .res 1
lumber:    .res 1
sword:     .res 1
keyflag:   .res 1
quest:     .res 1
wolves:    .res 1
flags:     .res 1
shrine:    .res 1
lvlup_t:   .res 1
; world
room_id:   .res 1
gx:        .res 1
gy:        .res 1
blk_id:    .res 1
blk_idx:   .res 1
; dialog
dlg_kind:  .res 1
dlg_npc:   .res 1
; scratch
ptr:       .res 2
tmp:       .res 1
tmp2:      .res 1
tmp3:      .res 1
tmp4:      .res 1
walkc:     .res 1
cx:        .res 1
cy:        .res 1
px:        .res 1
py:        .res 1
ax:        .res 1
ay:        .res 1
bx:        .res 1
by:        .res 1
thr:       .res 1
ent_i:     .res 1
ent_j:     .res 1
sp_type:   .res 1
sp_x:      .res 1
sp_y:      .res 1
sp_aux:    .res 1
sp_dir:    .res 1
sx:        .res 1
sy:        .res 1
st:        .res 1
sa:        .res 1
sf:        .res 1
mx:        .res 1
my:        .res 1
mt:        .res 1
rcnt:      .res 1
snd0:      .res 1
snd1:      .res 1
snd2:      .res 1
snd3:      .res 1

.segment "OAM"
oam: .res 256

.segment "BSS"
room_buf:  .res 256       ; 16x14 metatile ids; the last 32 bytes stay zero (open ground)
attrbuf:   .res 64
tbuf:      .res 64        ; text scratch, also the HUD rows while they are built
hud_buf:   .res 64        ; what the NMI copies into the status bar
vq_buf:    .res 24        ; VRAM patches: address high, address low, tile
e_type:    .res 16
e_x:       .res 16
e_y:       .res 16
e_hp:      .res 16
e_t:       .res 16
e_dir:     .res 16
e_aux:     .res 16
e_inv:     .res 16
e_kb:      .res 16
mus_lo:    .res 4         ; sound driver state, one slot per channel: p1, p2, triangle, noise
mus_hi:    .res 4
mus_slo:   .res 4
mus_shi:   .res 4
mus_cnt:   .res 4
mus_vol:   .res 4
mus_on:    .res 1
mus_cur:   .res 1
sfx_lo:    .res 1
sfx_hi:    .res 1
sfx_len:   .res 1
sfx_ch:    .res 1

.macro PUTS off, text
	.local str
	.pushseg
	.segment "RODATA"
str:	.asciiz text
	.popseg
	ldx #off
	lda #<str
	ldy #>str
	jsr put_str
.endmacro

.macro PRINT addr, text
	.local str, loop, done
	.pushseg
	.segment "RODATA"
str:	.asciiz text
	.popseg
	bit PPUSTATUS
	lda #>(addr)
	sta PPUADDR
	lda #<(addr)
	sta PPUADDR
	ldx #0
loop:	lda str,x
	beq done
	sta PPUDATA
	inx
	bne loop
done:
.endmacro
