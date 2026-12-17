# Emberwatch build. ca65/ld65 come from CC65_BIN (default: ~/toolchains/cc65-src/bin, else PATH).
CC65_BIN ?= $(HOME)/toolchains/cc65-src/bin
CA65 := $(shell [ -x $(CC65_BIN)/ca65 ] && echo $(CC65_BIN)/ca65 || echo ca65)
LD65 := $(shell [ -x $(CC65_BIN)/ld65 ] && echo $(CC65_BIN)/ld65 || echo ld65)
OUT  := ../build/game
SRCS := $(wildcard src/*.s)
OBJS := $(SRCS:src/%.s=$(OUT)/%.o)

all: $(OUT)/emberwatch.nes

$(OUT)/tiles.chr: assets/chr/tiles.txt tools/chr.py
	@mkdir -p $(OUT)
	python3 tools/chr.py $< $@

$(OUT)/rooms.inc: assets/rooms.txt tools/rooms.py
	@mkdir -p $(OUT)
	python3 tools/rooms.py $< $@

$(OUT)/music.inc: assets/music.txt tools/music.py
	@mkdir -p $(OUT)
	python3 tools/music.py $< $@

$(OUT)/%.o: src/%.s $(wildcard src/inc/*.s) $(OUT)/tiles.chr $(OUT)/rooms.inc $(OUT)/music.inc
	@mkdir -p $(OUT)
	$(CA65) -g -I $(OUT) -o $@ $<

$(OUT)/emberwatch.nes: $(OBJS) cfg/mmc3.cfg
	$(LD65) -C cfg/mmc3.cfg -Ln $(OUT)/labels.txt -m $(OUT)/emberwatch.map -o $@ $(OBJS)

clean:
	rm -rf $(OUT)
.PHONY: all clean
