EE_BIN    = PS2TESTTOOL-unpacked.ELF
EE_OBJS   = main.o gfx.o art.o input.o camera.o jpeg_small.o party.o info.o video.o sound.o usbd_irx.o usbinput_irx.o cardinfo_irx.o party_irx.o sysinfo_irx.o libsd_irx.o audsrv_irx.o
EE_INCS   = -I$(GSKIT)/include -I$(PS2SDK)/ports/include
EE_OPTFLAGS = -Os -ffunction-sections -fdata-sections
EE_LDFLAGS = -Wl,--gc-sections -L$(GSKIT)/lib -L$(PS2SDK)/ports/lib -s
EE_LIBS   = -lgskit -ldmakit -lpad -ljpeg -laudsrv -lcdvd -ldebug -lpatches -lm

all: PS2TESTTOOL.ELF
PS2TESTTOOL.ELF: $(EE_BIN)
	ps2-packer-lite $< $@
clean:
	rm -f PS2TESTTOOL.ELF $(EE_BIN) $(EE_OBJS) usbd_irx.c usbinput_irx.c cardinfo_irx.c party_irx.c sysinfo_irx.c libsd_irx.c audsrv_irx.c
	$(MAKE) -C iop clean
	$(MAKE) -C iop-card clean
	$(MAKE) -C iop-party clean
	$(MAKE) -C iop-sys clean
art.o: EE_OPTFLAGS += -O2
$(EE_OBJS): art.h font.h gfx.h input.h camera.h iop/usbinput.h iop-card/cardinfo.h party.h iop-party/party.h info.h video.h sound.h iop-sys/sysinfo.h

usbd_irx.c: $(PS2SDK)/iop/irx/usbd.irx
	bin2c $< $@ usbd_irx
usbinput_irx.c: iop/usbinput.irx
	bin2c $< $@ usbinput_irx
iop/usbinput.irx: iop/usbinput.c iop/usbinput.h iop/imports.lst
	$(MAKE) -C iop

cardinfo_irx.c: iop-card/cardinfo.irx
	bin2c $< $@ cardinfo_irx
iop-card/cardinfo.irx: iop-card/cardinfo.c iop-card/cardinfo.h iop-card/imports.lst iop-card/irx_imports.h
	$(MAKE) -C iop-card

libsd_irx.c: $(PS2SDK)/iop/irx/libsd.irx
	bin2c $< $@ libsd_irx
audsrv_irx.c: $(PS2SDK)/iop/irx/audsrv.irx
	bin2c $< $@ audsrv_irx
party_irx.c: iop-party/party.irx
	bin2c $< $@ party_irx
iop-party/party.irx: iop-party/party.c iop-party/party.h iop-party/imports.lst iop-party/irx_imports.h
	$(MAKE) -C iop-party

sysinfo_irx.c: iop-sys/sysinfo.irx
	bin2c $< $@ sysinfo_irx
iop-sys/sysinfo.irx: iop-sys/sysinfo.c iop-sys/sysinfo.h iop-sys/imports.lst iop-sys/irx_imports.h
	$(MAKE) -C iop-sys

include $(PS2SDK)/samples/Makefile.pref
include $(PS2SDK)/samples/Makefile.eeglobal
