// veiculo.c
// Compilar: gcc veiculo.c -o veiculo

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <errno.h>

#include "tp.h"

char fifo_cliente[MAX_FIFO_LEN];
char fifo_interno[MAX_FIFO_LEN];
int id_servico = 0;

// Função para limpar FIFO e sair
void sair(int codigo) {
    unlink(fifo_interno);
    exit(codigo);
}

// Envia mensagem ao cliente
void avisar_cliente(const char *msg) {
    int fd = open(fifo_cliente, O_WRONLY | O_NONBLOCK);
    if (fd != -1) {
        char buffer[256];
        sprintf(buffer, "%s\n", msg);
        write(fd, buffer, strlen(buffer));
        close(fd);
    }
}

// Caso o servidor cancele o serviço
void tratar_cancelamento(int s) {
    (void)s;
    printf("VEÍCULO %d CANCELADO PELO SERVIDOR\n", id_servico);
    fflush(stdout);
    avisar_cliente("A tua viagem foi cancelada pelo sistema!");
    sair(0);
}

int main(int argc, char **argv) {
    if (argc < 6) {
        printf("Uso: %s <id> <user> <dist> <local> <fifo_cliente>\n", argv[0]);
        return 1;
    }

    signal(SIGUSR1, tratar_cancelamento);

    id_servico = atoi(argv[1]);
    char *user = argv[2];
    int distancia = atoi(argv[3]);
    char *local = argv[4];
    strncpy(fifo_cliente, argv[5], sizeof(fifo_cliente) - 1);

    // Cria FIFO próprio deste veículo
    make_vehicle_fifo(fifo_interno, sizeof(fifo_interno), id_servico);
    unlink(fifo_interno);
    if (mkfifo(fifo_interno, 0666) == -1) {
        perror("Erro ao criar FIFO do veículo");
        return 1;
    }

    // --- FASE 1: Chegada ---
    printf("VEÍCULO %d CHEGOU AO CLIENTE %s (local: %s)\n", id_servico, user, local);
    fflush(stdout);
    avisar_cliente("O veículo chegou! Escreve: entrar <id_veiculo> para começar a viagem.");

    // Espera até o cliente mandar “entrar”
    int viagem_comecou = 0;
    while (!viagem_comecou) {
        int fd = open(fifo_interno, O_RDONLY);
        if (fd < 0) continue;

        char linha[256];
        while (read_line(fd, linha, sizeof(linha)) > 0) {
            if (strncmp(linha, "entrar", 6) == 0) {
                printf("VEÍCULO %d CLIENTE ENTROU\n", id_servico);
                fflush(stdout);
                viagem_comecou = 1;
                break;
            }
        }
        close(fd);
    }

    // --- FASE 2: Viagem ---
    int total = distancia;
    int passo = 10;
    int prox_report = passo;

    // Abre FIFO em modo não bloqueante para verificar se cliente sai
    int fd_cmd = open(fifo_interno, O_RDONLY | O_NONBLOCK);

    for (int km = 0; km < total; km++) {
        sleep(1); // simula 1 segundo por unidade

        // Verifica se o cliente pediu para sair
        char comando[256];
        if (fd_cmd >= 0 && read_line(fd_cmd, comando, sizeof(comando)) > 0) {
            if (strncmp(comando, "sair", 4) == 0) {
                printf("VEÍCULO %d VIAGEM TERMINADA PELO CLIENTE\n", id_servico);
                fflush(stdout);
                avisar_cliente("Viagem terminada a pedido do cliente.");
                close(fd_cmd);
                sair(0);
            }
        }

        int perc = ((km + 1) * 100) / total;
        if (perc >= prox_report) {
            printf("VEÍCULO %d PROGRESSO %d%%\n", id_servico, prox_report);
            fflush(stdout);
            prox_report += passo;
        }
    }

    if (fd_cmd >= 0) close(fd_cmd);

    // --- FASE 3: Chegada ao destino ---
    printf("VEÍCULO %d TERMINOU A VIAGEM\n", id_servico);
    fflush(stdout);
    avisar_cliente("Chegámos ao destino. Obrigado por viajar connosco!");
    sair(0);
    return 0;
}
