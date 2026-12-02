# Sistema Distribuído de Gestão de Frota e Mobilidade (Sistemas Operativos)

Sistema concorrente cliente-servidor desenvolvido em **C para ambiente Linux**, que simula a coordenação de pedidos de transporte entre utilizadores (`cliente`), uma central de controlo (`controlador`) e viaturas autónomas (`veiculo`).

## Arquitetura e Mecanismos Utilizados

* **`controlador.c`**: Processo central responsável pela gestão de estado da frota, receção de pedidos e atribuição de viaturas, utilizando multiplexagem de I/O (`select`), threads (`pthread`) e sincronização (`mutex`).
* **`cliente.c`**: Interface de utilizador em linha de comandos que comunica com o controlador através de *Named Pipes* (FIFOs) para submeter pedidos de viagem, consultar o estado do serviço ou cancelar pedidos.
* **`veiculo.c`**: Processo filho lançado dinamicamente (`fork` / `exec`) pelo controlador para simular cada viatura em serviço, comunicando telemetria e conclusão de viagens via *pipes* anónimos e sinais POSIX.
* **`tp.h`**: Estruturas de dados partilhadas, protocolos de mensagens e constantes do sistema.

## Tecnologias e Conceitos
* **Linguagem:** C (C11)
* **Sistema Operativo:** Linux (POSIX API)
* **Concorrência e IPC:** Processos (`fork`, `exec`, `wait`), Threads (`pthread`), *Named Pipes* (FIFOs), *Unnamed Pipes*, Sinais (`sigaction`), Multiplexagem (`select`) e Sincronização (`mutex`).
* **Build:** `Makefile` / `CMake`

## Como Compilar e Executar (Linux)

1. Clonar o repositório:
   ```bash
   git clone [https://github.com/guilhermeduart/TP_SO_2627.git](https://github.com/guilhermeduart/TP_SO_2627.git)
   cd TP_SO_2627
