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
ST_CRAFT  = 2
ST_OVER   = 4
ST_WIN    = 5

; entity types
E_NONE  = 0
E_SLIME = 1      ; aux 0: grazer (passive, drops meat), aux 1: cave slime (hostile)
E_WOLF  = 2      ; night stalker, also lurks in caves
E_CULT  = 3      ; cave spitter (ranged)
E_BOLT  = 4      ; unused
E_EBOLT = 5      ; enemy bolt
E_MEAT  = 6      ; pickups
E_COAL  = 7
E_HEART = 8
E_BOSS  = 11
NENT    = 12

; progress flags
F_BOSS      = $08

; background tiles: the HUD icons (items use item + 2), the frame pieces; the font is at tile = ASCII code.
; The hearts of the status bar are sprites (red is not in the HUD's palette): tiles of the sprite table
SPR_HEART  = 58
SPR_HEARTH = 59
SPR_HEART0 = 81
T_PICK   = 17
T_SWORDI = 18
T_SUN    = 19
T_MOON   = 20
T_FTL    = 22
T_FT     = 23
T_FTR    = 24
T_FL     = 25
T_FR     = 26
T_FBL    = 27
T_FB     = 28
T_FBR    = 29

; items (inventory index, HUD icon tile = item + 2)
I_WOOD = 1
I_STONE = 2
I_COAL = 3
I_IRON = 4
I_CRYSTAL = 5
I_PLANK = 6
I_INGOT = 7
I_TORCH = 8
I_MEAT = 9
I_COOKED = 10
I_DIRT = 11
I_SAND = 12
I_BENCH = 13
I_FURNACE = 14
NITEMS = 15

; blocks (tools/blocks.py)
B_GRASS = 0
B_TALL = 1
B_TREE = 2
B_WATER = 3
B_SAND = 4
B_DIRT = 5
B_STONE = 6
B_COAL = 7
B_IRON = 8
B_CRYSTAL = 9
B_CFLOOR = 10
B_CWALL = 11
B_PLANKS = 12
B_BENCH = 13
B_FURNACE = 14
B_TORCH = 15
B_STAIRS = 16
B_GATE = 17
B_BRICK = 18

; the world lives in battery PRG-RAM: surface 96x52 blocks, caves 64x39, then the save block
WORLD   = $6000
WORLD_C = $6000 + 96 * 52
SAVE    = $7F80

SURF_W = 96
CAVE_W = 64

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
pal_dirty: .res 1
; hero
hero_x:    .res 1
hero_y:    .res 1
hero_dir:  .res 1       ; 0 up, 1 down, 2 left, 3 right
hero_anim: .res 1
hero_inv:  .res 1
hero_hurt: .res 1
hero_kb:   .res 1
atk_t:     .res 1
hp:        .res 1
maxhp:     .res 1
pick:      .res 1       ; pickaxe tier 0-4
sword:     .res 1       ; sword tier 0-3
sel:       .res 1       ; selected item
flags:     .res 1
days:      .res 1
phase:     .res 1       ; 0 day, 1 dusk, 2 night, 3 dawn
clock:     .res 2       ; frames into the phase
pal_shown: .res 1
msg_t:     .res 1
msg_id:    .res 1
; screen change bookkeeping
ogx:       .res 1
ogy:       .res 1
ohx:       .res 1
ohy:       .res 1
; mining
mine_idx:  .res 1
mine_prog: .res 1
mine_on:   .res 1
; the screen on view
gx:        .res 1
gy:        .res 1
scr:       .res 2       ; address of the screen's top-left block in the world
blk_id:    .res 1
blk_idx:   .res 1
; crafting page
cur:       .res 1
near:      .res 1       ; bit 0 workbench close, bit 1 furnace close
; scratch
ptr:       .res 2
ptr2:      .res 2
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
nt_hi:     .res 1       ; draw_blocks: target nametable (high byte), first block row, rows
row0:      .res 1
rows:      .res 1

.segment "OAM"
oam: .res 256

.segment "BSS"
room_buf:  .res 256       ; the 16x13 blocks of the screen on view (a copy: edits go to the world as well)
attrbuf:   .res 64
inv:       .res 16        ; item counts
pal_buf:   .res 16        ; background palettes the NMI copies out
tbuf:      .res 64        ; text scratch, also the HUD rows while they are built
hud_buf:   .res 64        ; what the NMI copies to the PPU: the status bar, or the detail rows of the crafting page
hud_hi:    .res 1         ; ... and where to (PPU address of the first row)
hud_lo:    .res 1
; wrapped text, see wrap_line
wrapw:     .res 1
wrapx:     .res 1
wrapl:     .res 1
wrapk:     .res 1
wrapb:     .res 1
wrapc:     .res 1
; framed boxes on the pages, see draw_box
fbx:       .res 1
fby:       .res 1
fbw:       .res 1
fbh:       .res 1
fbrow:     .res 1
fbl:       .res 1
fbm:       .res 1
fbr:       .res 1
why:       .res 1         ; can_craft: 0 yes, 1 needs a workbench, 2 a furnace, 3 no upgrade, 4 short of items
txt:       .res 64        ; text composed at run time
vq_buf:    .res 48        ; VRAM patches: address high, address low, value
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

.macro BOX col, row, w, h
	lda #col
	sta fbx
	lda #row
	sta fby
	lda #w
	sta fbw
	lda #h
	sta fbh
	jsr draw_box
.endmacro

; wrapped text: width and number of lines at most, centred when `centre` is 1
.macro WRAP col, row, width, lines, centre, text
	.local str
	.pushseg
	.segment "RODATA"
str:	.asciiz text
	.popseg
	lda #<str
	sta ptr
	lda #>str
	sta ptr+1
	lda #col
	sta fbx
	lda #row
	sta fby
	lda #centre
	sta wrapc
	lda #width
	ldx #lines
	jsr print_wrap
.endmacro
