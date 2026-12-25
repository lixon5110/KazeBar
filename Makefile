CC ?= cc
CFLAGS ?= -O2
WARN = -Wall -Wextra -Werror -pedantic
BUILD = .build
KAZE_LANGUAGE ?= en
.PHONY: test core session smc delayed policy ui mac localization
test: core session smc delayed policy features stress lock recorder faults localization
localization:
	python3 Tests/LocalizationTests.py
core:
	@mkdir -p $(BUILD)
	$(CC) -std=c11 $(WARN) $(CFLAGS) -I Core Core/Fan.c Tests/FanTests.c -o $(BUILD)/core
	$(BUILD)/core
session:
	@mkdir -p $(BUILD)
	$(CC) -std=c11 $(WARN) $(CFLAGS) -I Core Core/Fan.c Core/Session.c Core/Policy.c Tests/SessionTests.c -pthread -o $(BUILD)/session
	$(BUILD)/session
ui:
	python3 Tests/PanelTests.py
	python3 Tests/InteractionTests.py webkit
mac:
	bash Tools/build.sh "$$(uname -m)" "$(KAZE_LANGUAGE)"
smc:
	@mkdir -p $(BUILD)
	$(CC) -std=c11 $(WARN) $(CFLAGS) -I Core Core/Fan.c Core/SMC.c Tests/SMCTests.c -o $(BUILD)/smc
	$(BUILD)/smc
delayed:
	@mkdir -p $(BUILD)
	$(CC) -std=c11 $(WARN) $(CFLAGS) -I Core Core/Fan.c Tests/DelayedTests.c -o $(BUILD)/delayed
	$(BUILD)/delayed

policy:
	@mkdir -p $(BUILD)
	$(CC) -std=c11 $(WARN) $(CFLAGS) -I Core Core/Policy.c Tests/PolicyTests.c -o $(BUILD)/policy
	$(BUILD)/policy

.PHONY: features
features:
	@mkdir -p $(BUILD)
	$(CC) -std=c11 $(WARN) $(CFLAGS) -I Core Core/Fan.c Core/Policy.c Core/Features.c Tests/FeatureTests.c -o $(BUILD)/features
	$(BUILD)/features

.PHONY: stress
stress:
	@mkdir -p $(BUILD)
	$(CC) -std=c11 $(WARN) $(CFLAGS) -I Core Core/Fan.c Core/Policy.c Core/Features.c Tests/StressTests.c -o $(BUILD)/stress
	$(BUILD)/stress

.PHONY: lock
lock:
	@mkdir -p $(BUILD)
	$(CC) -std=c11 $(WARN) $(CFLAGS) -I Native Native/GuardLock.c Tests/LockTests.c -o $(BUILD)/lock
	$(BUILD)/lock

.PHONY: recorder
recorder:
	python3 Tests/RecorderTests.py

.PHONY: faults
faults:
	@mkdir -p $(BUILD)
	$(CC) -std=c11 $(WARN) $(CFLAGS) -I Core Core/Fan.c Tests/FaultTests.c -o $(BUILD)/faults
	$(BUILD)/faults

.PHONY: coverage
coverage:
	bash Tests/Coverage.sh

# Optional real-time regression, intentionally separate from fast unit tests.
.PHONY: realtime
realtime:
	@mkdir -p $(BUILD)
	$(CC) -std=c11 $(WARN) $(CFLAGS) -I Core Core/Fan.c Core/Session.c Core/Policy.c Tests/RealtimeTests.c -pthread -o $(BUILD)/realtime
	bash Tests/Realtime.sh "$(BUILD)/realtime"
