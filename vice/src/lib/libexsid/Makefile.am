if WINDOWS_COMPILE
EXSID_SHLIBEXT = \".dll\"
else
if MACOS_COMPILE
EXSID_SHLIBEXT = \".dylib\"
else
EXSID_SHLIBEXT = \".so\"
endif
endif

AM_CPPFLAGS = \
	@VICE_CPPFLAGS@ \
	@ARCH_INCLUDES@ \
	-I$(top_builddir)/src \
	-I$(top_srcdir)/src \
	-I$(top_srcdir)/src/lib/libexsid \
	-DEXSID_THREADED=1 \
	-DHAVE_BUILTIN_EXPECT=1 \
	-DHAVE_FTD2XX=1 \
	-DHAVE_FTDI=1 \
	-DSHLIBEXT=$(EXSID_SHLIBEXT) \
	$(FTDI_CFLAGS)

AM_CFLAGS = @VICE_CFLAGS@
AM_LDFLAGS = @VICE_LDFLAGS@

noinst_LIBRARIES = libexsid.a

libexsid_a_SOURCES = \
	exSID.c \
	exSID_ftdiwrap.c

noinst_HEADERS = \
	exSID.h \
	exSID_defs.h \
	exSID_ftdiwrap.h