# Portable Makefile for nadir (Linux/macOS, no CMake required)
# Usage:
#   make                # Build library, CLI, and unit tests (portable scalar C++17)
#   make AVX2=1         # Build with AVX2 neural acceleration (_mm256_maddubs_epi16)
#   make test           # Build and run unit tests
#   make verify         # Also build optional Fathom verifier (build/verify_all)
#   make clean

CXX      ?= g++
CC       ?= gcc
AVX2     ?= 0
BUILD    ?= build

AVX_FLAGS :=
ifeq ($(AVX2),1)
AVX_FLAGS := -mavx2 -mbmi2
endif

CXXFLAGS_CORE := -std=c++17 -O3 $(AVX_FLAGS) -Wall -Wextra -Werror=return-type -Iinclude -Isrc
CXXFLAGS_DEC  := -std=c++17 -Os -Wall -Wextra -Wno-misleading-indentation -Wno-unused-variable -Wno-unused-function -Wno-unused-parameter -Wno-unused-but-set-variable -Wno-sign-compare -Wno-parentheses -Werror=return-type -Iinclude -Isrc
CFLAGS_FATHOM := -std=c11 -O2 -Wno-unused-parameter -Iverify/third_party/fathom
LDFLAGS       := -pthread

CORE_SRCS := src/core/tables.cpp src/core/registry.cpp src/core/repair_codec.cpp \
             src/nn/nndec_decoder.cpp src/nn/r50_overlay.cpp src/compat/tablebase.cpp
DEC_SRCS  := $(sort $(wildcard src/decoders/3p/*/*.cpp src/decoders/4p/*/*.cpp src/decoders/5p/*/*.cpp))

CORE_OBJS := $(patsubst %.cpp,$(BUILD)/obj/%.o,$(CORE_SRCS))
DEC_OBJS  := $(patsubst %.cpp,$(BUILD)/obj/%.o,$(DEC_SRCS))
FATHOM_SHIM_OBJ := $(BUILD)/obj/src/compat/fathom_compat.o

.PHONY: all test verify training clean

all: $(BUILD)/libnadir.a $(BUILD)/libnadir_fathom.a $(BUILD)/nadir_cli $(BUILD)/test_core

$(BUILD)/obj/src/decoders/%.o: src/decoders/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS_DEC) -c $< -o $@

$(BUILD)/obj/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS_CORE) -c $< -o $@

$(BUILD)/libnadir.a: $(CORE_OBJS) $(DEC_OBJS)
	@mkdir -p $(dir $@)
	ar rcs $@ $^

$(BUILD)/libnadir_fathom.a: $(FATHOM_SHIM_OBJ)
	@mkdir -p $(dir $@)
	ar rcs $@ $^

$(BUILD)/nadir_cli: cli/nadir_cli.cpp $(BUILD)/libnadir.a
	$(CXX) $(CXXFLAGS_CORE) $< $(BUILD)/libnadir.a $(LDFLAGS) -o $@

$(BUILD)/test_core: tests/test_core.cpp $(BUILD)/libnadir_fathom.a $(BUILD)/libnadir.a
	$(CXX) $(CXXFLAGS_CORE) $< $(BUILD)/libnadir_fathom.a $(BUILD)/libnadir.a $(LDFLAGS) -o $@

test: $(BUILD)/test_core
	./$(BUILD)/test_core tables

$(BUILD)/obj/verify/tbprobe.o: verify/third_party/fathom/tbprobe.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS_FATHOM) -c $< -o $@

$(BUILD)/obj/verify/oracle_fathom.o: verify/oracle_fathom.cpp
	@mkdir -p $(dir $@)
	$(CXX) -std=c++17 -O2 -Iverify/third_party/fathom -Isrc -c $< -o $@

verify: $(BUILD)/verify_all $(BUILD)/bench_vs_fathom

$(BUILD)/verify_all: verify/verify_all.cpp $(BUILD)/libnadir.a $(BUILD)/obj/verify/oracle_fathom.o $(BUILD)/obj/verify/tbprobe.o
	$(CXX) $(CXXFLAGS_CORE) -Iverify/third_party/fathom $^ $(LDFLAGS) -o $@

$(BUILD)/bench_vs_fathom: verify/bench_vs_fathom.cpp $(BUILD)/libnadir.a $(BUILD)/obj/verify/oracle_fathom.o $(BUILD)/obj/verify/tbprobe.o
	$(CXX) $(CXXFLAGS_CORE) -Iverify/third_party/fathom $^ $(LDFLAGS) -o $@

training: $(BUILD)/enumerate_corpus $(BUILD)/dump_features $(BUILD)/pack_nndec $(BUILD)/pack_r50_overlay $(BUILD)/build_r50_tier2

$(BUILD)/enumerate_corpus: training/enumerate_corpus.cpp $(BUILD)/obj/src/core/tables.o $(BUILD)/obj/verify/oracle_fathom.o $(BUILD)/obj/verify/tbprobe.o
	$(CXX) $(CXXFLAGS_CORE) -Iverify/third_party/fathom $^ $(LDFLAGS) -o $@

$(BUILD)/dump_features: training/dump_features.cpp $(BUILD)/libnadir.a $(BUILD)/obj/verify/oracle_fathom.o $(BUILD)/obj/verify/tbprobe.o
	$(CXX) $(CXXFLAGS_CORE) -Iverify/third_party/fathom $^ $(LDFLAGS) -o $@

$(BUILD)/pack_nndec: training/pack_nndec.cpp $(BUILD)/libnadir.a $(BUILD)/obj/verify/oracle_fathom.o $(BUILD)/obj/verify/tbprobe.o
	$(CXX) $(CXXFLAGS_CORE) -fopenmp -Wno-unused-parameter -Iverify/third_party/fathom $^ $(LDFLAGS) -o $@

$(BUILD)/pack_r50_overlay: training/pack_r50_overlay.cpp $(BUILD)/libnadir.a $(BUILD)/obj/verify/oracle_fathom.o $(BUILD)/obj/verify/tbprobe.o
	$(CXX) $(CXXFLAGS_CORE) -fopenmp -Iverify/third_party/fathom $^ $(LDFLAGS) -o $@

$(BUILD)/build_r50_tier2: training/build_r50_tier2.cpp $(BUILD)/libnadir.a $(BUILD)/obj/verify/oracle_fathom.o $(BUILD)/obj/verify/tbprobe.o
	$(CXX) $(CXXFLAGS_CORE) -Iverify/third_party/fathom $^ $(LDFLAGS) -o $@

clean:
	rm -rf $(BUILD)
