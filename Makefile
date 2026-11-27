VERSION ?= 0.1.0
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

.PHONY: all sanitize test install uninstall clean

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
	rm -f $(TARGET) $(TEST_TARGET)
TEST_TARGET := test_decor
TEST_SRCS := tests/test_main.cpp src/decor_theme.cpp src/decor_render.cpp
TEST_CFLAGS := $(shell $(PKG_CONFIG) --cflags pangocairo glib-2.0)
TEST_LIBS := $(shell $(PKG_CONFIG) --libs pangocairo glib-2.0) -lm

$(TEST_TARGET): $(TEST_SRCS) src/decor_theme.hpp src/decor_render.hpp
	$(CXX) $(CXXFLAGS) -std=c++20 -Wall -Wextra $(TEST_CFLAGS) -o $@ $(TEST_SRCS) $(TEST_LIBS)

sanitize:
	$(MAKE) CXXFLAGS="-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer" LDFLAGS="-fsanitize=address,undefined" clean $(TARGET) $(TEST_TARGET)

test: $(TEST_TARGET)
	LSAN_OPTIONS=suppressions=tests/lsan.supp ./$(TEST_TARGET) --verbose
