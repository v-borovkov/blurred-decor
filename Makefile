CXX ?= g++
PKG_CONFIG ?= pkg-config

PREFIX ?= /usr
LIBDIR ?= $(PREFIX)/lib64/wayfire
METADATADIR ?= $(PREFIX)/share/wayfire/metadata

CXXFLAGS ?= -O2 -g
WARN_FLAGS := -std=c++20 -Wall -Wextra -fPIC -DWLR_USE_UNSTABLE
WF_CFLAGS := $(shell $(PKG_CONFIG) --cflags wayfire wlroots-0.20 pixman-1 pangocairo glib-2.0)
WF_LIBS := $(shell $(PKG_CONFIG) --libs wayfire wlroots-0.20 pixman-1 pangocairo glib-2.0) -lGLESv2 -lm

TARGET := libblurred-decor.so
SRCS := src/decor_theme.cpp \
        src/decor_render.cpp \
        src/decor_plugin.cpp

.PHONY: all install uninstall clean

all: $(TARGET)

$(TARGET): $(SRCS) src/decor_theme.hpp src/decor_render.hpp
	$(CXX) $(CXXFLAGS) $(WARN_FLAGS) $(WF_CFLAGS) -shared -o $@ $(SRCS) $(WF_LIBS)

install: $(TARGET)
	install -Dm755 $(TARGET) $(DESTDIR)$(LIBDIR)/$(TARGET)
	install -Dm644 blurred-decor.xml $(DESTDIR)$(METADATADIR)/blurred-decor.xml

uninstall:
	rm -f $(DESTDIR)$(LIBDIR)/$(TARGET)
	rm -f $(DESTDIR)$(METADATADIR)/blurred-decor.xml

clean:
	rm -f $(TARGET)