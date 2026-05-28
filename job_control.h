/**
 * UNIX Shell Project
 * * Asignatura: Sistemas Operativos
 * Departamento: Arquitectura de Computadores - UMA
 * * Alumno: Jorge García de Herrera Cortés
 * * Descripción: Fichero de cabecera con macros de utilidad de terminal,
 * tipados compuestos y prototipos expuestos del gestor de tareas.
 **/

#ifndef _JOB_CONTROL_H
#define _JOB_CONTROL_H

#define _GNU_SOURCE

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <termios.h>
#include <signal.h>
#include <sys/types.h>
#include <sys/wait.h>

// ----------- ENUMERACIONES ---------------------------------------------
enum status { SUSPENDED, SIGNALED, EXITED, CONTINUED };
enum job_state { FOREGROUND, BACKGROUND, STOPPED };

static char* status_strings[] = { "Suspended", "Signaled", "Exited", "Continued" };
static char* state_strings[] = { "Foreground", "Background", "Stopped" };

// ----------- ESTRUCTURA DE NODO DE TRABAJO -----------------------------
typedef struct job_
{
    pid_t pgid;         /* ID del grupo de procesos */
    char * command;     /* Nombre o cadena del comando */
    enum job_state state;
    struct job_ *next;  /* Enlace al siguiente nodo de la lista */
} job;

// ----------- PROTOTIPOS DE FUNCIONES PÚBLICAS --------------------------
void get_command(char inputBuffer[], int size, char *args[], int *background);
void parse_redirections(char **args, char **file_in, char **file_out);

job * new_job(pid_t pid, const char * command, enum job_state state);
void add_job(job * list, job * item);
int delete_job(job * list, job * item);
job * get_item_bypos(job * list, int n);
job * get_item_bypid(job * list, pid_t pid);

void print_item(job * item);
void print_list(job * list, void (*print)(job *));

void terminal_signals(void (*func) (int));
void block_signal(int signal, int block);


//      MACROS PÚBLICAS DE ENCAPSULAMIENTO

#define list_size(list)      list->pgid   
#define empty_list(list)     !(list->pgid)  

#define new_list(name)       new_job(0, name, FOREGROUND)  
#define print_job_list(list) print_list(list, print_item)

#define restore_terminal_signals() terminal_signals(SIG_DFL)
#define ignore_terminal_signals()  terminal_signals(SIG_IGN)

#define set_terminal(pid)        tcsetpgrp(STDIN_FILENO, pid)
#define new_process_group(pid)   setpgid(pid, pid)

#define block_SIGCHLD()          block_signal(SIGCHLD, 1)
#define unblock_SIGCHLD()        block_signal(SIGCHLD, 0)

#endif
