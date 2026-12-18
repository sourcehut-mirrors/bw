
CPPFLAGS= -D_XOPEN_SOURCE=600 -D_LARGEFILE64_SOURCE \
		-D_FILE_OFFSET_BITS=64

LDIR?=	/opt/bw/lib
IDIR?=	/opt/bw/include
ITIME= ../time_and_date
SYSINFO= ../sysinfo

LIBS= -lgmp -lcrypto -lm

SRCS = ../sysinfo/sysinfo.c ../sysinfo/endian.c \
	../time_and_date/tdiff.c fgruenberger.c

OBJS = ../sysinfo/sysinfo.o ../sysinfo/endian.o \
	../time_and_date/tdiff.o fgruenberger.o

.c.o:
	$(CC) -c -o $@ $< $(CFLAGS) -I$(IDIR) -I$(ITIME) -I$(SYSINFO) $(CPPFLAGS)

fgruenberger: $(OBJS)
	$(CC) -o $@ $(OBJS) $(CFLAGS) -Wl,-rpath=$(LDIR) \
	-Wl,-enable-new-dtags $(CPPFLAGS) -L$(LDIR) $(LIBS)

clean:
		rm -f $(OBJS) fgruenberger
