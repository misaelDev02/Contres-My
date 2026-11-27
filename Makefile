# CS Proto - Makefile
#   make            compila
#   make run        compila y ejecuta
#   make clean
# Si raylib esta en otra carpeta:  make RAYLIB=/ruta/a/raylib/src
CC      ?= gcc
BIN     := csproto
RAYLIB  ?= $(HOME)/raylib/src
SRC_DIRS:= $(wildcard src/*/)
INC     := -Isrc $(addprefix -I,$(SRC_DIRS))
CFLAGS  ?= -std=gnu99 -O2 -Wall -Wextra
CFLAGS  += $(INC)
LDFLAGS :=
ifneq ($(wildcard $(RAYLIB)/libraylib.a),)
  CFLAGS  += -I$(RAYLIB)
  LDFLAGS += -L$(RAYLIB)
endif

UNAME := $(shell uname -s)
ifeq ($(UNAME),Darwin)
  LDLIBS := -lraylib -framework OpenGL -framework Cocoa -framework IOKit -framework CoreVideo
else ifneq (,$(findstring MINGW,$(UNAME)))
  LDLIBS := -lraylib -lopengl32 -lgdi32 -lwinmm
else
  LDLIBS := -lraylib -lGL -lm -lpthread -ldl -lrt -lX11
endif

SRC := $(wildcard src/*.c src/*/*.c)
OBJ := $(SRC:src/%.c=build/%.o)

all: $(BIN)

$(BIN): $(OBJ)
	$(CC) $(OBJ) -o $@ $(LDFLAGS) $(LDLIBS)

build/%.o: src/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

run: $(BIN)
	./$(BIN)

clean:
	rm -rf build $(BIN)

-include $(OBJ:.o=.d)
.PHONY: all run clean
