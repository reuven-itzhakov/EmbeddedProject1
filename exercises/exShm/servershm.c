#include <stdio.h>
#include <sys/mman.h>
#include <sys/types.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <stdlib.h>
#include <signal.h>
#include <semaphore.h>

#define SEMPRODOBJ_PATH "/semprodjeshu"
#define SEMCONSOBJ_PATH "/semconsjeshu"
#define SHMOBJ_PATH "/shmjeshu"

/* message structure for messages in the shared segment */

struct shared_data {
    int var1;
    int var2;
};

sem_t *sem_prod;
sem_t *sem_cons;

void signal_callback_handler(int signum)
{

        /**
         * Semaphore unlink: Remove a named semaphore  from the system.
         */
        if(sem_close(sem_prod) < 0) {
                perror("sem_close");
        }
        if(sem_close(sem_cons) < 0) {
                perror("sem_close");
        }
        if (sem_unlink(SEMPRODOBJ_PATH) < 0) {
                perror("sem_unlink");
        }
        if (sem_unlink(SEMCONSOBJ_PATH) < 0) {
                perror("sem_unlink");
        }
        if ( shm_unlink(SHMOBJ_PATH) < 0 ) {
                perror("shm_unlink");
        }

   // Terminate program
   exit(signum);
}


int main(int argc, char *argv[]) {
    int shmfd;
    int vol, cur;
    int shared_seg_size = (1 * sizeof(struct shared_data));   /* want shared segment capable of storing 1 message */
    struct shared_data *shared_msg;      /* the shared segment, and head of the messages list */

    sem_prod = sem_open(SEMPRODOBJ_PATH, O_CREAT, 0644, 1); /* create a semaphore with initial value 1 */
    if(sem_prod == SEM_FAILED) {
        perror("sem_open");
        exit(1);
    }

    sem_cons = sem_open(SEMCONSOBJ_PATH, O_CREAT, 0644, 0); /* create a semaphore with initial value 1 */
    if(sem_cons == SEM_FAILED) {
        perror("sem_open");
        exit(1);
    }

    int val = 0;
    sem_getvalue(sem_prod, &val);
    if(val == 0) {
        sem_post(sem_prod);
    }

    signal(SIGINT, signal_callback_handler);

    /* creating the shared memory object    --  shm_open()  */
    shmfd = shm_open(SHMOBJ_PATH, O_CREAT | O_RDWR, S_IRWXU | S_IRWXG);
    if (shmfd < 0) {
        perror("In shm_open()");
        exit(1);
    }

    fprintf(stderr, "Created shared memory object %s\n", SHMOBJ_PATH);

    /* adjusting mapped file size (make room for the whole segment to map)      --  ftruncate() */
    ftruncate(shmfd, shared_seg_size);

    /* requesting the shared segment    --  mmap() */
    shared_msg = (struct shared_data *)mmap(NULL, shared_seg_size, PROT_READ | PROT_WRITE, MAP_SHARED, shmfd, 0);
    if (shared_msg == NULL) {
        perror("In mmap()");
        exit(1);
    }
    fprintf(stderr, "Shared memory segment allocated correctly (%d bytes).\n", shared_seg_size);

    vol = 10;
    cur = 0;
    while(1) {
        sem_wait(sem_prod); /* wait for the consumer semaphore to be signaled */
        shared_msg->var1 = vol;
        shared_msg->var2 = cur;
        sem_post(sem_cons); /* signal the semaphore to indicate that data is ready */
        sleep(2);
        vol++;
        cur++;
    }

    if (sem_unlink(SEMPRODOBJ_PATH) < 0) {
        perror("sem_unlink");
    }
    if (sem_unlink(SEMCONSOBJ_PATH) < 0) {
        perror("sem_unlink");
    }
    if (shm_unlink(SHMOBJ_PATH) != 0) {
        perror("In shm_unlink()");
        exit(1);
    }

    return 0;
}
