CXX      := g++
CXXFLAGS := -std=c++17 -Wall -Wextra -Wpedantic -g -Iinclude
LDFLAGS  :=

SRC_DIR   := src
TEST_DIR  := tests
BUILD_DIR := build
TARGET    := mini_shell

PARSER_TEST_BIN  := $(BUILD_DIR)/parser_tests
EXEC_TEST_BIN    := $(BUILD_DIR)/execution_tests
PROCESS_TEST_BIN := $(BUILD_DIR)/process_tests

SRCS     := $(wildcard $(SRC_DIR)/*.cpp)
LIB_SRCS := $(filter-out $(SRC_DIR)/main.cpp,$(SRCS))
LIB_OBJS := $(patsubst $(SRC_DIR)/%.cpp,$(BUILD_DIR)/%.o,$(LIB_SRCS))
MAIN_OBJ := $(BUILD_DIR)/main.o

.PHONY: all clean run debug valgrind test

all: $(TARGET)

$(TARGET): $(MAIN_OBJ) $(LIB_OBJS)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)

$(BUILD_DIR)/%.o: $(SRC_DIR)/%.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(PARSER_TEST_BIN): $(TEST_DIR)/parser_tests.cpp $(LIB_OBJS) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)

$(EXEC_TEST_BIN): $(TEST_DIR)/execution_tests.cpp $(LIB_OBJS) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)

$(PROCESS_TEST_BIN): $(TEST_DIR)/process_tests.cpp $(LIB_OBJS) | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

test: $(PARSER_TEST_BIN) $(EXEC_TEST_BIN) $(PROCESS_TEST_BIN)
	./$(PARSER_TEST_BIN)
	./$(EXEC_TEST_BIN)
	./$(PROCESS_TEST_BIN)

run: $(TARGET)
	./$(TARGET)

debug: $(TARGET)
	gdb ./$(TARGET)

valgrind: $(TARGET)
	valgrind --leak-check=full --show-leak-kinds=all --track-origins=yes ./$(TARGET)

clean:
	rm -rf $(BUILD_DIR) $(TARGET) vgcore.*
