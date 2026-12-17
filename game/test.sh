#!/bin/sh
# Scripted checks for Emberwatch: runs the ROM headless with button scripts and memory pokes, and reads game
# state back with --peek. Usage: game/test.sh ROM LABELS HEADLESS OUTDIR
ROM=$1 LABELS=$2 RUN=$3 OUT=$4
mkdir -p "$OUT"
fails=0

addr() { awk -v n=".$1" '$3 == n { sub(/^00/, "", $2); print $2 }' "$LABELS"; }
hex()  { printf '%X' "$1"; }
slot() { hex $((0x$(addr "$1") + $2)); }     # address of entity slot N of array NAME
peek() { echo "$1" | awk -v a="$2" '$1 == "peek" && toupper($2) == toupper(a) { print $4 }'; }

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

# 1. the d-pad moves the picture
a=$("$RUN" "$ROM" --frames 60 --press "$START" --ppm "$OUT/idle.ppm" | grep picture)
b=$("$RUN" "$ROM" --frames 60 --press "$START,30:R" --ppm "$OUT/moved.ppm" | grep picture)
[ "$a" != "$b" ] && echo "ok:   pressing the d-pad changes the picture" || { echo "FAIL: d-pad changed nothing"; fails=$((fails + 1)); }

# 2. walking through the east doorway changes the room (outpost 0 -> glade 1)
out=$(run 300 "$START,60:U,110:,111:R,230:" "" "$(addr room_id)")
check "doorway east leads to the next room" "$(val "$out" "$(addr room_id)")" "01"

# 3. kill a slime: experience and a drop appear
T=$(addr e_type)
pokes="25:$(slot e_type 3)=1,25:$(slot e_x 3)=70,25:$(slot e_y 3)=C0,25:$(slot e_hp 3)=2,24:$(addr sword)=3"
out=$(run 60 "$START,30:B,32:" "$pokes" "$(addr xp),$(slot e_type 3)")
check "slime gives experience" "$(val "$out" "$(addr xp)")" "01"
drop=$(val "$out" "$(slot e_type 3)")
case $drop in 06|07|08) echo "ok:   slime dropped an item ($drop)";; *) echo "FAIL: no drop (slot type $drop)"; fails=$((fails + 1));; esac

# 4. level up from scripted kills (six slimes, one sword hit each)
pokes="24:$(addr sword)=3"
press="$START"
for i in 0 1 2 3 4 5; do
	f=$((25 + i * 30))
	s=$((i % 8 + 3))
	pokes="$pokes,$f:$(slot e_type $s)=1,$f:$(slot e_x $s)=70,$f:$(slot e_y $s)=C0,$f:$(slot e_hp $s)=2"
	press="$press,$((f + 5)):B,$((f + 7)):"
done
out=$(run 240 "$press" "$pokes" "$(addr level),$(addr maxhp)")
check "six kills reach level 2" "$(val "$out" "$(addr level)")" "02"
check "level up raises max HP" "$(val "$out" "$(addr maxhp)")" "0C"

# 5. quest turn-in: five wolves slain, report to the captain
pokes="20:$(addr quest)=1,20:$(addr wolves)=5"
out=$(run 90 "$START,20:U,40:,50:B,52:" "$pokes" "$(addr quest),$(addr gold),$(addr state)")
check "captain accepts five wolves" "$(val "$out" "$(addr quest)")" "02"
check "turn-in pays 20 gold" "$(val "$out" "$(addr gold)")" "14"

# 6. the boss dies: jump into the crypt's last room (gx/gy poked, then walk off the neighbour), one hit with 1 HP left
pokes="15:$(addr gx)=2,15:$(addr gy)=6,15:$(addr hero_y)=D0,24:$(addr sword)=3,40:$(slot e_hp 0)=1,40:$(slot e_x 0)=60,40:$(slot e_y 0)=10"
out=$(run 120 "$START,20:D,22:,45:B,47:" "$pokes" "$(addr room_id),$(addr flags),$(addr state)")
check "the last crypt room is the boss room" "$(val "$out" "$(addr room_id)")" "12"
check "killing the Ash Warden sets the quest flag" "$(val "$out" "$(addr flags)")" "08"
check "the victory message opens" "$(val "$out" "$(addr state)")" "02"

# 7. the smith sells a sword upgrade for gold and wood
pokes="20:$(addr gold)=32,20:$(addr lumber)=1E"
out=$(run 190 "$START,20:L,50:,51:U,106:,107:L,119:,125:B,127:,135:A,137:" "$pokes" "$(addr sword),$(addr gold),$(addr lumber)")
check "smith upgrades the sword" "$(val "$out" "$(addr sword)")" "01"
check "smith takes 10 gold" "$(val "$out" "$(addr gold)")" "28"
check "smith takes 5 wood" "$(val "$out" "$(addr lumber)")" "19"

# 8. the priestess teaches Heal
pokes="20:$(addr gold)=32"
out=$(run 200 "$START,20:R,75:,76:U,131:,135:B,137:,145:A,147:" "$pokes" "$(addr flags),$(addr gold)")
check "priestess teaches the heal spell" "$(val "$out" "$(addr flags)")" "01"
check "the lesson costs 10 gold" "$(val "$out" "$(addr gold)")" "28"

# 9. fire bolt costs 2 MP and kills a slime in line
pokes="25:$(slot e_type 3)=1,25:$(slot e_x 3)=70,25:$(slot e_y 3)=C0,25:$(slot e_hp 3)=2"
out=$(run 60 "$START,30:A,32:" "$pokes" "$(addr mp),$(addr xp)")
check "fire bolt spends 2 MP" "$(val "$out" "$(addr mp)")" "02"
check "fire bolt kills the slime" "$(val "$out" "$(addr xp)")" "01"

# 10. Select opens the status page and Select closes it again
out=$(run 40 "$START,20:E,22:" "" "$(addr state)")
check "Select opens the status page" "$(val "$out" "$(addr state)")" "03"
"$RUN" "$ROM" --frames 40 --press "$START,20:E,22:" --ppm "$OUT/status.ppm" >/dev/null
out=$(run 60 "$START,20:E,22:,40:E,42:" "" "$(addr state)")
check "Select closes the status page" "$(val "$out" "$(addr state)")" "01"

# 11. resting at the shrine saves, and Continue on the title screen loads it. The battery file lives next to the ROM,
# so this runs on a private copy and never touches a save from real play.
priv=$(mktemp -d)
cp "$ROM" "$priv/save-test.nes"
pokes="20:$(addr gold)=32,20:$(addr level)=3"
"$RUN" "$priv/save-test.nes" --frames 170 --press "$START,20:R,75:,76:U,131:,135:B,137:,145:B,147:" --poke "$pokes" >/dev/null
out=$("$RUN" "$priv/save-test.nes" --frames 40 --press "10:E,12:" --peek "$(addr level),$(addr gold)" | grep -E '^(peek|after)')
check "Continue restores a saved game" "$(val "$out" "$(addr level)")" "03"

# 12. sound: the WAV dump is not silent
"$RUN" "$ROM" --frames 300 --press "$START,100:B,102:" --wav "$OUT/game.wav" >/dev/null
peak=$(python3 -I - "$OUT/game.wav" <<'PY'
import sys, wave, array
w = wave.open(sys.argv[1]); a = array.array('h'); a.frombytes(w.readframes(w.getnframes()))
print(max(abs(x) for x in a))
PY
)
[ "$peak" -gt 1000 ] && echo "ok:   audio is not silent (peak $peak)" || { echo "FAIL: audio silent (peak $peak)"; fails=$((fails + 1)); }

[ $fails -eq 0 ] && echo "game-test: all checks passed (screenshots in $OUT)" || { echo "game-test: $fails check(s) failed"; exit 1; }
