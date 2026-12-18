#!/bin/sh
# Scripted checks for Hollowdeep: runs the ROM headless with button scripts and memory pokes, and reads game
# state back with --peek. Usage: game/test.sh ROM LABELS HEADLESS OUTDIR
SRC_ROM=$1 LABELS=$2 RUN=$3 OUT=$4
mkdir -p "$OUT"
fails=0
# The game saves all the time and the battery file lives next to the ROM: work on a private copy.
priv=$(mktemp -d)
ROM=$priv/test.nes
cp "$SRC_ROM" "$ROM"

addr() { awk -v n=".$1" '$3 == n { sub(/^00/, "", $2); print $2 }' "$LABELS"; }
hex()  { printf '%X' "$1"; }
inv()  { hex $((0x$(addr inv) + $1)); }            # address of item N's count
ent()  { hex $((0x$(addr "$1") + $2)); }           # address of entity slot N of array NAME

run() { # frames press pokes peekaddrs [extra args]
	frames=$1 press=$2 pokes=$3 peeks=$4
	shift 4
	"$RUN" "$ROM" --frames "$frames" --press "$press" ${pokes:+--poke "$pokes"} --peek "$peeks" "$@" | grep -E '^(peek|after)'
}
val() { echo "$1" | awk -v a="$(printf '%04X' 0x$2)" '$1 == "peek" && toupper($2) == a { print $4 }'; }

check() { # name actual expected
	if [ "$2" = "$3" ]; then echo "ok:   $1"; else echo "FAIL: $1 (got '$2', want '$3')"; fails=$((fails + 1)); fi
}

START="10:S,12:"
GX=$(addr gx) GY=$(addr gy) HX=$(addr hero_x) HY=$(addr hero_y) STATE=$(addr state) HP=$(addr hp)
SEL=$(addr sel) PICK=$(addr pick) SWORD=$(addr sword) PHASE=$(addr phase) PSHOWN=$(addr pal_shown) FLAGS=$(addr flags)
RB=$(addr room_buf)
# the start screen is (1,2): world address of the block below the hero (7,12) and of the tree above (7,7)
BELOW=6E57 TREE=6C77
WOOD=1 STONE=2 PLANK=6 BENCH=13 COOKED=10

# 1. the d-pad moves the picture
a=$("$RUN" "$ROM" --frames 60 --press "$START" --ppm "$OUT/idle.ppm" | grep picture)
b=$("$RUN" "$ROM" --frames 60 --press "$START,30:R" --ppm "$OUT/moved.ppm" | grep picture)
[ "$a" != "$b" ] && echo "ok:   pressing the d-pad changes the picture" || { echo "FAIL: d-pad changed nothing"; fails=$((fails + 1)); }

# 2. walking off the east edge loads the next screen
out=$(run 90 "$START,40:R,45:" "25:$HX=F0,25:$HY=60" "$GX,$GY")
check "east edge leads to screen (2,2)" "$(val "$out" "$GX")$(val "$out" "$GY")" "0202"

# 3. holding B in front of a tree chops it: three wood, the tree is gone
out=$(run 200 "$START,30:U,70:,75:B" "" "$(inv $WOOD),$TREE")
check "chopping a tree gives 3 wood" "$(val "$out" "$(inv $WOOD)")" "03"
check "the tree turns to grass in the world" "$(val "$out" "$TREE")" "00"
"$RUN" "$ROM" --frames 200 --press "$START,30:U,70:,75:B" --ppm "$OUT/chopped.ppm" >/dev/null

# 4. crafting: Start opens the page, A turns one wood into two planks
out=$(run 80 "$START,30:S,32:,40:A,42:" "25:$(inv $WOOD)=2" "$(inv $WOOD),$(inv $PLANK),$STATE")
check "planks crafted from wood" "$(val "$out" "$(inv $PLANK)")" "02"
check "crafting used one wood" "$(val "$out" "$(inv $WOOD)")" "01"
check "the crafting page is open" "$(val "$out" "$STATE")" "02"
"$RUN" "$ROM" --frames 80 --press "$START,30:S,32:" --poke "25:$(inv $WOOD)=2" --ppm "$OUT/craft.ppm" >/dev/null

# 5. placing a block: a stone goes into the world below the hero and out of the inventory
pokes="25:$(inv $STONE)=5,25:$SEL=2"
out=$(run 50 "$START,30:A,32:" "$pokes" "$BELOW,$(inv $STONE)")
check "stone placed in the world" "$(val "$out" "$BELOW")" "06"
check "placing used one stone" "$(val "$out" "$(inv $STONE)")" "04"

# 6. mining stone needs a pickaxe
out=$(run 120 "$START,30:A,32:,40:B,75:" "$pokes" "$BELOW,$(inv $STONE)")
check "bare hands cannot break stone" "$(val "$out" "$BELOW")" "06"
out=$(run 120 "$START,30:A,32:,40:B,75:" "$pokes,35:$PICK=1" "$BELOW,$(inv $STONE)")
# (holding B goes on to mine the dirt underneath, so the cell is dirt or grass by now)
v=$(val "$out" "$BELOW"); [ "$v" = 05 ] || [ "$v" = 00 ] && v=broken
check "a wooden pickaxe breaks stone" "$v" "broken"
check "the stone comes back" "$(val "$out" "$(inv $STONE)")" "05"

# 7. a workbench is needed for tools; with one near, a wood pickaxe is crafted (recipe 3: three downs)
pokes="25:$(inv $PLANK)=9"
out=$(run 120 "$START,30:S,32:,40:D,42:,45:D,47:,50:D,52:,60:A,62:" "$pokes" "$PICK")
check "no workbench, no pickaxe" "$(val "$out" "$PICK")" "00"
pokes="$pokes,25:$(inv $BENCH)=1,25:$SEL=D"
out=$(run 160 "$START,30:A,32:,40:S,42:,50:D,52:,55:D,57:,60:D,62:,70:A,72:" "$pokes" "$PICK,$(inv $PLANK)")
check "workbench nearby: wood pickaxe crafted" "$(val "$out" "$PICK")" "01"
check "the pickaxe cost three planks" "$(val "$out" "$(inv $PLANK)")" "06"

# 8. eating cooked meat heals three hearts
out=$(run 50 "$START,30:A,32:" "25:$HP=4,25:$(inv $COOKED)=1,25:$SEL=A" "$HP,$(inv $COOKED)")
check "cooked meat heals 6" "$(val "$out" "$HP")" "0A"
check "the meat is eaten" "$(val "$out" "$(inv $COOKED)")" "00"

# 9. night: the palette changes and wolves come; torches keep them away
slots=""
for s in 0 1 2 3 4 5 6 7 8 9 10 11; do slots="$slots,$(ent e_type $s)"; done
slots=${slots#,}
out=$(run 400 "$START" "25:$PHASE=2" "$PSHOWN,$slots")
check "the night palette is up" "$(val "$out" "$PSHOWN")" "02"
wolves=$(echo "$out" | awk '$1 == "peek" && $4 == "02"' | wc -l)
[ "$wolves" -ge 1 ] && echo "ok:   wolves spawn at night ($wolves)" || { echo "FAIL: no wolves at night"; fails=$((fails + 1)); }
t="25:$PHASE=2,25:$(hex $((0x$RB + 52)))=F,25:$(hex $((0x$RB + 59)))=F,25:$(hex $((0x$RB + 164)))=F,25:$(hex $((0x$RB + 171)))=F"
out=$(run 400 "$START" "$t" "$slots")
wolves=$(echo "$out" | awk '$1 == "peek" && $4 == "02"' | wc -l)
check "torches keep the wolves away" "$wolves" "0"
"$RUN" "$ROM" --frames 150 --press "$START" --poke "25:$PHASE=2" --ppm "$OUT/night.ppm" >/dev/null

# 10. stairs lead down into the caves
out=$(run 60 "$START" "25:$(hex $((0x$RB + 183)))=10" "$GY,$HY")
check "stairs lead to the caves" "$(val "$out" "$GY")" "05"
"$RUN" "$ROM" --frames 60 --press "$START" --poke "25:$(hex $((0x$RB + 183)))=10" --ppm "$OUT/cave.ppm" >/dev/null

# 11. the core gate yields to a crystal pickaxe
GATE=7BF1
pokes="25:$GX=2,25:$GY=7,25:$HX=F0,25:$HY=6C,25:$PICK=4,25:$SWORD=3,25:$HP=0A"
out=$(run 300 "$START,30:R,32:,50:,60:B" "$pokes" "$GX,$GATE")
check "the boss screen is entered" "$(val "$out" "$GX")" "03"
check "a crystal pickaxe opens the gate" "$(val "$out" "$GATE")" "0A"

# 12. the Core Guardian dies to the sword and the win screen opens (the boss is poked to 1 HP and moved next to the hero)
pokes="25:$GX=2,25:$GY=7,25:$HX=F0,25:$HY=6C,25:$PICK=4,25:$SWORD=3,25:$HP=0A,110:$HX=28,120:$(ent e_hp 0)=1,120:$(ent e_x 0)=40,120:$(ent e_y 0)=64"
out=$(run 200 "$START,30:R,32:,50:,60:B,100:,125:B,127:" "$pokes" "$FLAGS,$STATE")
check "the Core Guardian dies and sets the flag" "$(val "$out" "$FLAGS")" "08"
check "the win screen opens" "$(val "$out" "$STATE")" "05"
"$RUN" "$ROM" --frames 200 --press "$START,30:R,32:,50:,60:B,100:,125:B,127:" --poke "$pokes" --ppm "$OUT/win.ppm" >/dev/null

# 13. the world persists: chop a tree, quit, continue and find the tree gone and the wood kept
"$RUN" "$ROM" --frames 200 --press "$START,30:U,70:,75:B" >/dev/null
out=$("$RUN" "$ROM" --frames 40 --press "10:E,12:" --peek "$(inv $WOOD),$TREE" | grep -E '^(peek|after)')
check "continue restores the wood" "$(val "$out" "$(inv $WOOD)")" "03"
check "continue restores the chopped tree" "$(val "$out" "$TREE")" "00"

# 14. sound: the WAV dump is not silent
"$RUN" "$ROM" --frames 300 --press "$START,100:B,102:" --wav "$OUT/game.wav" >/dev/null
peak=$(python3 -I - "$OUT/game.wav" <<'PY'
import sys, wave, array
w = wave.open(sys.argv[1]); a = array.array('h'); a.frombytes(w.readframes(w.getnframes()))
print(max(abs(x) for x in a))
PY
)
[ "$peak" -gt 1000 ] && echo "ok:   audio is not silent (peak $peak)" || { echo "FAIL: audio silent (peak $peak)"; fails=$((fails + 1)); }

[ $fails -eq 0 ] && echo "game-test: all checks passed (screenshots in $OUT)" || { echo "game-test: $fails check(s) failed"; exit 1; }
