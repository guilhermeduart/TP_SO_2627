// controlador.c
// Compilar: gcc -pthread controlador.c -o controlador

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <pthread.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <signal.h>
#include <errno.h>

#include "tp.h"

Utilizador users[MAX_USERS];
int nusers = 0;

Servico servicos[MAX_SERVICES];
int nservicos = 0;
int prox_id_servico = 1;

int NVEICULOS = 3;
int a_correr = 1;
int hora_atual = 0;
long total_km = 0;

pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

// Envia mensagem a um cliente
void enviar_para_cliente(const char *user, const char *msg) {
    char fifo[128];
    make_client_fifo(fifo, sizeof(fifo), user);

    int fd = open(fifo, O_WRONLY | O_NONBLOCK);
    if (fd < 0) return;

    char buffer[256];
    sprintf(buffer, "%s\n", msg);
    write(fd, buffer, strlen(buffer));
    close(fd);
}

// Procura um utilizador
int procurar_user(const char *user) {
    for (int i = 0; i < nusers; i++) {
        if (strcmp(users[i].username, user) == 0) return i;
    }
    return -1;
}

// Regista um novo utilizador
void registar_user(const char *user) {
    pthread_mutex_lock(&lock);
    if (nusers >= MAX_USERS) {
        pthread_mutex_unlock(&lock);
        return;
    }
    int pos = procurar_user(user);
    if (pos != -1) {
        users[pos].active = 1;
        pthread_mutex_unlock(&lock);
        return;
    }
    strncpy(users[nusers].username, user, MAX_USER_LEN - 1);
    users[nusers].active = 1;
    nusers++;
    pthread_mutex_unlock(&lock);
}

// Adiciona um serviço novo
int adicionar_servico(const char *user, int hora, const char *local, int dist) {
    pthread_mutex_lock(&lock);
    if (nservicos >= MAX_SERVICES) {
        pthread_mutex_unlock(&lock);
        return -1;
    }

    Servico *s = &servicos[nservicos++];
    s->id = prox_id_servico++;
    strncpy(s->user, user, MAX_USER_LEN - 1);
    s->hora = hora;
    strncpy(s->local, local, MAX_LOCAL_LEN - 1);
    s->distancia = dist;
    s->estado = S_AGENDADO;
    s->pid_veiculo = 0;
    s->progresso = 0;

    int id = s->id;
    pthread_mutex_unlock(&lock);
    return id;
}

// Cancela um serviço (ou todos)
void cancelar_servico_por_id(int id) {
    pthread_mutex_lock(&lock);
    for (int i = 0; i < nservicos; i++) {
        if (servicos[i].id == id || id == 0) {
            if (servicos[i].estado == S_AGENDADO || servicos[i].estado == S_EXEC) {
                if (servicos[i].pid_veiculo > 0)
                    kill(servicos[i].pid_veiculo, SIGUSR1);

                servicos[i].estado = S_CANCELADO;
                enviar_para_cliente(servicos[i].user, "SERVICO_CANCELADO");
            }
            if (id != 0) break;
        }
    }
    pthread_mutex_unlock(&lock);
}

// ---------------- Monitorização dos veículos ----------------
struct vmon_args {
    int fd;
    int id_servico;
    pid_t pid;
};

void *monitor_veiculo(void *arg) {
    struct vmon_args *a = arg;
    char linha[256];

    while (read_line(a->fd, linha, sizeof(linha)) > 0) {
        if (strlen(linha) == 0) continue;

        pthread_mutex_lock(&lock);
        int idx = -1;
        for (int i = 0; i < nservicos; i++) {
            if (servicos[i].id == a->id_servico) {
                idx = i;
                break;
            }
        }

        if (idx != -1) {
            enviar_para_cliente(servicos[idx].user, linha);

            if (strstr(linha, "TERMINADO")) {
                servicos[idx].estado = S_TERMINADO;
                servicos[idx].progresso = 100;
            } else if (strstr(linha, "CANCELADO")) {
                servicos[idx].estado = S_CANCELADO;
            } else if (strstr(linha, "CHEGOU")) {
                servicos[idx].estado = S_EXEC;
            } else if (strstr(linha, "PROGRESSO")) {
                char *p = strstr(linha, "PROGRESSO");
                if (p) {
                    int novo = atoi(p + 10);
                    if (novo > servicos[idx].progresso) {
                        int dif = novo - servicos[idx].progresso;
                        total_km += (long)((dif * servicos[idx].distancia) / 100);
                    }
                    servicos[idx].progresso = novo;
                }
            }
        }

        pthread_mutex_unlock(&lock);
    }

    close(a->fd);
    waitpid(a->pid, NULL, 0);
    free(a);
    return NULL;
}

// Lança um processo de veículo
void lancar_veiculo(int i) {
    int fdpipe[2];
    if (pipe(fdpipe) == -1) {
        perror("pipe");
        return;
    }

    pthread_mutex_lock(&lock);
    int id = servicos[i].id;
    int dist = servicos[i].distancia;
    char user[MAX_USER_LEN], local[MAX_LOCAL_LEN];
    strcpy(user, servicos[i].user);
    strcpy(local, servicos[i].local);
    servicos[i].estado = S_EXEC;
    pthread_mutex_unlock(&lock);

    pid_t pid = fork();

    if (pid < 0) {
        perror("fork");
        close(fdpipe[0]);
        close(fdpipe[1]);
        pthread_mutex_lock(&lock);
        servicos[i].estado = S_AGENDADO;
        pthread_mutex_unlock(&lock);
        return;
    }

    if (pid == 0) {
        // Filho
        close(fdpipe[0]);
        dup2(fdpipe[1], STDOUT_FILENO);
        close(fdpipe[1]);

        char sid[16], sdist[16], fifo_cli[128];
        sprintf(sid, "%d", id);
        sprintf(sdist, "%d", dist);
        make_client_fifo(fifo_cli, sizeof(fifo_cli), user);

        execl("./veiculo", "veiculo", sid, user, sdist, local, fifo_cli, NULL);
        perror("Erro a executar veiculo");
        _exit(1);
    } else {
        // Pai
        close(fdpipe[1]);

        pthread_mutex_lock(&lock);
        servicos[i].pid_veiculo = pid;
        pthread_mutex_unlock(&lock);

        struct vmon_args *a = malloc(sizeof(*a));
        a->fd = fdpipe[0];
        a->id_servico = id;
        a->pid = pid;

        pthread_t t;
        pthread_create(&t, NULL, monitor_veiculo, a);
        pthread_detach(t);
    }
}

// Thread do relógio (tempo do sistema)
void *thread_relogio(void *arg) {
    while (a_correr) {
        sleep(1);

        int a_iniciar[MAX_SERVICES];
        int n_iniciar = 0;

        pthread_mutex_lock(&lock);
        hora_atual++;

        int ativos = 0;
        for (int i = 0; i < nservicos; i++) {
            if (servicos[i].estado == S_EXEC) ativos++;
        }

        for (int i = 0; i < nservicos; i++) {
            if (servicos[i].estado == S_AGENDADO && servicos[i].hora <= hora_atual) {
                if (ativos + n_iniciar < NVEICULOS) {
                    a_iniciar[n_iniciar++] = i;
                }
            }
        }
        pthread_mutex_unlock(&lock);

        for (int i = 0; i < n_iniciar; i++) {
            lancar_veiculo(a_iniciar[i]);
        }
    }
    return NULL;
}

// Thread que lê o FIFO principal
void *thread_fifo_servidor(void *arg) {
    char linha[256];
    char *saveptr;

    while (a_correr) {
        int fd = open(SERVER_FIFO, O_RDONLY);
        if (fd < 0) {
            sleep(1);
            continue;
        }

        while (a_correr) {
            ssize_t n = read_line(fd, linha, sizeof(linha));
            if (n <= 0) break;

            char *cmd = strtok_r(linha, " \t", &saveptr);
            if (!cmd) continue;

            if (strcmp(cmd, "REGISTER") == 0) {
                char *user = strtok_r(NULL, " \t", &saveptr);
                if (user) {
                    registar_user(user);
                    enviar_para_cliente(user, "REGISTERED");
                }
            } else if (strcmp(cmd, "AGENDAR") == 0) {
                char *user = strtok_r(NULL, " \t", &saveptr);
                char *hs = strtok_r(NULL, " \t", &saveptr);
                char *local = strtok_r(NULL, " \t", &saveptr);
                char *ds = strtok_r(NULL, " \t", &saveptr);

                if (user && hs && local && ds) {
                    int id = adicionar_servico(user, atoi(hs), local, atoi(ds));
                    char b[64];
                    sprintf(b, "AGENDADO %d", id);
                    enviar_para_cliente(user, b);
                }
            } else if (strcmp(cmd, "CANCELAR") == 0) {
                char *user = strtok_r(NULL, " \t", &saveptr);
                char *id = strtok_r(NULL, " \t", &saveptr);
                if (user && id) cancelar_servico_por_id(atoi(id));
            } else if (strcmp(cmd, "CONSULTAR") == 0) {
                char *user = strtok_r(NULL, " \t", &saveptr);
                if (user) {
                    pthread_mutex_lock(&lock);
                    for (int i = 0; i < nservicos; i++) {
                        if (strcmp(servicos[i].user, user) == 0) {
                            char b[256];
                            sprintf(b, "SERVICO %d ESTADO %d", servicos[i].id, servicos[i].estado);
                            enviar_para_cliente(user, b);
                        }
                    }
                    pthread_mutex_unlock(&lock);
                }
            }
        }
        close(fd);
    }
    return NULL;
}

// Thread administrativa (entrada pelo teclado)
void *thread_admin(void *arg) {
    char buf[256], *saveptr;

    printf("\nComandos disponíveis:\n");
    printf("  listar      - Mostra todos os serviços e o respetivo estado\n");
    printf("  hora        - Mostra a hora atual do sistema (tempo simulado)\n");
    printf("  utiliz      - Lista os utilizadores registados e ativos\n");
    printf("  km          - Mostra o total de quilómetros percorridos\n");
    printf("  frota       - Mostra os veículos atualmente em circulação\n");
    printf("  terminar    - Encerra o controlador e avisa todos os clientes\n\n");
    printf("Comando> ");

    while (a_correr && fgets(buf, sizeof(buf), stdin)) {
        buf[strcspn(buf, "\n")] = 0;
        char *cmd = strtok_r(buf, " \t", &saveptr);
        if (!cmd) { printf("Comando> "); continue; }

        if (strcmp(cmd, "listar") == 0) {
            pthread_mutex_lock(&lock);
            printf("\n--- SERVIÇOS ---\n");
            for (int i = 0; i < nservicos; i++) {
                char *estado = "DESCONHECIDO";
                if (servicos[i].estado == S_AGENDADO) estado = "AGENDADO";
                else if (servicos[i].estado == S_EXEC) estado = "EM EXECUÇÃO";
                else if (servicos[i].estado == S_TERMINADO) estado = "TERMINADO";
                else if (servicos[i].estado == S_CANCELADO) estado = "CANCELADO";

                printf("ID:%d | Utilizador:%s | Hora:%d | %s | %d%%\n",
                       servicos[i].id, servicos[i].user,
                       servicos[i].hora, estado, servicos[i].progresso);
            }
            pthread_mutex_unlock(&lock);
        }

        else if (strcmp(cmd, "hora") == 0) {
            pthread_mutex_lock(&lock);
            printf("Hora atual: %d\n", hora_atual);
            pthread_mutex_unlock(&lock);
        }

        else if (strcmp(cmd, "utiliz") == 0) {
            pthread_mutex_lock(&lock);
            printf("--- UTILIZADORES ---\n");
            for (int i = 0; i < nusers; i++) {
                printf("User: %s | Ativo: %s\n",
                       users[i].username, users[i].active ? "SIM" : "NÃO");
            }
            pthread_mutex_unlock(&lock);
        }

        else if (strcmp(cmd, "km") == 0) {
            pthread_mutex_lock(&lock);
            printf("Total de km percorridos: %ld km\n", total_km);
            pthread_mutex_unlock(&lock);
        }

        else if (strcmp(cmd, "frota") == 0) {
            pthread_mutex_lock(&lock);
            printf("--- VEÍCULOS ATIVOS ---\n");
            int ativos = 0;
            for (int i = 0; i < nservicos; i++) {
                if (servicos[i].estado == S_EXEC) {
                    printf("Serviço %d: %d%% concluído\n",
                           servicos[i].id, servicos[i].progresso);
                    ativos++;
                }
            }
            if (!ativos) printf("Nenhum veículo em serviço.\n");
            pthread_mutex_unlock(&lock);
        }

        else if (strcmp(cmd, "terminar") == 0) {
            pthread_mutex_lock(&lock);
            printf("A encerrar o controlador...\n");
            for (int i = 0; i < nusers; i++)
                if (users[i].active)
                    enviar_para_cliente(users[i].username, "SERVICO_TERMINAR_SRVR");
            pthread_mutex_unlock(&lock);
            a_correr = 0;
            unlink(SERVER_FIFO);
            exit(0);
        }

        else {
            printf("Comando desconhecido: %s\n", cmd);
        }

        if (a_correr) printf("Comando> ");
    }
    return NULL;
}

int main() {
    signal(SIGPIPE, SIG_IGN);

    char *env = getenv("NVEICULOS");
    if (env) NVEICULOS = atoi(env);
    if (NVEICULOS <= 0 || NVEICULOS > MAX_VEH) NVEICULOS = 3;

    printf("Controlador iniciado. NVEICULOS = %d\n", NVEICULOS);

    unlink(SERVER_FIFO);
    if (mkfifo(SERVER_FIFO, 0666) == -1 && errno != EEXIST) {
        perror("mkfifo");
        return 1;
    }

    pthread_t t1, t2, t3;
    pthread_create(&t1, NULL, thread_fifo_servidor, NULL);
    pthread_create(&t2, NULL, thread_relogio, NULL);
    pthread_create(&t3, NULL, thread_admin, NULL);

    pthread_join(t3, NULL);

    unlink(SERVER_FIFO);
    return 0;
}
