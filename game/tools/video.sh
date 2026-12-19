#!/bin/sh
# Renders the README clips from the bot's playthrough: docs/media/hollowdeep.mp4 (with sound), hollowdeep.gif
# (silent, smaller) and title.png.
# Usage: video.sh ROM REPLAY HEADLESS WORKDIR OUTDIR
set -eu
rom=$1 replay=$2 headless=$3 work=$4 out=$5
fps=60.0988 # NTSC NES frame rate

rm -rf "$work"
mkdir -p "$work" "$out"
cp "$rom" "$work/play.nes" # a fresh copy next to no .sav, so the run starts from a new world

frames=$(wc -c <"$replay")
"$headless" "$work/play.nes" --frames "$frames" --replay "$replay" --rgb "$work/all.rgb" --wav "$work/all.wav" >/dev/null

raw="-f rawvideo -pix_fmt rgb24 -s 256x240 -framerate $fps -i $work/all.rgb"

# Scenes, in seconds of the run (the whole run is about 2:14; the ending is left out on purpose):
#   0-12    the surface: chopping trees, the crafting page
#   64-70   a lake, the crafting page again
#   76-90   down the stairs into the caves, slimes
#   118-130 the cave network and the Core Guardian fight
scenes="0 12 64 70 76 90 118 130"

# Builds "[0:v]trim..[v0];[0:a]atrim..[a0];...;[v0][a0]...concat" for the scene list.
vf="" af="" cat="" n=0
set -- $scenes
while [ $# -gt 1 ]; do
	vf="$vf[0:v]trim=start=$1:end=$2,setpts=PTS-STARTPTS[v$n];"
	af="$af[1:a]atrim=start=$1:end=$2,asetpts=PTS-STARTPTS[a$n];"
	cat="$cat[v$n][a$n]"
	n=$((n + 1))
	shift 2
done

# shellcheck disable=SC2086
ffmpeg -v error -y $raw -i "$work/all.wav" -filter_complex \
	"$vf$af${cat}concat=n=$n:v=1:a=1[v][a];[v]scale=768:720:flags=neighbor,format=yuv420p[vo];[a]afade=t=out:st=44:d=1.5[ao]" \
	-map "[vo]" -map "[ao]" -c:v libx264 -preset slow -crf 20 -c:a aac -b:a 128k -movflags +faststart "$out/hollowdeep.mp4"

# The GIF: three short scenes, no sound, 30 fps, doubled with nearest-neighbour; the NES palette fits in 256 colours.
gif_vf="[0:v]fps=30,select='between(t,0.4,7)+between(t,78,86)+between(t,121,127)',setpts=N/(30*TB),scale=512:480:flags=neighbor,split[a][b];[a]palettegen=stats_mode=diff[p];[b][p]paletteuse=dither=none"
# shellcheck disable=SC2086
ffmpeg -v error -y $raw -filter_complex "$gif_vf" -loop 0 "$out/hollowdeep.gif"

# A still of the title screen (frame 36) for link previews.
# shellcheck disable=SC2086
ffmpeg -v error -y $raw -vf "select=eq(n\,36),scale=768:720:flags=neighbor" -frames:v 1 "$out/title.png"

ls -l "$out"/hollowdeep.mp4 "$out"/hollowdeep.gif "$out"/title.png
