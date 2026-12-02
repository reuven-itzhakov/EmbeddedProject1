#include <malloc.h>
#include <pthread.h>
#include <semaphore.h>
#include <time.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>

struct job
{
    struct job *next;
    unsigned int delta;
};

pthread_mutex_t job_queue_mutex = PTHREAD_MUTEX_INITIALIZER;
struct job *job_queue_head = NULL;
struct job *job_queue_tail = NULL;

pthread_mutex_t delta_queue_mutex = PTHREAD_MUTEX_INITIALIZER;
struct job *delta_queue_head = NULL;

sem_t job_queue_count;

timer_t delta_timer;

void process_job(struct job* job){
    static int job_counter = 0;
    job_counter++;
    printf("Processing job #%d with delta: %u\n", job_counter, job->delta);
}

void enqueue_mature_job(struct job *new_job)
{
    new_job->next = NULL;
    pthread_mutex_lock(&job_queue_mutex);
    if (job_queue_tail == NULL) {
        job_queue_head = job_queue_tail = new_job;
    }
    else {
        job_queue_tail->next = new_job;
        job_queue_tail = new_job;
    }
    sem_post(&job_queue_count);
    pthread_mutex_unlock(&job_queue_mutex);
}

void timer_locked(unsigned int delta) {
    struct itimerspec ts;
    memset(&ts, 0, sizeof(ts));
    ts.it_value.tv_sec = delta / 1000;
    ts.it_value.tv_nsec = (delta % 1000) * 1000000;
    if (timer_settime(delta_timer, 0, &ts, NULL) == -1) {
        perror("Failed to set timer");
        exit(EXIT_FAILURE);
    }
}

void enqueue_delayed_job(unsigned int delta) {
    struct job *new_job = (struct job *)malloc(sizeof(struct job));
    if (!new_job) {
        perror("Failed to allocate memory for new job");
        exit(EXIT_FAILURE);
    }

    new_job->next = NULL;

    if(delta == 0) {
        new_job->delta = 0;
        enqueue_mature_job(new_job);
        return;
    }

    pthread_mutex_lock(&delta_queue_mutex);

    if (delta_queue_head != NULL) {
        struct itimerspec remaining_ts;
        memset(&remaining_ts, 0, sizeof(remaining_ts));
        if (timer_gettime(delta_timer, &remaining_ts) == 0) {
            unsigned int rem_ms = (unsigned int)(remaining_ts.it_value.tv_sec * 1000 +
                                                 remaining_ts.it_value.tv_nsec / 1000000);
            delta_queue_head->delta = rem_ms;
        }
    }
    
    struct job *curr = delta_queue_head;
    struct job *prev = NULL;

    while (curr != NULL && curr->delta < delta) {
        delta -= curr->delta;
        prev = curr;
        curr = curr->next;
    }

    new_job->delta = delta;
    new_job->next = curr;

    if (prev == NULL) {
        delta_queue_head = new_job;
    }
    else {
        prev->next = new_job;
    }

    if (curr != NULL) {
        curr->delta -= delta;
    }

    if (prev == NULL) {
        timer_locked(new_job->delta);
    }

    pthread_mutex_unlock(&delta_queue_mutex);
}

void timer_callback(union sigval sv) {

    (void)sv;
    pthread_mutex_lock(&delta_queue_mutex);
    if (delta_queue_head != NULL) {
        struct job *mature_job = delta_queue_head;
        delta_queue_head = mature_job->next;
        enqueue_mature_job(mature_job);

        while (delta_queue_head != NULL && delta_queue_head->delta == 0) {
            struct job *next_mature_job = delta_queue_head;
            delta_queue_head = next_mature_job->next;
            enqueue_mature_job(next_mature_job);
        }

        if (delta_queue_head != NULL) {
            timer_locked(delta_queue_head->delta);
        }
    }

    pthread_mutex_unlock(&delta_queue_mutex);
}

void *thread_function(void *arg) {
    (void)arg;
    while (1) {
        sem_wait(&job_queue_count);

        pthread_mutex_lock(&job_queue_mutex);
        struct job *next_job = job_queue_head;
        job_queue_head = job_queue_head->next;
        if (job_queue_head == NULL) {
            job_queue_tail = NULL;
        }
        pthread_mutex_unlock(&job_queue_mutex);

        process_job(next_job);
        free(next_job);
    }
    return NULL;
}

int main() {
    
    sem_init(&job_queue_count, 0, 0);
    
    struct sigevent sev;
    memset(&sev, 0, sizeof(sev));
    sev.sigev_notify = SIGEV_THREAD;
    sev.sigev_notify_function = timer_callback;
    
    if (timer_create(CLOCK_MONOTONIC, &sev, &delta_timer) == -1) {
        perror("Failed to create timer");
        exit(EXIT_FAILURE);
    }
    
    pthread_t t1, t2;
    pthread_create(&t1, NULL, thread_function, NULL);
    pthread_create(&t2, NULL, thread_function, NULL);

    enqueue_delayed_job(5000);
    enqueue_delayed_job(1000);
    enqueue_delayed_job(2000);

    sleep(6);

    timer_delete(delta_timer);

    return 0;
}