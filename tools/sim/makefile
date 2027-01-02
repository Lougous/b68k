OBJ=\
Musashi/softfloat/softfloat.o \
Musashi/m68kops.o \
Musashi/m68kcpu.o \
md.o \
sd.o \
mfp.o \
av.o \
io.o \
b68ksim.o

LD=gcc
CC=gcc
CFLAGS=-g -Wall -I. -DMUSASHI_CNF=\"m68kconf.h\"

.PHONY:	check

b68ksim: check $(OBJ)
	$(LD) -o$@ $(OBJ) -lm

check:
	@if [ ! -e Musashi ] ; then echo "you need to get https://github.com/kstenerud/Musashi.git" ; fi

Musashi/m68kops.o:	Musashi/m68kops.c

Musashi/m68kops.c:
	if [ -e Musashi/m68kconf.h ] ; then mv Musashi/m68kconf.h Musashi/m68kconf.h.bak ; fi
	gcc Musashi/m68kmake.c -o Musashi/m68kmake
	./Musashi/m68kmake Musashi Musashi/m68k_in.c

clean:
	rm -f $(OBJ) Musashi/m68kops.c b68ksim
