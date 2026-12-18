# Emberwatch build. ca65/ld65 come from CC65_BIN (default: ~/toolchains/cc65-src/bin, else PATH).
CC65_BIN ?= $(HOME)/toolchains/cc65-src/bin
CA65 := $(shell [ -x $(CC65_BIN)/ca65 ] && echo $(CC65_BIN)/ca65 || echo ca65)
LD65 := $(shell [ -x $(CC65_BIN)/ld65 ] && echo $(CC65_BIN)/ld65 || echo ld65)
OUT  := ../build/game
SRCS := $(wildcard src/*.s)
OBJS := $(SRCS:src/%.s=$(OUT)/%.o)

all: $(OUT)/hollowdeep.nes

$(OUT)/blocks.txt: tools/blocks.py tools/font.py
	@mkdir -p $(OUT)
	python3 tools/blocks.py $@

$(OUT)/tiles.chr: assets/chr/tiles.txt $(OUT)/blocks.txt tools/chr.py tools/font.py
	python3 tools/chr.py $@ assets/chr/tiles.txt $(OUT)/blocks.txt

$(OUT)/world.inc: tools/world.py
	@mkdir -p $(OUT)
	python3 tools/world.py $@ $(OUT)/world.png

$(OUT)/music.inc: assets/music.txt tools/music.py
	@mkdir -p $(OUT)
	python3 tools/music.py $< $@

$(OUT)/%.o: src/%.s $(wildcard src/inc/*.s) $(OUT)/tiles.chr $(OUT)/world.inc $(OUT)/music.inc
	@mkdir -p $(OUT)
	$(CA65) -g -I $(OUT) $(if $(START),-D START_ROOM=$(START)) -o $@ $<

$(OUT)/hollowdeep.nes: $(OBJS) cfg/mmc3.cfg
	$(LD65) -C cfg/mmc3.cfg -Ln $(OUT)/labels.txt -m $(OUT)/hollowdeep.map -o $@ $(OBJS)

clean:
	rm -rf $(OUT)
.PHONY: all clean
