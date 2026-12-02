#ifndef TP_H
#define TP_H

#include <stddef.h>
#include <sys/types.h>
#include <unistd.h>
#include <stdio.h>
#include <string.h>

// ---------- Constantes gerais ----------
#define SERVER_FIFO "fifo_controlador"

#define MAX_USERS      30
#define MAX_SERVICES   200
#define MAX_VEH        10

#define MAX_USER_LEN   64
#define MAX_LOCAL_LEN  64
#define MAX_FIFO_LEN   128
#define MAX_LINE_LEN   256

// Nomes dos FIFOs
#define CLIENT_FIFO_FMT  "cli_%s"
#define VEHICLE_FIFO_FMT "veiculo_%d"   // FIFO para comunicação com o veículo

// ---------- Estruturas principais ----------

// Estado de um serviço
typedef enum {
    S_AGENDADO,
    S_EXEC,
    S_TERMINADO,
    S_CANCELADO
} estado_s;

// Informação de cada serviço
typedef struct {
    int   id;
    char  user[MAX_USER_LEN];
    int   hora;
    char  local[MAX_LOCAL_LEN];
    int   distancia;
    estado_s estado;
    pid_t pid_veiculo;
    int   progresso;   // Percentagem (0 a 100)
} Servico;

// Informação de cada utilizador
typedef struct {
    char username[MAX_USER_LEN];
    int  active;   // 1 se estiver ativo
} Utilizador;

// ---------- Funções de apoio ----------

// Cria o nome do FIFO de um cliente
static inline void make_client_fifo(char *out, size_t tam, const char *user) {
    if (!out || tam == 0) return;
    snprintf(out, tam, CLIENT_FIFO_FMT, user ? user : "");
}

// Cria o nome do FIFO de um veículo
static inline void make_vehicle_fifo(char *out, size_t tam, int id) {
    if (!out || tam == 0) return;
    snprintf(out, tam, VEHICLE_FIFO_FMT, id);
}

// Lê uma linha de um descritor de ficheiro (usando apenas read)
static inline ssize_t read_line(int fd, char *buffer, size_t n) {
    size_t lidos = 0;
    char c;

    if (!buffer || n == 0) return 0;

    while (lidos < n - 1) {
        ssize_t r = read(fd, &c, 1);
        if (r <= 0) break;
        if (c == '\n') break;
        buffer[lidos++] = c;
    }

    buffer[lidos] = '\0';
    return (ssize_t)lidos;
}

#endif // TP_H
