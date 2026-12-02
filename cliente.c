// cliente.c
// Compilar com: gcc -pthread cliente.c -o cliente

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <pthread.h>
#include <signal.h>
#include <errno.h>

#include "tp.h"

char nome_utilizador[MAX_USER_LEN];
char fifo_cliente[MAX_FIFO_LEN];
int a_correr = 1;

// Função que apaga o FIFO e sai
void sair(int sig) {
    unlink(fifo_cliente);
    exit(0);
}

// Thread que lê mensagens recebidas
void *thread_leitura(void *arg) {
    int fd = open(fifo_cliente, O_RDWR);
    if (fd < 0) return NULL;

    char linha[256];
    while (a_correr) {
        ssize_t n = read_line(fd, linha, sizeof(linha));
        if (n <= 0) {
            if (n == 0) continue;
            break;
        }

        if (strlen(linha) == 0) continue;

        printf("\n[MENSAGEM]: %s\nComando> ", linha);
        fflush(stdout);

        if (strstr(linha, "SERVICO_TERMINAR_SRVR")) {
            printf("\nO servidor foi encerrado. A sair...\n");
            a_correr = 0;
            close(fd);
            sair(0);
        }
    }

    close(fd);
    return NULL;
}

// Envia mensagem para o servidor principal
int enviar_para_servidor(const char *msg) {
    int fd = open(SERVER_FIFO, O_WRONLY | O_NONBLOCK);
    if (fd < 0) {
        printf("[ERRO] O servidor de controlo não está a correr.\n");
        return -1;
    }

    char buffer[512];
    sprintf(buffer, "%s\n", msg);
    write(fd, buffer, strlen(buffer));
    close(fd);
    return 0;
}

// Envia mensagem para um veículo específico
int enviar_para_veiculo(int id, const char *msg) {
    char fifo_veiculo[64];
    make_vehicle_fifo(fifo_veiculo, sizeof(fifo_veiculo), id);

    int fd = open(fifo_veiculo, O_WRONLY | O_NONBLOCK);
    if (fd < 0) {
        printf("[ERRO] Não foi possível contactar o veículo %d (pode ainda não ter chegado)\n", id);
        return -1;
    }

    char buffer[256];
    sprintf(buffer, "%s\n", msg);
    write(fd, buffer, strlen(buffer));
    close(fd);
    return 0;
}

int main(int argc, char **argv) {
    if (argc < 2) {
        printf("Uso: %s <nome_utilizador>\n", argv[0]);
        return 1;
    }

    signal(SIGPIPE, SIG_IGN);
    signal(SIGINT, sair);

    strncpy(nome_utilizador, argv[1], sizeof(nome_utilizador) - 1);
    make_client_fifo(fifo_cliente, sizeof(fifo_cliente), nome_utilizador);

    unlink(fifo_cliente);
    if (mkfifo(fifo_cliente, 0666) == -1) {
        perror("Erro ao criar o FIFO do cliente");
        return 1;
    }

    printf("Bem-vindo, %s!\n", nome_utilizador);

    pthread_t tid;
    pthread_create(&tid, NULL, thread_leitura, NULL);

    char msg[256];
    sprintf(msg, "REGISTER %s", nome_utilizador);
    if (enviar_para_servidor(msg) < 0) sair(0);

    char linha[256];
    printf("\nComandos disponíveis:\n");
    printf("  agendar <hora> <local> <dist>\n");
    printf("  cancelar <id>\n");
    printf("  consultar\n");
    printf("  entrar <id_veiculo>\n");
    printf("  sair <id_veiculo>\n");
    printf("  terminar\n\n");

    printf("Comando> ");
    while (a_correr && fgets(linha, sizeof(linha), stdin)) {
        linha[strcspn(linha, "\n")] = 0;
        if (strlen(linha) == 0) { printf("Comando> "); continue; }

        char cmd[64];
        sscanf(linha, "%63s", cmd);

        if (strcmp(cmd, "agendar") == 0) {
            int hora, dist;
            char local[64];
            if (sscanf(linha, "%*s %d %63s %d", &hora, local, &dist) == 3) {
                char s[256];
                sprintf(s, "AGENDAR %s %d %s %d", nome_utilizador, hora, local, dist);
                enviar_para_servidor(s);
            } else printf("Erro: uso correto -> agendar <hora> <local> <dist>\n");
        }

        else if (strcmp(cmd, "consultar") == 0) {
            char s[256];
            sprintf(s, "CONSULTAR %s", nome_utilizador);
            enviar_para_servidor(s);
        }

        else if (strcmp(cmd, "cancelar") == 0) {
            int id;
            if (sscanf(linha, "%*s %d", &id) == 1) {
                char s[256];
                sprintf(s, "CANCELAR %s %d", nome_utilizador, id);
                enviar_para_servidor(s);
            } else printf("Erro: uso correto -> cancelar <id>\n");
        }

        else if (strcmp(cmd, "entrar") == 0) {
            int vid;
            if (sscanf(linha, "%*s %d", &vid) == 1) {
                enviar_para_veiculo(vid, "entrar");
            } else printf("Erro: uso correto -> entrar <id_veiculo>\n");
        }

        else if (strcmp(cmd, "sair") == 0) {
            int vid;
            if (sscanf(linha, "%*s %d", &vid) == 1) {
                enviar_para_veiculo(vid, "sair");
            } else printf("Erro: uso correto -> sair <id_veiculo>\n");
        }

        else if (strcmp(cmd, "terminar") == 0) {
            char s[256];
            sprintf(s, "QUIT %s", nome_utilizador);
            enviar_para_servidor(s);
            a_correr = 0;
            break;
        }

        else {
            printf("Comando desconhecido.\n");
        }

        if (a_correr) printf("Comando> ");
    }

    sair(0);
    return 0;
}
