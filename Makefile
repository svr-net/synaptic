# Direct compiler build without CMake. Zero external dependencies.
#
#   make                 # build/make/synaptic and build/make/test_synaptic with g++
#   make CXX=clang++     # same with clang
#   make test            # build and run the test binary
#
# Two commands make a `synaptic` without `read_into`, whose reader is a Synaptic program (docs/building.md):
#   sh library/embed.sh > library.cpp
#   g++ -std=c++20 -O2 -DSYNAPTIC_FIRST -ffp-contract=off -Iinclude -Isrc src/*.cpp library.cpp -o synaptic -pthread
CXX      ?= g++
CXXSTD   ?= -std=c++20
CXXFLAGS ?= -O2
WARN     := -Wall -Wextra -Wpedantic
BUILD    ?= build/make
EXAMPLES := $(abspath examples)

LIB_SRCS  := $(filter-out src/main.cpp,$(wildcard src/*.cpp))
TEST_SRCS := $(wildcard tests/*.cpp)
LIB_OBJS  := $(LIB_SRCS:%.cpp=$(BUILD)/%.o) $(BUILD)/library.o
TEST_OBJS := $(TEST_SRCS:%.cpp=$(BUILD)/%.o)
FLAGS     := $(CXXSTD) $(CXXFLAGS) $(WARN) -pthread -Iinclude -Isrc -Itests \
             -DSYNAPTIC_EXAMPLES_DIR='"$(EXAMPLES)"'

.PHONY: all test clean fineweb-cache
all: $(BUILD)/synaptic $(BUILD)/test_synaptic

$(BUILD)/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(FLAGS) -MMD -MP -c $< -o $@

# The library's modules, written in Synaptic, go into the compiler as text.
$(BUILD)/library.cpp: library/embed.sh $(wildcard library/*.synaptic)
	@mkdir -p $(dir $@)
	sh library/embed.sh > $@

$(BUILD)/library.o: $(BUILD)/library.cpp
	$(CXX) $(FLAGS) -c $< -o $@

# The reader of texts, a program in Synaptic: a first `synaptic` makes C++ of it, which goes into the others.
$(BUILD)/synaptic_first: $(LIB_OBJS) src/main.cpp
	$(CXX) $(FLAGS) -DSYNAPTIC_FIRST=1 $^ -o $@

$(BUILD)/reading.cpp: $(BUILD)/synaptic_first src/reading.synaptic
	$(BUILD)/synaptic_first emit-cpp src/reading.synaptic --part reading_program -o $@

$(BUILD)/reading.o: $(BUILD)/reading.cpp
	$(CXX) $(CXXSTD) -O2 -w -ffp-contract=off -pthread -Iinclude -c $< -o $@

$(BUILD)/synaptic: $(LIB_OBJS) $(BUILD)/reading.o $(BUILD)/src/main.o
	$(CXX) $(FLAGS) $^ -o $@

$(BUILD)/test_synaptic: $(LIB_OBJS) $(BUILD)/reading.o $(TEST_OBJS)
	$(CXX) $(FLAGS) $^ -o $@

test: $(BUILD)/test_synaptic
	$(BUILD)/test_synaptic

clean:
	rm -rf $(BUILD)

# The FineWeb-Edu samples, as the datasets server answers, downloaded once into .cache/fineweb (git-ignored) and reused from
# then on by every docker build (passed as the Dockerfile's fineweb stage) and by CI (which keeps them in the Actions cache).
# rows.json is 20 documents from the start of sample-10BT; large.json the first 8 of 8,000 tokens or more; larger.json the
# first 6 of 100,000 tokens or more (3 MB), which the quality gate reads whole (meaning/tests/quality/documents.txt). fineweb-cache
# downloads only a file that is missing, and keeps a download only when it holds rows with a text: a failure is tried five
# times more (the server may answer 500 for a while), then leaves no file, and builds pass over the checks that read it. HF_TOKEN,
# if set, is sent only to huggingface.co. With a new URL, change the key in .github/actions/fineweb/action.yml too.
FINEWEB_URL = https://datasets-server.huggingface.co/rows?dataset=HuggingFaceFW/fineweb-edu&config=sample-10BT&split=train&offset=0&length=20
FINEWEB_LARGE_URL = https://datasets-server.huggingface.co/filter?dataset=HuggingFaceFW/fineweb-edu&config=sample-10BT&split=train&where=%22token_count%22%3E%3D8000&offset=0&length=8
FINEWEB_LARGER_URL = https://datasets-server.huggingface.co/filter?dataset=HuggingFaceFW/fineweb-edu&config=sample-10BT&split=train&where=%22token_count%22%3E%3D100000&offset=0&length=6
fineweb-cache:
	@mkdir -p .cache/fineweb; \
	for pair in "rows.json $(FINEWEB_URL)" "large.json $(FINEWEB_LARGE_URL)" "larger.json $(FINEWEB_LARGER_URL)"; do \
	  set -- $$pair; f=.cache/fineweb/$$1; \
	  if [ -s $$f ]; then echo "fineweb: reusing $$f"; continue; fi; \
	  if curl -sSf --retry 5 --retry-delay 15 --retry-all-errors --max-time 300 $${HF_TOKEN:+-H "Authorization: Bearer $$HF_TOKEN"} -o $$f.part "$$2" && grep -q '"text"' $$f.part; then \
	    mv $$f.part $$f && echo "fineweb: downloaded $$f; reused from now on"; \
	  else rm -f $$f.part; echo "fineweb: no $$f (download failed; retried next time)"; fi; \
	done

-include $(LIB_OBJS:.o=.d) $(TEST_OBJS:.o=.d) $(BUILD)/src/main.d
