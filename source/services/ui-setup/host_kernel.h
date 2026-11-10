/* SPDX-License-Identifier: GPL-2.0-only */
/* Host lifecycle harness only. Crypto/OSAL/kernel I/O are injected test doubles. */
#ifndef M5_SETUP_HOST_KERNEL_H
#define M5_SETUP_HOST_KERNEL_H
#define _GNU_SOURCE
#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <setjmp.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include "abi.h"
typedef uint32_t u32;
typedef unsigned long long u64;
typedef unsigned char u8;
#define __user
#define __init
#define GFP_KERNEL 0
#define TASK_COMM_LEN 16
#define BITS_PER_LONG 64
#define PF_EXITING 4U
#define MISC_DYNAMIC_MINOR 255
#define MODULE_PARM_DESC(...)
#define MODULE_LICENSE(...)
#define MODULE_VERSION(...)
#define MODULE_DESCRIPTION(...)
#define module_param(...)
#define module_param_array(...)
#define module_init(...)
#define READ_ONCE(x) (x)
#define BUILD_BUG_ON(x) _Static_assert(!(x),#x)
#define ARRAY_SIZE(x) (sizeof(x)/sizeof((x)[0]))
#define min_t(t,a,b) ((t)(a)<(t)(b) ? (t)(a):(t)(b))
#define pr_info(...) do { if (0) fprintf(stderr,__VA_ARGS__); } while (0)
#define pr_err(...) pr_info(__VA_ARGS__)
#define scnprintf snprintf
#define PTR_ERR(p) ((int)(intptr_t)(p))
#define IS_ERR(p) ((uintptr_t)(p)>=(uintptr_t)-4095)
#define ERR_PTR(n) ((void *)(intptr_t)(n))
struct list_head { struct list_head *next,*prev; };
#define LIST_HEAD(n) struct list_head n={&(n),&(n)}
#define list_for_each_entry(p,h,m) \
    for (p=(void *)((char *)(h)->next-__builtin_offsetof(__typeof__(*p),m)); \
         &p->m!=(h);p=(void *)((char *)p->m.next-__builtin_offsetof(__typeof__(*p),m)))
static inline void list_add(struct list_head *n,struct list_head *h)
{ n->next=h->next;n->prev=h;h->next->prev=n;h->next=n; }
static inline void list_del(struct list_head *n) { n->next->prev=n->prev;n->prev->next=n->next; }
#define DEFINE_MUTEX(n) pthread_mutex_t n=PTHREAD_MUTEX_INITIALIZER
#define mutex_lock(n) ((void)pthread_mutex_lock(n))
#define mutex_unlock(n) ((void)pthread_mutex_unlock(n))
struct task_struct {
    struct task_struct *group_leader;
    void *mm;
    u64 start_time,start_boottime,self_exec_id;
    unsigned tgid,pid,exit_state,flags,refs;
    char comm[16];
};
extern struct task_struct *current;
static inline void get_task_struct(struct task_struct *p) { p->refs++; }
struct inode { unsigned i_mode; long long size; };
struct file { void *private_data; struct inode node; const u8 *digest; };
struct file_operations {
    void *owner;
    int (*open)(struct inode *,struct file *);
    int (*release)(struct inode *,struct file *);
    ssize_t (*read)(struct file *,char *,size_t,loff_t *);
    long (*unlocked_ioctl)(struct file *,unsigned int,unsigned long);
    void *llseek;
};
struct miscdevice { unsigned minor; const char *name; const struct file_operations *fops; unsigned mode; };
struct m5_setup_queue { u32 queued,async,broadcast,sync; };
struct sha256_state { int unused; };
extern void *of_root;
extern int mock_module;
#define THIS_MODULE (&mock_module)
#define no_llseek NULL
int nonseekable_open(struct inode *,struct file *);
void *kzalloc(size_t,int);
void *kmalloc(size_t,int);
void kfree(void *);
struct inode *file_inode(struct file *);
long long i_size_read(struct inode *);
struct file *filp_open(const char *,int,int);
int filp_close(struct file *,void *);
ssize_t kernel_read(struct file *,void *,size_t,loff_t *);
void sha256_init(struct sha256_state *);
void sha256_update(struct sha256_state *,const u8 *,unsigned);
void sha256_final(struct sha256_state *,u8 *);
const void *of_get_property(void *,const char *,int *);
int misc_register(struct miscdevice *);
void misc_deregister(struct miscdevice *);
void __module_get(void *);
void module_put(void *);
u64 get_jiffies_64(void);
u64 jiffies64_to_msecs(u64);
unsigned long copy_from_user(void *,const void *,size_t);
unsigned long copy_to_user(void *,const void *,size_t);
ssize_t simple_read_from_buffer(void *,size_t,loff_t *,const void *,size_t);
void panic(const char *) __attribute__((noreturn));
int osal_reg_sync_msg_queue_cb(u32,void **,void (*)(void *,void *),void *);
int osal_reg_msg_queue_cb(u32,void **,void (*)(void *,void *),void *);
int osal_valloc_msg_wait(u32,void **,u32,int);
int osal_snd_msg(u32,void *);
int osal_free_msg(u32,void *);
void osal_set_msg_src(void *,u32);
int osal_stat_msgq(u32,struct m5_setup_queue *);
int osal_msg_size(void *);
u32 osal_get_msg_src(void *);
#endif
