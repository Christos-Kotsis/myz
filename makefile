SRC 	:= ./src
INCLUDE := ./include
BUILD 	:= ./build
BIN 	:= ./bin

CC 		:= gcc
FLAGS 	:= -Wall -Werror -I$(INCLUDE) -c

OBJS 	:=  $(BUILD)/main.o $(BUILD)/adt_vector.o\
			$(BUILD)/extra_funcs.o $(BUILD)/input_funcs.o\
			$(BUILD)/myz_dirs.o $(BUILD)/myz_files.o $(BUILD)/myz.o\

EXEC 	:= $(BIN)/myz

all: $(OBJS)
	$(CC) $(OBJS) -o $(EXEC) 

$(BUILD)/%.o: $(SRC)/%.c
	$(CC) $(FLAGS) $< -o $@

clean: 
	rm -f $(OBJS) $(EXEC)