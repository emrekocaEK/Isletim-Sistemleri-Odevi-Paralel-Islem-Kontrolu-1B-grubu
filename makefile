CC          := gcc
INC_DIRS    := -Iinclude -Iinternal_lib/include -Iexternal_lib/include
EXT_INC     ?=
EXT_LIB_DIR ?=
CFLAGS      := -std=c11 -D_GNU_SOURCE -Wall -Wextra -MMD -MP -g $(INC_DIRS) $(EXT_INC)
LDFLAGS     := $(EXT_LIB_DIR) -pthread
LDLIBS      := -lm

BUILD_DIR   := dist
OBJ_DIR     := obj
LIB_DIR     := internal_lib

TARGET      := $(BUILD_DIR)/sim
STATIC_LIB  := $(LIB_DIR)/libosproj.a

SRCS        := $(wildcard src/*.c)
OBJS        := $(patsubst %.c,$(OBJ_DIR)/%.o,$(notdir $(SRCS)))
DEPS        := $(OBJS:.o=.d)

.PHONY: all dirs static run clean

all: dirs $(TARGET)

dirs:
	mkdir -p $(OBJ_DIR) $(BUILD_DIR) $(LIB_DIR)

$(OBJ_DIR)/%.o: src/%.c
	$(CC) $(CFLAGS) -c $< -o $@

static: dirs $(OBJS)
	ar rcs $(STATIC_LIB) $(OBJS)

$(TARGET): $(OBJS)
	$(CC) $(OBJS) -o $@ $(LDFLAGS) $(LDLIBS)

run: all
	$(TARGET) configs/exp3.txt

clean:
	rm -rf $(OBJ_DIR) $(BUILD_DIR) $(LIB_DIR)/*.a

-include $(DEPS)