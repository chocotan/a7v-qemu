// SPDX-License-Identifier: GPL-2.0-only
#define _GNU_SOURCE
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>
#include "policy.h"

static struct kl_actor saved;
static void *same_process_thread(void *unused)
{
    struct kl_actor live=saved;
    (void)unused;
    live.tgid=(kl_u32)getpid();
    assert(kl_actor_matches(&saved,&live));
    return NULL;
}
int main(void)
{
    struct kl_actor live;
    pthread_t thread;
    pid_t child;
    int fd,status;
    char byte='x',readback=0;
    void *cookie=malloc(1);
    unsigned long address=(unsigned long)cookie;
    assert(cookie);
    saved=(struct kl_actor){(kl_u32)getpid(),123456789,123456999,address,address};
    live=saved;
    assert(kl_actor_matches(&saved,&live));
    assert(!kl_actor_matches(NULL,&live)); assert(!kl_actor_matches(&saved,NULL));
    live.tgid++; assert(!kl_actor_matches(&saved,&live));
    live=saved;live.start_time_ns++;assert(!kl_actor_matches(&saved,&live));
    live=saved;live.start_boottime_ns++;assert(!kl_actor_matches(&saved,&live));
    live=saved;live.leader_cookie++;assert(!kl_actor_matches(&saved,&live));
    live=saved;live.mm_cookie++;assert(!kl_actor_matches(&saved,&live));
    /* Recycled pid/addresses still reject a new creation epoch. */
    live=saved;live.start_time_ns+=100;live.start_boottime_ns+=100;
    assert(!kl_actor_matches(&saved,&live));
    /* Exec/de_thread cases are modeled: same tgid/start, new mm or leader. */
    live=saved;live.mm_cookie^=0x1000;assert(!kl_actor_matches(&saved,&live));
    live=saved;live.leader_cookie^=0x2000;assert(!kl_actor_matches(&saved,&live));
    live=saved;live.mm_cookie=0;assert(!kl_actor_matches(&saved,&live));
    free(cookie);
    /* Even a cookie of a dead object is only compared, never dereferenced. */
    live=saved;assert(kl_actor_matches(&saved,&live));
    live.start_time_ns++;assert(!kl_actor_matches(&saved,&live));
    fd=memfd_create("kiki-actor-lifecycle",0);assert(fd>=0);
    assert(write(fd,&byte,1)==1);
    child=fork();assert(child>=0);
    if(!child) {
        live=saved;live.tgid=(kl_u32)getpid();
        assert(pread(fd,&readback,1,0)==1 && readback=='x');
        assert(!kl_actor_matches(&saved,&live));
        close(fd);_exit(0);
    }
    assert(waitpid(child,&status,0)==child && WIFEXITED(status) && WEXITSTATUS(status)==0);
    assert(!pthread_create(&thread,NULL,same_process_thread,NULL));
    assert(!pthread_join(thread,NULL)); close(fd);
    assert(kl_model_matches(KL_UI_MODEL,sizeof(KL_UI_MODEL)));
    assert(!kl_model_matches(KL_UI_MODEL,sizeof(KL_UI_MODEL)-1));
    assert(!kl_model_matches(KL_UI_MODEL,sizeof(KL_UI_MODEL)+1));
    assert(!kl_model_matches(NULL,sizeof(KL_UI_MODEL)));
    assert(!kl_model_matches(KL_UI_MODEL,-1));
    { char model[]=KL_UI_MODEL; model[2]=0; assert(!kl_model_matches(model,sizeof(model))); }
    { char model[]=KL_UI_MODEL; model[sizeof(model)-1]='x'; assert(!kl_model_matches(model,sizeof(model))); }
    { char model[]=KL_UI_MODEL; model[0]='X'; assert(!kl_model_matches(model,sizeof(model))); }
    puts("KIKILOG_POLICY_HOST_PASS fork/inherited-fd/thread actual; reuse/exec modeled; dead-cookie comparison only");
    return 0;
}
