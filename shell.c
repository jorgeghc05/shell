/**
 * UNIX Shell Project
 * * Asignatura: Sistemas Operativos
 * Departamento: Arquitectura de Computadores - UMA
 * * Alumno: Jorge García de Herrera Cortés 2ºE
 * * Descripción: Implementación de un intérprete de comandos (Shell) básico
 * con soporte para ejecución en primer/segundo plano, redirecciones de E/S
 * mediante descriptores de archivos de UNIX, y control de trabajos asíncrono
 * protegiendo las secciones críticas de la lista de tareas activos.
 * * Compilación:
 * $ gcc shell.c job_control.c -o Shell
 * $ ./Shell          
 **/

#include "job_control.h"   // Módulo de control de trabajos proporcionado
#include <string.h>
#include <fcntl.h>        // Necesario para las llamadas del sistema open()

#define MAX_LINE 256 /* Capacidad máxima de la línea de comandos */

job *lista; // Lista global de trabajos en segundo plano y suspendidos


//                          MANEJADOR DE SEÑALES (SIGCHLD)

void manejador(int x)
{
    int status, info, pid_wait;
    enum status status_res;
    job *jb;
    job *prev = lista; // Puntero auxiliar para recorrido seguro

    // Bloqueamos señales concurrentes en el manejador para evitar inconsistencias
    block_SIGCHLD();

    jb = lista->next;
    while (jb != NULL)
    {
        // Monitorización asíncrona y no bloqueante de los hijos en la lista
        pid_wait = waitpid(jb->pgid, &status, WUNTRACED | WCONTINUED | WNOHANG);

        if (pid_wait == jb->pgid)
        {
            status_res = analyze_status(status, &info);

            if (status_res == EXITED || status_res == SIGNALED)
            {
                // El proceso ha terminado: lo eliminamos de manera segura
                job *to_delete = jb;
                jb = jb->next;
                prev->next = jb;
                lista->pgid--; // Decrementamos el tamaño guardado en la cabeza
                free(to_delete->command);
                free(to_delete);
            }
            else if (status_res == SUSPENDED)
            {
                // El proceso se ha suspendido (p.ej. Ctrl+Z)
                jb->state = STOPPED;
                prev = jb;
                jb = jb->next;
            }
            else if (status_res == CONTINUED)
            {
                // El proceso ha reanudado su ejecución en segundo plano
                jb->state = BACKGROUND;
                prev = jb;
                jb = jb->next;
            }
        }
        else
        {
            // Si no ha cambiado de estado, avanzamos normalmente
            prev = jb;
            jb = jb->next;
        }
    }

    unblock_SIGCHLD();
}


//                            MAIN PROGRAM          

int main(void)
{
    char inputBuffer[MAX_LINE];
    int background;
    char *args[MAX_LINE / 2 + 1];
    int pid_fork, pid_wait;
    int status, info;
    enum status status_res;

    // Inicialización del entorno del Shell
    lista = new_list("Lista de Trabajos");
    signal(SIGCHLD, manejador); // Registro del manejador asíncrono
    ignore_terminal_signals();  // El Shell ignora las señales del terminal

    while (1)
    {
        printf("COMMAND-> ");
        fflush(stdout);
        get_command(inputBuffer, MAX_LINE, args, &background);

        if (args[0] == NULL) continue; // Línea vacía

        // --- COMANDOS INTERNOS ---
        
        // Comando interno: exit
        if (strcmp(args[0], "exit") == 0)
        {
            exit(0);
        }

        // Comando interno: jobs
        if (strcmp(args[0], "jobs") == 0)
        {
            block_SIGCHLD();
            if (empty_list(lista))
            {
                printf("No hay trabajos activos en segundo plano.\n");
            }
            else
            {
                print_job_list(lista);
            }
            unblock_SIGCHLD();
            continue;
        }

        // Comando interno: fg
        if (strcmp(args[0], "fg") == 0)
        {
            int pos = 1;
            if (args[1] != NULL)
            {
                pos = atoi(args[1]);
                if (pos <= 0)
                {
                    printf("Uso: fg [pos_trabajo]\n");
                    continue;
                }
            }

            block_SIGCHLD();
            job *jb = get_item_bypos(lista, pos);
            if (jb != NULL)
            {
                pid_t pgid = jb->pgid;
                delete_job(lista, jb); // Lo extraemos de la lista temporalmente
                unblock_SIGCHLD();

                set_terminal(pgid);    // Cedemos el terminal al grupo del proceso
                killpg(pgid, SIGCONT); // Despertamos el grupo por si estaba suspendido

                // Espera bloqueante en primer plano
                pid_wait = waitpid(pgid, &status, WUNTRACED);

                set_terminal(getpid()); // Recuperamos el control del terminal

                if (pid_wait > 0)
                {
                    status_res = analyze_status(status, &info);
                    if (status_res == SUSPENDED)
                    {
                        // Si se vuelve a suspender, se guarda como STOPPED
                        job *nuevo = new_job(pgid, args[0], STOPPED);
                        block_SIGCHLD();
                        add_job(lista, nuevo);
                        unblock_SIGCHLD();
                        printf("\nTrabajo [%d] suspendido en primer plano.\n", pos);
                    }
                }
            }
            else
            {
                unblock_SIGCHLD();
                printf("Trabajo no encontrado en la posición %d.\n", pos);
            }
            continue;
        }

        // Comando interno: bg
        if (strcmp(args[0], "bg") == 0)
        {
            int pos = 1;
            if (args[1] != NULL)
            {
                pos = atoi(args[1]);
                if (pos <= 0)
                {
                    printf("Uso: bg [pos_trabajo]\n");
                    continue;
                }
            }

            block_SIGCHLD();
            job *jb = get_item_bypos(lista, pos);
            if (jb != NULL && jb->state == STOPPED)
            {
                jb->state = BACKGROUND; // Modificamos el estado a segundo plano
                killpg(jb->pgid, SIGCONT); // Enviamos señal de continuación
                printf("Trabajo [%d] reanudado en segundo plano.\n", pos);
            }
            else
            {
                printf("Trabajo no válido o ya en ejecución.\n");
            }
            unblock_SIGCHLD();
            continue;
        }

        // --- COMANDOS EXTERNOS ---
        char *file_in = NULL;
        char *file_out = NULL;
        parse_redirections(args, &file_in, &file_out);

        pid_fork = fork();
        if (pid_fork < 0)
        {
            perror("Error en el fork");
            exit(-1);
        }

        if (pid_fork == 0)
        {
            /* PROCESO HIJO */
            new_process_group(getpid()); // Creación de grupo independiente

            if (!background)
            {
                set_terminal(getpid()); // Toma del terminal si es foreground
            }

            restore_terminal_signals(); // Restauración de señales por defecto

            // Tarea 5: Tratamiento de Redirecciones mediante llamadas puras del sistema
            if (file_in != NULL)
            {
                int fd_in = open(file_in, O_RDONLY);
                if (fd_in < 0)
                {
                    perror("Error al abrir archivo de entrada");
                    exit(-1);
                }
                dup2(fd_in, STDIN_FILENO);
                close(fd_in);
            }

            if (file_out != NULL)
            {
                // Se abre con permisos de escritura, creación y truncamiento (0644)
                int fd_out = open(file_out, O_WRONLY | O_CREAT | O_TRUNC, 0644);
                if (fd_out < 0)
                {
                    perror("Error al abrir archivo de salida");
                    exit(-1);
                }
                dup2(fd_out, STDOUT_FILENO);
                close(fd_out);
            }

            execvp(args[0], args);
            perror("Error al ejecutar el comando (execvp)");
            exit(-1);
        }
        else
        {
            /* PROCESO PADRE (SHELL) */
            new_process_group(pid_fork);

            if (background)
            {
                // Inserción segura protegiendo la sección crítica
                job *nuevo = new_job(pid_fork, args[0], BACKGROUND);
                block_SIGCHLD();
                add_job(lista, nuevo);
                unblock_SIGCHLD();
                printf("Trabajo ejecutándose en segundo plano con PID: %d\n", pid_fork);
            }
            else
            {
                set_terminal(pid_fork); // Cedemos control de pantalla al hijo fg
                pid_wait = waitpid(pid_fork, &status, WUNTRACED);
                set_terminal(getpid()); // Recuperamos el terminal inmediatamente

                if (pid_wait > 0)
                {
                    status_res = analyze_status(status, &info);
                    if (status_res == SUSPENDED)
                    {
                        job *nuevo = new_job(pid_fork, args[0], STOPPED);
                        block_SIGCHLD();
                        add_job(lista, nuevo);
                        unblock_SIGCHLD();
                        printf("\nTrabajo retenido y movido a la lista de tareas.\n");
                    }
                }
            }
        }
    }
    return 0;
}
