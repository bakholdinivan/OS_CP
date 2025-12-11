#ifndef PROTOCOL_H
#define PROTOCOL_H

#define MAX_LOGIN_LEN 32
#define MAX_MSG_LEN 256
#define MAX_CLIENTS 10
#define SERVER_FIFO "/tmp/chat_server_fifo"

// Типы сообщений между клиентом и сервером
typedef enum {
    MSG_REGISTER,        // регистрация нового клиента
    MSG_PRIVATE,         // личное сообщение
    MSG_GROUP,           // сообщение в группу
    MSG_CREATE_GROUP,    // создание группы
    MSG_JOIN_GROUP,      // присоединение к группе
    MSG_LOGOUT,          // выход клиента
    MSG_REGISTER_OK,     // регистрация успешна
    MSG_REGISTER_ERROR,  // ошибка регистрации
    MSG_SERVER_RESPONSE  // ответ сервера на действие
} MessageType;

// Структура сообщения для передачи через FIFO
typedef struct {
    MessageType type;
    char sender[MAX_LOGIN_LEN];
    char recipient[MAX_LOGIN_LEN];
    char message[MAX_MSG_LEN];
    int client_pid;  // идентификатор процесса клиента
} Message;

#endif