#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <signal.h>
#include <stdarg.h>
#include <time.h>
#include "protocol.h"

// Структура для хранения информации о клиенте
typedef struct {
    char login[MAX_LOGIN_LEN];
    int pid;
    char fifo_path[64];  // путь к FIFO клиента
    int active;          // онлайн/оффлайн
} Client;

// Структура для хранения информации о группе
typedef struct {
    char name[MAX_LOGIN_LEN];
    char members[MAX_CLIENTS][MAX_LOGIN_LEN];  // список участников
    int member_count;
    int active;
} Group;

// Массивы для хранения клиентов и групп
Client clients[MAX_CLIENTS];
Group groups[MAX_CLIENTS];
int client_count = 0;
int group_count = 0;
int server_running = 1;

// Вывод сообщения с временной меткой в лог сервера
void log_message(const char* format, ...) {
    time_t now = time(NULL);
    char* time_str = ctime(&now);
    time_str[strlen(time_str) - 1] = '\0';
    printf("[%s] ", time_str);
    
    va_list args;
    va_start(args, format);
    vprintf(format, args);
    va_end(args);
    printf("\n");
}

// Поиск клиента по логину
Client* find_client(const char* login) {
    for (int i = 0; i < client_count; i++) {
        if (clients[i].active && strcmp(clients[i].login, login) == 0) {
            return &clients[i];
        }
    }
    return NULL;
}

// Поиск группы по имени
Group* find_group(const char* name) {
    for (int i = 0; i < group_count; i++) {
        if (groups[i].active && strcmp(groups[i].name, name) == 0) {
            return &groups[i];
        }
    }
    return NULL;
}

// Отправка сообщения клиенту через его FIFO
void send_to_client(Client* client, Message* msg) {
    int fd = open(client->fifo_path, O_WRONLY);
    if (fd == -1) {
        log_message("Ошибка отправки сообщения клиенту %s", client->login);
        return;
    }
    write(fd, msg, sizeof(Message));
    close(fd);
}

// Отправка сообщения клиенту по его PID
void send_to_pid(int pid, Message* msg) {
    char fifo_path[64];
    sprintf(fifo_path, "/tmp/chat_client_%d", pid);
    int fd = open(fifo_path, O_WRONLY);
    if (fd != -1) {
        write(fd, msg, sizeof(Message));
        close(fd);
    }
}

// Отправка текстового ответа клиенту
void send_response(Client* client, const char* text) {
    Message response;
    response.type = MSG_SERVER_RESPONSE;
    strcpy(response.message, text);
    send_to_client(client, &response);
}

// Регистрация нового клиента на сервере
void register_client(Message* msg) {
    // Проверка уникальности логина
    if (find_client(msg->sender)) {
        log_message("Клиент %s уже зарегистрирован - отклонено", msg->sender);
        Message response;
        response.type = MSG_REGISTER_ERROR;
        strcpy(response.message, "Логин уже занят");
        send_to_pid(msg->client_pid, &response);
        return;
    }
    
    // Проверка лимита клиентов
    if (client_count >= MAX_CLIENTS) {
        log_message("Достигнут лимит клиентов");
        Message response;
        response.type = MSG_REGISTER_ERROR;
        strcpy(response.message, "Сервер переполнен");
        send_to_pid(msg->client_pid, &response);
        return;
    }
    
    // Добавление клиента в массив
    strcpy(clients[client_count]. login, msg->sender);
    clients[client_count].pid = msg->client_pid;
    sprintf(clients[client_count].fifo_path, "/tmp/chat_client_%d", msg->client_pid);
    clients[client_count].active = 1;
    
    log_message("Клиент %s подключился (PID: %d)", msg->sender, msg->client_pid);
    client_count++;
    
    // Отправка подтверждения регистрации
    Message response;
    response.type = MSG_REGISTER_OK;
    send_to_pid(msg->client_pid, &response);
}

// Обработка личного сообщения
void send_private_message(Message* msg) {
    Client* sender = find_client(msg->sender);
    Client* recipient = find_client(msg->recipient);
    
    // Проверка существования получателя
    if (!recipient) {
        log_message("Клиент %s не найден", msg->recipient);
        if (sender) {
            send_response(sender, "Пользователь не найден");
        }
        return;
    }
    
    // Доставка сообщения получателю
    send_to_client(recipient, msg);
    log_message("Личное сообщение: %s -> %s: %s", msg->sender, msg->recipient, msg->message);
    
    // Подтверждение отправителю
    if (sender) {
        send_response(sender, "Сообщение доставлено");
    }
}

// Создание новой группы
void create_group(Message* msg) {
    Client* sender = find_client(msg->sender);
    
    // Проверка существования группы
    if (find_group(msg->recipient)) {
        log_message("Группа %s уже существует", msg->recipient);
        if (sender) {
            send_response(sender, "Группа уже существует");
        }
        return;
    }
    
    // Проверка лимита групп
    if (group_count >= MAX_CLIENTS) {
        log_message("Достигнут лимит групп");
        if (sender) {
            send_response(sender, "Достигнут лимит групп");
        }
        return;
    }
    
    // Создание группы и добавление создателя как первого участника
    strcpy(groups[group_count]. name, msg->recipient);
    strcpy(groups[group_count].members[0], msg->sender);
    groups[group_count].member_count = 1;
    groups[group_count].active = 1;
    
    log_message("Группа %s создана пользователем %s", msg->recipient, msg->sender);
    group_count++;
    
    if (sender) {
        send_response(sender, "Группа создана");
    }
}

// Присоединение клиента к группе
void join_group(Message* msg) {
    Client* sender = find_client(msg->sender);
    Group* group = find_group(msg->recipient);
    
    // Проверка существования группы
    if (!group) {
        log_message("Группа %s не найдена", msg->recipient);
        if (sender) {
            send_response(sender, "Группа не найдена");
        }
        return;
    }
    
    // Проверка лимита участников
    if (group->member_count >= MAX_CLIENTS) {
        log_message("Группа %s переполнена", msg->recipient);
        if (sender) {
            send_response(sender, "Группа переполнена");
        }
        return;
    }
    
    // Добавление участника в группу
    strcpy(group->members[group->member_count], msg->sender);
    group->member_count++;
    
    log_message("Клиент %s присоединился к группе %s", msg->sender, msg->recipient);
    
    if (sender) {
        send_response(sender, "Вы в группе");
    }
}

// Отправка сообщения в группу
void send_group_message(Message* msg) {
    Client* sender = find_client(msg->sender);
    Group* group = find_group(msg->recipient);
    
    // Проверка существования группы
    if (!group) {
        log_message("Группа %s не найдена", msg->recipient);
        if (sender) {
            send_response(sender, "Группа не найдена");
        }
        return;
    }
    
    // Проверка членства в группе
    int is_member = 0;
    for (int i = 0; i < group->member_count; i++) {
        if (strcmp(group->members[i], msg->sender) == 0) {
            is_member = 1;
            break;
        }
    }
    
    if (!is_member) {
        log_message("Клиент %s не является членом группы %s", msg->sender, msg->recipient);
        if (sender) {
            send_response(sender, "Вы не в этой группе");
        }
        return;
    }
    
    log_message("Групповое сообщение в %s от %s: %s", msg->recipient, msg->sender, msg->message);
    
    // Отправка сообщения всем участникам группы кроме отправителя
    for (int i = 0; i < group->member_count; i++) {
        if (strcmp(group->members[i], msg->sender) != 0) {
            Client* member = find_client(group->members[i]);
            if (member) {
                send_to_client(member, msg);
            }
        }
    }
    
    if (sender) {
        send_response(sender, "Отправлено в группу");
    }
}

// Обработка выхода клиента
void logout_client(Message* msg) {
    Client* client = find_client(msg->sender);
    if (client) {
        client->active = 0;
        log_message("Клиент %s отключился", msg->sender);
    }
}

// Маршрутизация сообщения по типу
void process_message(Message* msg) {
    switch (msg->type) {
        case MSG_REGISTER:
            register_client(msg);
            break;
        case MSG_PRIVATE:
            send_private_message(msg);
            break;
        case MSG_CREATE_GROUP:
            create_group(msg);
            break;
        case MSG_JOIN_GROUP:
            join_group(msg);
            break;
        case MSG_GROUP:
            send_group_message(msg);
            break;
        case MSG_LOGOUT:
            logout_client(msg);
            break;
    }
}

// Обработчик сигнала для корректного завершения
void signal_handler(int sig) {
    server_running = 0;
}

int main() {
    printf("=== Сервер мгновенных сообщений ===\n");
    printf("Использование Named Pipes (FIFO)\n\n");
    
    // Установка обработчика сигналов
    signal(SIGINT, signal_handler);
    signal(SIGTERM, signal_handler);
    
    // Удаление старого FIFO если существует
    unlink(SERVER_FIFO);
    
    // Создание серверного FIFO
    system("mkfifo /tmp/chat_server_fifo 2>/dev/null");
    
    log_message("Сервер запущен");
    
    // Открытие FIFO для чтения
    int server_fd = open(SERVER_FIFO, O_RDONLY);
    if (server_fd == -1) {
        perror("Ошибка открытия серверного FIFO");
        exit(1);
    }
    
    Message msg;
    
    // Основной цикл сервера - чтение и обработка сообщений
    while (server_running) {
        int bytes_read = read(server_fd, &msg, sizeof(Message));
        
        if (bytes_read == sizeof(Message)) {
            process_message(&msg);
        }
        
        sleep(0);  // освобождаем процессор
    }
    
    // Очистка ресурсов
    close(server_fd);
    unlink(SERVER_FIFO);
    
    log_message("Сервер остановлен");
    
    return 0;
}