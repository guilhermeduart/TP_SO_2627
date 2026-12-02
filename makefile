# Makefile do projeto de comunicação entre cliente, controlador e veículo

CC = gcc
CFLAGS = -Wall -pthread
OBJ = tp.h

# Programas principais
PROGS = cliente controlador veiculo

all: $(PROGS)

cliente: cliente.c $(OBJ)
	$(CC) $(CFLAGS) cliente.c -o cliente

controlador: controlador.c $(OBJ)
	$(CC) $(CFLAGS) controlador.c -o controlador

veiculo: veiculo.c $(OBJ)
	$(CC) $(CFLAGS) veiculo.c -o veiculo

# Limpar ficheiros compilados
clean:
	rm -f $(PROGS) *.o

# Limpar tudo e também FIFOs antigos
cleanall: clean
	rm -f cli_* veiculo_* fifo_controlador
