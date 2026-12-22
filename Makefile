CC ?= cc
CFLAGS ?= -O2
WARN = -Wall -Wextra -Werror -pedantic
BUILD = .build
.PHONY: test core session smc ui mac
test: core session smc
core:
	@mkdir -p $(BUILD)
	$(CC) -std=c11 $(WARN) $(CFLAGS) -I Core Core/Fan.c Tests/FanTests.c -o $(BUILD)/core
	$(BUILD)/core
session:
	@mkdir -p $(BUILD)
	$(CC) -std=c11 $(WARN) $(CFLAGS) -I Core Core/Fan.c Core/Session.c Tests/SessionTests.c -pthread -o $(BUILD)/session
	$(BUILD)/session
ui:
	python3 Tests/PanelTests.py
mac:
	bash Tools/build.sh
smc:
	@mkdir -p $(BUILD)
	$(CC) -std=c11 $(WARN) $(CFLAGS) -I Core Core/Fan.c Core/SMC.c Tests/SMCTests.c -o $(BUILD)/smc
	$(BUILD)/smc
