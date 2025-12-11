#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <pthread.h>
#include <signal.h>
#include "protocol.h"

char my_login[MAX_LOGIN_LEN];
char my_fifo[64];
int client_running = 1;
int registration_ok = 0;

// Поток для приема сообщений от сервера
void* receive_messages(void* arg) {
    // Открытие собственного FIFO для чтения
    int fd = open(my_fifo, O_RDONLY);
    if (fd == -1) {
        perror("Ошибка открытия клиентского FIFO");
        return NULL;
    }
    
    Message msg;
    
    // Цикл чтения входящих сообщений
    while (client_running) {
        int bytes_read = read(fd, &msg, sizeof(Message));
        
        if (bytes_read == sizeof(Message)) {
            // Обработка разных типов сообщений
            if (msg.type == MSG_REGISTER_OK) {
                registration_ok = 1;
            }
            else if (msg.type == MSG_REGISTER_ERROR) {
                printf("\n✗ ОШИБКА: %s\n", msg.message);
                printf("Программа завершается...\n");
                client_running = 0;
                break;
            }
            else if (msg.type == MSG_SERVER_RESPONSE) {
                // Вывод ответа от сервера
                printf("  → %s\n", msg.message);
                printf("Команда: ");
                fflush(stdout);
            }
            else if (msg.type == MSG_PRIVATE) {
                // Вывод личного сообщения
                printf("\n--- Новое сообщение ---\n");
                printf("От: %s\n", msg. sender);
                printf("Сообщение: %s\n", msg.message);
                printf("----------------------\n");
                printf("Команда: ");
                fflush(stdout);
            }
            else if (msg.type == MSG_GROUP) {
                // Вывод группового сообщения
                printf("\n--- Новое сообщение ---\n");
                printf("От: %s\n", msg.sender);
                printf("Группа: %s\n", msg.recipient);
                printf("Сообщение: %s\n", msg.message);
                printf("----------------------\n");
                printf("Команда: ");
                fflush(stdout);
            }
        }
        
        sleep(0);  // освобождаем процессор
    }
    
    close(fd);
    return NULL;
}

// Отправка сообщения на сервер
void send_to_server(Message* msg) {
    int fd = open(SERVER_FIFO, O_WRONLY);
    if (fd == -1) {
        perror("Ошибка подключения к серверу");
        return;
    }
    
    write(fd, msg, sizeof(Message));
    close(fd);
}

// Регистрация клиента на сервере
void register_on_server() {
    Message msg;
    msg.type = MSG_REGISTER;
    strcpy(msg.sender, my_login);
    msg.client_pid = getpid();
    
    send_to_server(&msg);
    
    // Ожидание подтверждения регистрации
    for (int i = 0; i < 30 && !registration_ok && client_running; i++) {
        sleep(1);
        if (registration_ok) {
            printf("Зарегистрирован как: %s\n", my_login);
            return;
        }
    }
    
    if (!registration_ok) {
        printf("Тайм-аут регистрации\n");
        client_running = 0;
    }
}

// Отправка личного сообщения
void send_private(const char* recipient, const char* message) {
    Message msg;
    msg.type = MSG_PRIVATE;
    strcpy(msg.sender, my_login);
    strcpy(msg.recipient, recipient);
    strcpy(msg.message, message);
    msg.client_pid = getpid();
    
    send_to_server(&msg);
}

// Создание группы
void create_group(const char* group_name) {
    Message msg;
    msg.type = MSG_CREATE_GROUP;
    strcpy(msg.sender, my_login);
    strcpy(msg.recipient, group_name);
    msg.client_pid = getpid();
    
    send_to_server(&msg);
}

// Присоединение к группе
void join_group(const char* group_name) {
    Message msg;
    msg. type = MSG_JOIN_GROUP;
    strcpy(msg.sender, my_login);
    strcpy(msg.recipient, group_name);
    msg.client_pid = getpid();
    
    send_to_server(&msg);
}

// Отправка сообщения в группу
void send_group(const char* group_name, const char* message) {
    Message msg;
    msg.type = MSG_GROUP;
    strcpy(msg.sender, my_login);
    strcpy(msg. recipient, group_name);
    strcpy(msg.message, message);
    msg.client_pid = getpid();
    
    send_to_server(&msg);
}

// Вывод справки по командам
void print_help() {
    printf("\n=== Доступные команды ===\n");
    printf("msg <логин> <сообщение>      - отправить личное сообщение\n");
    printf("create <имя_группы>          - создать группу\n");
    printf("join <имя_группы>            - присоединиться к группе\n");
    printf("group <имя_группы> <сообщение> - отправить сообщение в группу\n");
    printf("help                         - показать эту справку\n");
    printf("quit                         - выход\n");
    printf("========================\n\n");
}

// Обработчик сигнала для корректного завершения
void signal_handler(int sig) {
    client_running = 0;
}

int main() {
    printf("=== Клиент мгновенных сообщений ===\n\n");
    
    // Установка обработчика сигналов
    signal(SIGINT, signal_handler);
    signal(SIGTERM, signal_handler);
    
    // Ввод логина пользователя
    printf("Введите ваш логин: ");
    fgets(my_login, MAX_LOGIN_LEN, stdin);
    my_login[strcspn(my_login, "\n")] = 0;
    
    if (strlen(my_login) == 0) {
        printf("Некорректный логин\n");
        return 1;
    }
    
    // Создание уникального FIFO для клиента
    sprintf(my_fifo, "/tmp/chat_client_%d", getpid());
    unlink(my_fifo);
    
    char cmd[256];
    sprintf(cmd, "mkfifo %s 2>/dev/null", my_fifo);
    system(cmd);
    
    // Запуск потока для приема сообщений
    pthread_t recv_thread;
    pthread_create(&recv_thread, NULL, receive_messages, NULL);
    
    sleep(1);  // небольшая задержка для инициализации потока
    
    // Регистрация на сервере
    register_on_server();
    
    if (! client_running) {
        pthread_join(recv_thread, NULL);
        unlink(my_fifo);
        return 1;
    }
    
    print_help();
    
    char input[512];
    char command[32], arg1[MAX_LOGIN_LEN], arg2[MAX_MSG_LEN];
    
    // Основной цикл обработки команд пользователя
    while (client_running) {
        printf("Команда: ");
        fflush(stdout);
        
        if (fgets(input, sizeof(input), stdin) == NULL) {
            break;
        }
        
        input[strcspn(input, "\n")] = 0;
        
        if (strlen(input) == 0) {
            continue;
        }
        
        // Парсинг введенной команды
        memset(arg2, 0, sizeof(arg2));
        int args = sscanf(input, "%s %s %[^\n]", command, arg1, arg2);
        
        // Выполнение команды
        if (strcmp(command, "msg") == 0 && args >= 3) {
            send_private(arg1, arg2);
        }
        else if (strcmp(command, "create") == 0 && args >= 2) {
            create_group(arg1);
        }
        else if (strcmp(command, "join") == 0 && args >= 2) {
            join_group(arg1);
        }
        else if (strcmp(command, "group") == 0 && args >= 3) {
            send_group(arg1, arg2);
        }
        else if (strcmp(command, "help") == 0) {
            print_help();
        }
        else if (strcmp(command, "quit") == 0) {
            printf("Выход.. .\n");
            break;
        }
        else {
            printf("Неизвестная команда.  Напишите 'help' для справки\n");
        }
    }
    
    // Отправка уведомления о выходе
    Message msg;
    msg.type = MSG_LOGOUT;
    strcpy(msg.sender, my_login);
    msg.client_pid = getpid();
    send_to_server(&msg);
    
    // Завершение работы и очистка
    client_running = 0;
    pthread_join(recv_thread, NULL);
    unlink(my_fifo);
    
    printf("До свидания!\n");
    
    return 0;
}