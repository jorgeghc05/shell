/**
UNIX Shell Project

Sistemas Operativos
Grados I. Informatica, Computadores & Software
Dept. Arquitectura de Computadores - UMA

Some code adapted from "Fundamentos de Sistemas Operativos", Silberschatz et al.

To compile and run the program:
   $ gcc Shell_project.c job_control.c -o Shell
   $ ./Shell          
	(then type ^D to exit program)

**/

#include "job_control.h"   // remember to compile with module job_control.c 
#include <string.h>

#define MAX_LINE 256 /* 256 chars per line, per command, should be enough. */

// -----------------------------------------------------------------------
//                            MAIN          
// -----------------------------------------------------------------------

job *lista;

void manejador(int x){
	// Recorra la lista -> waitpid NO BLOQUEANTE y proceder
	
	printf("Se recibió SIGCHLD\n"); // NO SE ACONSEJA usar printf en una señal
	// MANEJADOR DE SIGCHLD ->
	// recorrer todos los jobs en bg y suspendidos a ver
	// qué les ha pasado: 
	// SI MUERTOS-> quitar de la lista
	// SI CAMBIAN DE ESTADO -> cambiar el job correspondiente
	
	int i, status, info, pid_wait; 
    enum status status_res; /* status processed by analyze_status() */
    job* jb;
    
	for (int i=1; i <= list_size(lista); i++)
	{
		jb = get_item_bypos(lista, i);
        pid_wait = waitpid(jb->pgid, &status, 
                          WNOHANG | WUNTRACED | WCONTINUED);
        if (pid_wait == jb->pgid){ // A este jobs le ha pasado algo
             status_res = analyze_status(status, &info);
             // qué puede ocurrir?
             // - EXITED
             // - SIGNALED
             // - SUSPENDED
             // - CONTINUED
             printf("[SIGCHLD] Wait realizado para trabajo en background: %s, pid=%i\n", jb->command, pid_wait);
             /* Actuar según los posibles casos reportados por status
                Al menos hay que considerar EXITED, SIGNALED, y SUSPENDED
                En este ejemplo sólo se consideran los dos primeros */
             if ( (status_res == SIGNALED) 
                  || (status_res == EXITED) ) {
                delete_job(lista, jb);
                i--;/* Ojo! El siguiente ha ocupado la posicion de este en la lista */ 
             }
             if ( status_res == CONTINUED)
              { jb->state = BACKGROUND; } // sOLO CAMBIAR DE ESTADO
             if ( status_res == SUSPENDED)
              { jb->state = STOPPED;} // SOLO CAMBIAR DE ESTADO
        } 
	}
	
	return;
}

int main(void)
{
	char inputBuffer[MAX_LINE]; /* buffer to hold the command entered */
	int background;             /* equals 1 if a command is followed by '&' */
	char *args[MAX_LINE/2];     /* command line (of 256) has max of 128 arguments */
	// probably useful variables:
	int pid_fork, pid_wait; /* pid for created and waited process */
	int status;             /* status returned by wait */
	enum status status_res; /* status processed by analyze_status() */
	int info;				/* info processed by analyze_status() */

    lista = new_list("unalista");
    job *nuevo; // Para almacenar un nuevo job
 
    signal(SIGCHLD, manejador);
 
	while (1)   /* Program terminates normally inside get_command() after ^D is typed*/
	{   
		terminal_signals(SIG_IGN); // INMUNIDAD ^c ^z
		set_terminal(getpid());
		
		printf("COMMAND->");
		fflush(stdout);
		get_command(inputBuffer, MAX_LINE, args, &background);  /* get next command */
		
		char *file_in = NULL, *file_out = NULL;
        parse_redirections(args, &file_in, &file_out);
		
		if(args[0]==NULL) continue;   // if empty command

		/* Comando interno, built-in */
		if (0 == strcmp(args[0],"hola")){
			// hacemos algo
			printf("Hola mundo cruel\n");
			continue;
		}
		
	    /*Comando interno (built-in)*/
		if (0 == strcmp(args[0],"jobs")) {
			/*Hago algo*/
			block_SIGCHLD();			
			print_job_list(lista);
			unblock_SIGCHLD();
			continue;
		}

		if (0 == strcmp(args[0],"cd")) {
			if (NULL == args[1]){
				fprintf(stderr, "Necesita un argumento\n");
				continue;
			}
			if ( -1 == chdir(args[1])){
				perror("error en cd");
			}
			continue;
		}

		if (0 == strcmp(args[0],"fg")) {
			/*Averiguar pid_fork */
			
			int pid_fork, jobid; 
			 
			/* Posición del job en la lista */
			if (args[1]==NULL) {
				 jobid = 1; // Último que entró
			} else {
			 jobid = atoi(args[1]);
			}				 
			 
			block_SIGCHLD(); //SECCIÓN crítica libre de SIGCHLD
				job *j = get_item_bypos(lista, jobid);
				
				if (NULL == j){
					fprintf(stderr, "Trabajo no encontrado\n");
					unblock_SIGCHLD();
					continue;
				}
				
				pid_fork = j->pgid;
				char* jobname = strdup(j->command);
					 
				// El proceso en primer plano no está en nuestra lista
				delete_job(lista, j);
			unblock_SIGCHLD();

			// SI está susp. se reanuda
			killpg(pid_fork, SIGCONT);
			
			/* fg -> darle el terminal al hijo
			 *       esperar en wait
			 */
			 set_terminal(pid_fork);
			 // Esperar que muera el hijo o se suspenda
			 pid_wait = 
				waitpid(pid_fork, &status, WUNTRACED);
				
			 if (pid_wait == -1 ) {
				 fprintf(stderr, "Algo pasó con el waitpid\n");
			 } else {   
				 // Analizar qué ha pasado
				 status_res = analyze_status(status, &info);   
				 
				 if (status_res == EXITED){
					 printf("El hijo %d murio con exit() y devolvió %d\n",
							pid_fork, info);

				 } else if (status_res == SIGNALED){
					 printf("El hijo %d murio por la señal nº %d\n",
						 pid_fork, info);
				 } else if (status_res == SUSPENDED){
					 printf("El hijo %d se suspendió\n", pid_fork);
					 /* meter bg en lista */
						// Nuevo nodo job -> nuevo job BACKGROUND
						nuevo = new_job(pid_fork, 
								jobname, 
								STOPPED); //Nuevo nodo job
						free(jobname);
						
					   // Meterlo en la lista
					  block_SIGCHLD(); // Crear una sección crítica libre de SIGCHLD
					  add_job(lista, nuevo);
					  unblock_SIGCHLD();
				 }  
			 }
				
			set_terminal(getpid()); // PADRE RECUPERA TTY
					
			continue;
		}

		if (0 == strcmp(args[0],"bg")) {
				/* fg -> darle el terminal al hijo
				 *       esperar en wait
				 */
				 int pid_fork, jobid; 
				 
				 /* Posición del job en la lista */
				 if (args[1]==NULL) {
					 jobid = 1; // Último que entró
				 } else {
					 jobid = atoi(args[1]);
					 if (jobid == 0) {
						 fprintf(stderr, "Argumento no válido\n");
						 continue;
					 }
				 }				 
				 
				 block_SIGCHLD();
					 job *j = get_item_bypos(lista, jobid);
					 
					 if (NULL == j){
						fprintf(stderr, "Trabajo no encontrado\n");
     					 unblock_SIGCHLD();
						continue;
					 }
					 
					 pid_fork = j->pgid; // pid de nuestro job
					 char* jobname = strdup(j->command);
					 
					 j->state = BACKGROUND;
					 
					 // Si el proc. está suspendido -> reanudar
					 killpg(pid_fork, SIGCONT);
				 unblock_SIGCHLD();
				 
						
				continue;
		}

		/* the steps are:
			 (1) fork a child process using fork()
			 (2) the child process will invoke execvp()
			 (3) if background == 0, the parent will wait, otherwise continue 
			 (4) Shell shows a status message for processed command 
			 (5) loop returns to get_commnad() function
		*/
		
		/* Comandos externos */
		pid_fork = fork(); // Comando externo
		
		if (pid_fork > 0) {
			
			new_process_group(pid_fork); // HIJO fuera
			
			/* PADRE = shell 	*/
			if (background) {
				/* practicamente nada */
				/* meter bg en lista */
				// Nuevo nodo job -> nuevo job BACKGROUND
				nuevo = new_job(pid_fork, 
				                args[0], 
				                BACKGROUND); //Nuevo nodo job
				
				// Meterlo en la lista
				block_SIGCHLD();
				add_job(lista, nuevo);
				unblock_SIGCHLD();
				
			} else {
				/* fg -> darle el terminal al hijo
				 *       esperar en wait
				 */
				 set_terminal(pid_fork);
				 // Esperar que muera el hijo o se suspenda
				 pid_wait = 
				    waitpid(pid_fork, &status, WUNTRACED);
				    
				 if (pid_wait == -1 ) {
					 fprintf(stderr, "Algo pasó con el waitpid\n");
				 } else {   
					 // Analizar qué ha pasado
					 status_res = analyze_status(status, &info);   
					 
					 if (status_res == EXITED){
						 printf("El hijo %d murio con exit() y devolvió %d\n",
								pid_fork, info);

					 } else if (status_res == SIGNALED){
						 printf("El hijo %d murio por la señal nº %d\n",
							 pid_fork, info);
					 } else if (status_res == SUSPENDED){
						 printf("El hijo %d se suspendió\n", pid_fork);
						 /* meter bg en lista */
							// Nuevo nodo job -> nuevo job BACKGROUND
							nuevo = new_job(pid_fork, 
									args[0], 
									STOPPED); //Nuevo nodo job
					
						   // Meterlo en la lista
						   block_SIGCHLD(); // Crear una sección crítica libre de SIGCHLD
						  add_job(lista, nuevo);
						  unblock_SIGCHLD();
				
					 }  
				 }
				    
				 // FALTA ANALIZAR status
				set_terminal(getpid()); // PADRE RECUPERA TTY
			}
			
			
		} else if (0 == pid_fork) {
			/* HIJO */
			new_process_group(getpid()); // hijo se va 
			
			if (background) {
				
			} else {
				/* fg->Coger el terminal */
				set_terminal(getpid());
			}
			
			terminal_signals(SIG_DFL); // pARA EL hijo
			                           // señales por defecto
			                           
			/* Antes del exec hacer redirecciones */
			if (file_out) {
				/* Abrir fichero en escritura^*/
				FILE* f = fopen(file_out, "w");
				/* Hacer el dup */
				if (f != NULL) {
					dup2(fileno(f), STDOUT_FILENO);
					fclose(f);
				} else {
					perror("error en redir. de salida");
				}
			}

			if (file_in) {
				/* Abrir fichero en lectura^*/
				FILE* f = fopen(file_in, "r");
				if (f != NULL) {
					dup2(fileno(f), STDIN_FILENO);
					fclose(f);
				} else {
					perror("error en redir. de entrada");
				}
			}
			
			/*exec*/ 
			execvp(args[0], args);
			// El exec del hijo falló
			perror("Exec falló\n");
			exit(EXIT_FAILURE);
			
		} else {
			// fork falló
		}

	} // end while
}