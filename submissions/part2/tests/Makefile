CROSS=riscv32-unknown-linux-gnu-
CC=gcc
CXX=g++
OBJCOPY=objcopy
CFLAGS=-O0 -T./lds.ld -Ilib -Llib -Wall -march=rv32imafd -mabi=ilp32d -static -nostdlib
SOURCES_CPP=$(wildcard *.cpp)
OUT=$(patsubst %.cpp,%.elf,$(SOURCES_CPP))

all: 
	$(MAKE) -C lib
	$(MAKE) $(OUT)

%.elf: %.cpp Makefile $(STARTFILES)
	$(CROSS)$(CXX) $(CFLAGS) -o $@ $< $(STARTFILES) -lgcc -ltinyc

.PHONY: clean

clean:
	$(MAKE) -C lib clean
	rm -f $(OUT)
