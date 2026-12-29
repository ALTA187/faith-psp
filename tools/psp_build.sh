#!/bin/bash
# Builds the PSP program. Run inside WSL (mvpsp): bash tools/psp_build.sh [test]
cd "$(dirname "$0")/.." || exit 1
export PSPDEV=/opt/pspdev PATH=/opt/pspdev/bin:$PATH
O=work/psp; X=""; B=""; [ "$1" = test ] && { O=work/psptest; X="-DTESTHOOK -DBOT"; B=bot; }
mkdir -p $O
S=$(psp-config --pspsdk-path)
F="-O2 -G0 -Wall -Wextra -Wno-unused-parameter -Wno-misleading-indentation -Wdouble-promotion -std=gnu11 -D_PSP_FW_VERSION=660 -I$S/include $X"
for f in vm inst path gfx fn snd plat_psp $B; do psp-gcc $F -c src/$f.c -o $O/$f.o || touch $O/fail & done
wait
[ -e $O/fail ] && { rm $O/fail; exit 1; }
psp-gcc -O2 -G0 -L$S/lib -specs=$S/lib/prxspecs -Wl,-q,-T$S/lib/linkfile.prx -Wl,-zmax-page-size=128 $O/*.o $S/lib/prxexports.o \
  -lz -lm -lpspgu -lpspge -lpspdisplay -lpspctrl -lpspaudio -lpsppower -lpsprtc -lpspdebug -lpspsdk -o $O/faith.elf || exit 1
psp-fixup-imports $O/faith.elf && psp-prxgen $O/faith.elf $O/faith.prx || exit 1
mksfoex -d MEMSIZE=1 -s DISC_ID=FAITH0001 'FAITH: The Unholy Trinity' $O/PARAM.SFO || exit 1
I=NULL; P=NULL; [ -f art/ICON0.PNG ] && I=art/ICON0.PNG; [ -f art/PIC1.PNG ] && P=art/PIC1.PNG
pack-pbp $O/EBOOT.PBP $O/PARAM.SFO $I NULL NULL $P NULL $O/faith.prx NULL | tail -1
psp-size $O/faith.elf; ls -l $O/EBOOT.PBP
