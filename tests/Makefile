# MIT License

# Copyright (c) 2026 notweerdmonk

# Permission is hereby granted, free of charge, to any person obtaining a copy
# of this software and associated documentation files (the "Software"), to deal
# in the Software without restriction, including without limitation the rights
# to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
# copies of the Software, and to permit persons to whom the Software is
# furnished to do so, subject to the following conditions:

# The above copyright notice and this permission notice shall be included in all
# copies or substantial portions of the Software.

# THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
# IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
# FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
# AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
# LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
# OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
# SOFTWARE.

.DEFAULT_GOAL= all

define log
echo "\033[96m"$(1)"\033[0m"
endef

define success
echo "\033[92m"$(1)"\033[0m"
endef

define failure
echo "\033[91m"$(1)"\033[0m"
endef

CXX_VERSION := c++2a
C_VERSION := c11

PROJECT_ROOT ?= $(realpath ..)

TESTS_DIR := $(PROJECT_ROOT)/tests

INCLUDE_DIRS := $(PROJECT_ROOT) $(CURDIR)

INCLUDE_FLAGS := $(addprefix -I,$(INCLUDE_DIRS))

INCLUDE_FILES := $(foreach dir,$(INCLUDE_DIRS),$(wildcard $(dir)/*.hpp))
INCLUDE_FILES += $(foreach dir,$(INCLUDE_DIRS),$(wildcard $(dir)/*.h))

GNU_WARNINGS := -Wall -Wextra -Werror -Wno-implicit-fallthrough
CFLAGS :=

DEBUG := $(strip $(DEBUG))
ifneq ($(DEBUG),)
CFLAGS += -ggdb3 --save-temps
ifeq ($(DEBUG),DEBUG)
CFLAGS += -DDEBUG_LEVEL=1
endif
ifeq ($(DEBUG),LOGS)
CFLAGS += -DDEBUG_LEVEL=2
endif
endif

ifneq ($(strip $(EXPLOIT_ARCH)),)
CFLAGS += -DEXP_ARCH=EXP_ARCH_$(EXPLOIT_ARCH)
NO_OPTIMIZE := 1
endif
ifneq ($(strip $(EXPLOIT_SYSCALLS)),)
CFLAGS += -DEXP_SYSCALLS=$(EXPLOIT_SYSCALLS)
NO_OPTIMIZE := 1
endif

ifneq ($(NO_OPTIMIZE),)
OPTMIZATION = -O0
undefine NO_OPTIMIZE
endif

# Linux targets

LINUX_C_SOURCES := ctest.c logmore.c

LINUX_C_OBJECTS := $(subst .c,.o,$(LINUX_C_SOURCES))

LINUX_CXX_SOURCES := cctest.cc

LINUX_CXX_OBJECTS := $(subst .cc,.o,$(LINUX_CXX_SOURCES))

LINUX_C_TARGETS := ctest

LINUX_CXX_TARGETS := cctest

all: linux ctestwin cctestwin

linux: $(LINUX_C_TARGETS) $(LINUX_CXX_TARGETS)

%.o: %.c
	gcc $(GNU_WARNINGS) -std=$(C_VERSION) $(CFLAGS) $(INCLUDE_FLAGS) -c $< -o $@

%.o: %.cc
	g++ $(GNU_WARNINGS) -std=$(CXX_VERSION) $(CFLAGS) $(INCLUDE_FLAGS) -c $< -o $@

$(LINUX_C_OBJECTS): $(INCLUDE_FILES)

ctest: ctest.o logmore.o
	gcc $(GNU_WARNINGS) -std=$(C_VERSION) $(CFLAGS) $(INCLUDE_FLAGS) $^ -o $@

$(LINUX_CXX_OBJECTS): $(INCLUDE_FILES)

cctest: cctest.o
	g++ $(GNU_WARNINGS) -std=$(CXX_VERSION) $(CFLAGS) $(INCLUDE_FLAGS) $^ -o $@

# Log verifier

LOGVERIFIER_DIR := verifier

LOGVERIFIER_BIN := logverifier

LOGVERIFIER := $(LOGVERIFIER_DIR)/$(LOGVERIFIER_BIN)

$(LOGVERIFIER_DIR):
	$(MAKE) -C $(LOGVERIFIER_DIR)

$(LOGVERIFIER_BIN): $(LOGVERIFIER_DIR)

LOGVERIFIER_REGEX_FLAGS := -r '^integers:[[:space:]]+-?[0-9]+([[:space:]]+-?[0-9]+)*[[:space:]]*$$$$' -r '^fractions:[[:space:]]+-?[0-9]+\.?[0-9]+([[:space:]]+-?[0-9]+\.?[0-9]+)*[[:space:]]*$$$$' -r '^test log:[[:space:]]+[^:]+:[[:space:]]*[0-9]+-[0-9]+[[:space:]]*:[[:space:]]*-?[0-9]+[[:space:]]*:[[:space:]]*[0-9]{2}-[0-9]{2}-[0-9]{4}:[[:space:]]*[0-9]{2}:[0-9]{2}:[0-9]{2}:[[:space:]]*-?[0-9]+[[:space:]]*$$$$'


verify-ctest: ctest $(LOGVERIFIER_BIN)
	@$(call log,"[*] $< verification")
	-@$(TESTS_DIR)/$< -v 2>&1 | $(LOGVERIFIER) $(LOGVERIFIER_REGEX_FLAGS);
	@status=$$?; \
	$(call log,"[*] logverifier exit status for $<: $$status"); \
	if [ $$status -eq 0 ]; then \
		$(call success,"[+] $< verification passed"); \
	else \
		$(call failure,"[!] $< verification passed"); \
	fi

verify-cctest: cctest $(LOGVERIFIER_BIN)
	@$(call log,"[*] $< verification")
	-@$(TESTS_DIR)/$< -v 2>&1 | $(LOGVERIFIER) $(LOGVERIFIER_REGEX_FLAGS);
	@status=$$?; \
	$(call log,"[*] logverifier exit status for $<: $$status"); \
	if [ $$status -eq 0 ]; then \
		$(call success,"[+] $< verification passed"); \
	else \
		$(call failure,"[!] $< verification passed"); \
	fi

verify: verify-ctest verify-cctest

clean-tests-linux:
	-$(RM) \
		$(LINUX_C_OBJECTS) \
		$(LINUX_CXX_OBJECTS) \
		$(LINUX_CXX_OBJECTS:.o=.ii) \
		$(LINUX_CXX_OBJECTS:.o=.s) \
		$(LINUX_C_TARGETS) \
		$(LINUX_CXX_TARGETS) \
		$(LINUX_C_OBJECTS:.o=.i) \
		$(LINUX_C_OBJECTS:.o=.s)

# Windows targets

INCLUDE_FLAGS_MSVC := $(foreach include_dir, $(INCLUDE_DIRS), /I$(include_dir))

cctestwin: ../loge.hpp fdlogger.hpp filelogger.hpp cctest.cc
	cl.exe /EHsc $(INCLUDE_FLAGS_MSVC) cctest.cc /Fe: $@

ctestwin: ../loge.hpp ctest.c logmore.c
	cl.exe $(INCLUDE_FLAGS_MSVC) ctest.c logmore.c /Fe: $@

clean-tests-win:
	-$(RM) test.obj logmore.obj ctestwin.exe cctestwin.exe

clean-logverifier:
	$(MAKE) -C $(LOGVERIFIER_DIR) clean

# Common targets

clean: clean-tests-linux clean-tests-win

.PHONY: $(LOGVERIFIER_DIR)
