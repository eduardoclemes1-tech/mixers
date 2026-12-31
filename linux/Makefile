CXX      ?= g++
MOC      ?= $(shell for p in "$$(pkg-config --variable=libexecdir Qt6Core 2>/dev/null)/moc" /usr/lib/qt6/libexec/moc /usr/lib/qt6/moc $$(command -v moc-qt6 2>/dev/null) $$(command -v moc 2>/dev/null); do [ -x "$$p" ] && echo "$$p" && break; done)
PKG_CFG  ?= pkg-config

BUILD_DIR := build
TARGET    := $(BUILD_DIR)/mixers
TEST_BIN  := $(BUILD_DIR)/mixers_tests

APP_PKGS  := Qt6Core Qt6Gui Qt6Widgets Qt6DBus Qt6Network libpulse x11
TEST_PKGS := Qt6Core Qt6Gui Qt6Widgets Qt6DBus Qt6Network Qt6Test libpulse x11

QT_CFLAGS  := $(shell $(PKG_CFG) --cflags $(APP_PKGS))
QT_LDFLAGS := $(shell $(PKG_CFG) --libs $(APP_PKGS))
TEST_CFLAGS  := $(shell $(PKG_CFG) --cflags $(TEST_PKGS))
TEST_LDFLAGS := $(shell $(PKG_CFG) --libs $(TEST_PKGS))

CXXFLAGS ?= -std=c++20 -O2 -Wall -Wextra -Wno-unused-parameter -fPIC -MMD -MP

COMMON_SRCS := \
	src/AppLog.cpp \
	src/controls/Icons.cpp \
	src/controls/VolumeSliderControl.cpp \
	src/controls/OsdWindow.cpp \
	src/services/SettingsService.cpp \
	src/services/ThemeService.cpp \
	src/services/OpenAppsService.cpp \
	src/services/AudioService.cpp \
	src/services/AutoAudioSwitchService.cpp \
	src/services/MediaInfoService.cpp \
	src/services/IconService.cpp \
	src/services/HotkeyService.cpp \
	src/services/TrayService.cpp \
	src/services/InstallationService.cpp \
	src/services/UpdateService.cpp \
	src/services/ZefirBridgeService.cpp

UI_SRCS := \
	src/ui/MainWindow.cpp \
	src/ui/MainWindow_Audio.cpp \
	src/ui/MainWindow_AutoAudio.cpp \
	src/ui/MainWindow_Settings.cpp \
	src/main.cpp

TEST_SRCS := \
	tests/CoreServicesTests.cpp

MOC_HEADERS := \
	src/controls/VolumeSliderControl.h \
	src/controls/OsdWindow.h \
	src/services/ThemeService.h \
	src/services/OpenAppsService.h \
	src/services/AudioService.h \
	src/services/HotkeyService.h \
	src/services/TrayService.h \
	src/services/UpdateService.h \
	src/services/ZefirBridgeService.h \
	src/ui/MainWindow.h

MOC_SRCS := $(patsubst src/%.h,$(BUILD_DIR)/moc/%.cpp,$(MOC_HEADERS))
COMMON_OBJS := $(patsubst %.cpp,$(BUILD_DIR)/%.o,$(COMMON_SRCS))
UI_OBJS     := $(patsubst %.cpp,$(BUILD_DIR)/%.o,$(UI_SRCS))
MOC_OBJS    := $(patsubst $(BUILD_DIR)/%.cpp,$(BUILD_DIR)/%.o,$(MOC_SRCS))
TEST_OBJ    := $(BUILD_DIR)/tests/CoreServicesTests.o
TEST_MOC    := $(BUILD_DIR)/moc/tests_CoreServicesTests.moc

DEPS := $(COMMON_OBJS:.o=.d) $(UI_OBJS:.o=.d) $(MOC_OBJS:.o=.d) $(TEST_OBJ:.o=.d)
-include $(DEPS)

.DEFAULT_GOAL := all
.PHONY: all test run install uninstall clean

all: $(TARGET)

$(BUILD_DIR)/moc/%.cpp: src/%.h
	@mkdir -p "$(dir $@)"
	"$(MOC)" "$<" -o "$@"

$(BUILD_DIR)/%.o: %.cpp
	@mkdir -p "$(dir $@)"
	$(CXX) $(CXXFLAGS) $(QT_CFLAGS) -Isrc -c "$<" -o "$@"

$(BUILD_DIR)/moc/%.o: $(BUILD_DIR)/moc/%.cpp
	@mkdir -p "$(dir $@)"
	$(CXX) $(CXXFLAGS) $(QT_CFLAGS) -Isrc -c "$<" -o "$@"

$(TARGET): $(COMMON_OBJS) $(UI_OBJS) $(MOC_OBJS)
	@mkdir -p "$(BUILD_DIR)"
	$(CXX) $(CXXFLAGS) -o "$@" $^ $(QT_LDFLAGS)

$(TEST_MOC): tests/CoreServicesTests.cpp
	@mkdir -p "$(dir $@)"
	"$(MOC)" "$<" -o "$@"

$(TEST_OBJ): tests/CoreServicesTests.cpp $(TEST_MOC)
	@mkdir -p "$(dir $@)"
	$(CXX) $(CXXFLAGS) $(TEST_CFLAGS) -Isrc -I"$(BUILD_DIR)/moc" -c "$<" -o "$@"

$(TEST_BIN): $(COMMON_OBJS) $(filter-out $(BUILD_DIR)/moc/ui/MainWindow.o,$(MOC_OBJS)) $(TEST_OBJ)
	@mkdir -p "$(BUILD_DIR)"
	$(CXX) $(CXXFLAGS) -o "$@" $^ $(TEST_LDFLAGS)

test: $(TEST_BIN)
	QT_QPA_PLATFORM=offscreen QT_QPA_PLATFORMTHEME="" "./$(TEST_BIN)"

run: $(TARGET)
	"./$(TARGET)"

install: $(TARGET)
	mkdir -p "$$HOME/.local/bin" "$$HOME/.local/share/applications" "$$HOME/.local/share/icons/hicolor/256x256/apps"
	cp -f "$(TARGET)" "$$HOME/.local/bin/mixers"
	chmod +x "$$HOME/.local/bin/mixers"
	"$$HOME/.local/bin/mixers" --install-assets || true

uninstall:
	@if [ -x "$$HOME/.local/bin/mixers" ]; then "$$HOME/.local/bin/mixers" --uninstall --quiet; fi
	rm -f "$$HOME/.local/bin/mixers" "$$HOME/.local/share/applications/mixers.desktop" "$$HOME/.local/share/icons/hicolor/256x256/apps/mixers.png" "$$HOME/.config/autostart/mixers.desktop"

clean:
	rm -rf "$(BUILD_DIR)"
