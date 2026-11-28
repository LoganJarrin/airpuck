# Host-side unit tests for the hardware-independent firmware core.
#   make            build and run the tests
#   make coverage   run with clang source coverage and print a per-file report
CORE := ../../components/airpuck_core
SRCS := $(wildcard $(CORE)/src/*.c)
TESTS := $(filter-out run_tests.c,$(wildcard test_*.c))
HAVE_UI := $(wildcard $(CORE)/src/ui.c)
CFLAGS := -std=c11 -Wall -Wextra -Werror -O1 -g -I$(CORE)/include $(if $(HAVE_UI),-DWITH_UI,)
BUILD := build

.PHONY: test coverage clean
test: $(BUILD)/run_tests
	./$(BUILD)/run_tests

$(BUILD)/run_tests: run_tests.c $(TESTS) $(SRCS) check.h
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -o $@ run_tests.c $(TESTS) $(SRCS) -lm

coverage:
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -fprofile-instr-generate -fcoverage-mapping -o $(BUILD)/run_cov run_tests.c $(TESTS) $(SRCS) -lm
	LLVM_PROFILE_FILE=$(BUILD)/cov.profraw ./$(BUILD)/run_cov
	xcrun llvm-profdata merge -sparse $(BUILD)/cov.profraw -o $(BUILD)/cov.profdata
	xcrun llvm-cov report ./$(BUILD)/run_cov -instr-profile=$(BUILD)/cov.profdata $(SRCS)

clean:
	rm -rf $(BUILD)
