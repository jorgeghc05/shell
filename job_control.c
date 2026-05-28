/**
 * UNIX Shell Project
 * * Asignatura: Sistemas Operativos
 * Departamento: Arquitectura de Computadores - UMA
 * * Alumno: Jorge García de Herrera Cortés
 * * Descripción: Implementación de las funciones internas de gestión
 * de nodos de la estructura de datos tipo lista enlazada para las tareas,
 * utilidades de mapeo de descriptores de estado y encapsulado de llamadas de señales.
 **/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include "job_control.h"

// Convierte la línea de comandos en tokens independientes separados por espacios
void get_command(char inputBuffer[], int size, char *args[], int *background)
{
    int length, i, start, ct;
    ct = 0;
    *background = 0;

    length = read(STDIN_FILENO, inputBuffer, size);  

    start = -1;
    if (length <= 0) exit(-1); // Fin de transmisión (Ctrl+D)

    for (i = 0; i < length; i++) 
    { 
        switch (inputBuffer[i]) 
        {
            case ' ':
            case '\t':               
                if (start != -1) 
                {
                    args[ct] = &inputBuffer[start];    
                    ct++;
                }
                inputBuffer[i] = '\0'; 
                start = -1;
                break;

            case '\n':                 
                if (start != -1) 
                {
                    args[ct] = &inputBuffer[start];     
                    ct++;
                }
                inputBuffer[i] = '\0';
                args[ct] = NULL; 
                break;

            case '#': // Tratamiento de comentarios
                if (i == 0 || inputBuffer[i-1] != '\\') 
                {
                    if (start != -1) 
                    {
                        args[ct] = &inputBuffer[start];     
                        ct++;
                    }
                    inputBuffer[i] = '\0';
                    args[ct] = NULL;
                    i = length; 
                } 
                else 
                {
                    // Desplazar caracteres si '#' está escapado
                    int j;
                    for (j = i - 1; j < length; j++) inputBuffer[j] = inputBuffer[j+1];
                    length--;
                    i--; 
                }
                break;

            case '&': // Flag de segundo plano (Background)
                if (start == -1) 
                {
                    *background = 1;
                    inputBuffer[i] = '\0';
                }
                break;

            default:             
                if (start == -1) start = i;
        } 
    }    
    args[ct] = NULL; 
}

// Analiza los argumentos en busca de los operadores de redirección '<' y '>'
void parse_redirections(char **args, char **file_in, char **file_out)
{
    int i = 0;
    *file_in = NULL;
    *file_out = NULL;
    while (args[i] != NULL)
    {
        if (strcmp(args[i], "<") == 0)
        {
            *file_in = args[i+1];
            args[i] = NULL;
            i++;
        }
        else if (strcmp(args[i], ">") == 0)
        {
            *file_out = args[i+1];
            args[i] = NULL;
            i++;
        }
        i++;
    }
}

// Constructor de estructuras tipo 'job'
job * new_job(pid_t pid, const char * command, enum job_state state)
{
    job * aux = (job *) malloc(sizeof(job));
    aux->pgid = pid;
    aux->state = state;
    aux->command = strdup(command);
    aux->next = NULL;
    return aux;
}

void add_job(job * list, job * item)
{
    job * aux = list;
    while (aux->next != NULL) aux = aux->next;
    aux->next = item;
    list->pgid++; // Se aprovecha la cabecera para guardar el conteo total
}

int delete_job(job * list, job * item)
{
    job * aux = list;
    while (aux->next != NULL && aux->next != item) aux = aux->next;
    if (aux->next != NULL)
    {
        aux->next = item->next;
        free(item->command);
        free(item);
        list->pgid--;
        return 1;
    }
    return 0;
}

job * get_item_bypos(job * list, int n)
{
    job * aux = list;
    if (n < 1 || n > list->pgid) return NULL;
    while (n > 0 && aux != NULL)
    {
        aux = aux->next;
        n--;
    }
    return aux;
}

job * get_item_bypid(job * list, pid_t pid)
{
    job * aux = list->next;
    while (aux != NULL && aux->pgid != pid) aux = aux->next;
    return aux;
}

void print_item(job * item)
{
    printf("pid: %d, command: %s, state: %s\n", item->pgid, item->command, state_strings[item->state]);
}

void print_list(job * list, void (*print)(job *))
{
    int n = 1;
    job * aux = list->next;
    while (aux != NULL)
    {
        printf("[%d] ", n);
        print(aux);
        aux = aux->next;
        n++;
    }
}

// Mapea el entero devuelto por waitpid a las enumeraciones del control de trabajos
enum status analyze_status(int status, int *info)
{
    if (WIFSTOPPED(status))
    {
        *info = WSTOPSIG(status);
        return (SUSPENDED);
    }
    else if (WIFCONTINUED(status))
    { 
        *info = 0; 
        return (CONTINUED);
    }
    else
    {
        if (WIFSIGNALED(status))
        { 
            *info = WTERMSIG(status); 
            return (SIGNALED);
        }
        else
        { 
            *info = WEXITSTATUS(status); 
            return (EXITED);
        }
    }
    return -1;
}

// Cambia la acción de las señales relacionadas con el terminal
void terminal_signals(void (*func)(int))
{
    signal(SIGINT,  func); 
    signal(SIGQUIT, func); 
    signal(SIGTSTP, func); 
    signal(SIGTTIN, func); 
    signal(SIGTTOU, func); 
}        

// Bloquea o desbloquea una señal específica de manera segura
void block_signal(int signal, int block)
{
    sigset_t block_mask;
    sigemptyset(&block_mask);
    sigaddset(&block_mask, signal);
    if (block)
    {
        sigprocmask(SIG_BLOCK, &block_mask, NULL);
    }
    else
    {
        sigprocmask(SIG_UNBLOCK, &block_mask, NULL);
    }
}
