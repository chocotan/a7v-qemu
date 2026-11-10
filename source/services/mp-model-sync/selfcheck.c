/* SPDX-License-Identifier: GPL-2.0-only */
#define _GNU_SOURCE
#include "core.h"
#include "no_frame.h"
#include <assert.h>
#include <limits.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

struct source { int fd, reads, mutate_after_first, close_after_first; struct mps_registry *registry; };
static unsigned checks;
#define CHECK(c) do { ++checks; assert(c); } while (0)

static int read_source(void *opaque, struct mps_registry *out)
{
    struct source *s = opaque;
    ssize_t size = pread(s->fd, out, sizeof(*out), 0);
    ++s->reads;
    if (size != sizeof(*out)) return -1;
    if (s->reads == 1 && s->mutate_after_first) {
        const unsigned char changed[2] = {0x34,0x12};
        CHECK(!mps_scalar_write(s->registry, &s->registry->identity, 10, changed, sizeof(changed)));
    }
    if (s->reads == 1 && s->close_after_first) {
        CHECK(!close(s->fd));
        s->fd = -1;
    }
    return 0;
}

struct command { unsigned model, bytes, sync; unsigned char body[8]; };
struct answer { int rc; struct mps_stop stop; };
struct queue_worker {
    int fd;
    struct mps_registry *registry;
    struct mps_workspace *workspace;
    struct mps_identity identity;
    struct source source;
    unsigned consumed;
};

static void *consume_queue(void *arg)
{
    struct queue_worker *w = arg;
    struct command cmd;
    struct mps_reader reader = { read_source, &w->source };
    ssize_t n;
    while ((n = recv(w->fd, &cmd, sizeof(cmd), 0)) > 0) {
        struct answer out = {0};
        assert(n == sizeof(cmd));
        if (cmd.model == UINT_MAX) break;
        if (cmd.model == 0) {
            out.rc = mps_receive(&w->identity, MPS_QID, MPS_SOURCE, (int)cmd.sync,
                                 cmd.body, cmd.bytes, &reader, w->workspace, &out.stop);
        } else {
            out.rc = mps_scalar_write(w->registry, &w->identity, cmd.model, cmd.body, cmd.bytes);
        }
        ++w->consumed;
        assert(send(w->fd, &out, sizeof(out), 0) == sizeof(out));
    }
    return NULL;
}

struct model_file { int fd, reads, mutate_after_first; };
static int read_model_file(void *opaque, unsigned model, struct mps_model_source *out)
{
    struct model_file *f = opaque;
    ssize_t size = pread(f->fd, out, sizeof(*out), (off_t)(model * sizeof(*out)));
    ++f->reads;
    if (size != sizeof(*out)) return -1;
    if (f->reads == 1 && f->mutate_after_first) {
        struct mps_model_source next = *out;
        next.payload[0] ^= 1;
        CHECK(pwrite(f->fd, &next, sizeof(next), (off_t)(model * sizeof(next))) == sizeof(next));
    }
    return 0;
}

static void store32(unsigned char *p, mps_u32 n)
{
    p[0] = n; p[1] = n >> 8; p[2] = n >> 16; p[3] = n >> 24;
}

static void records_checks(void)
{
    unsigned char wire[64] = {0};
    mps_u32 mask = 0xabcdefu;
    unsigned i, bytes;
    store32(wire, 1); store32(wire + 4, 39);
    store32(wire + 8, 10); store32(wire + 12, 2);
    wire[16] = 0xff; wire[17] = 0xff;
    store32(wire + 18, 11); store32(wire + 22, 4);
    memcpy(wire + 26, "\1\2\3\4", 4);
    store32(wire + 30, 12); store32(wire + 34, 1); wire[38] = 7;
    CHECK(!mps_validate_records(wire, 39, &mask));
    CHECK(mask == ((1u << 10) | (1u << 11) | (1u << 12)));
    for (bytes = 0; bytes < 39; ++bytes) {
        mask = 0xabcdefu;
        CHECK(mps_validate_records(wire, bytes, &mask) == MPS_BAD);
        CHECK(mask == 0xabcdefu);
    }
    for (i = 0; i < MPS_PRIMARY_SLOTS; ++i) {
        unsigned char one[MPS_MAX_PAYLOAD + 17] = {0};
        unsigned size = mps_payload_size(i);
        store32(one, 1); store32(one + 4, 16 + size);
        store32(one + 8, i); store32(one + 12, size);
        CHECK((mps_validate_records(one, 16 + size, &mask) == 0) == (size != 0));
        store32(one + 12, UINT_MAX);
        CHECK(mps_validate_records(one, 16 + size, &mask) == MPS_BAD);
    }
    store32(wire + 18, 10);
    CHECK(mps_validate_records(wire, 39, &mask) == MPS_BAD);
    store32(wire + 18, 9);
    CHECK(mps_validate_records(wire, 39, &mask) == MPS_BAD);
    store32(wire + 4, 8);
    CHECK(mps_validate_records(wire, 8, &mask) == MPS_BAD);
    CHECK(mps_validate_records(NULL, 0, &mask) == MPS_BAD);
    CHECK(mps_validate_records(wire, MPS_POOL_BYTES + 1, &mask) == MPS_BAD);
}

int main(void)
{
    struct stat info;
    struct mps_registry *registry, before;
    struct mps_workspace *work = calloc(1, sizeof(*work));
    struct mps_identity id, wrong;
    struct mps_value out, sentinel;
    struct mps_stop stop;
    struct source src;
    struct mps_reader reader;
    struct queue_worker worker;
    struct command cmd = {0};
    struct answer answer;
    pthread_t thread;
    int sockets[2], fd = memfd_create("mp-model-owned", MFD_CLOEXEC);
    unsigned i;
    CHECK(fd >= 0 && work);
    CHECK(!ftruncate(fd, sizeof(*registry)) && !fstat(fd, &info));
    registry = mmap(NULL, sizeof(*registry), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    CHECK(registry != MAP_FAILED);
    id = (struct mps_identity){(mps_u64)info.st_ino, 42, (mps_u64)getpid()};
    CHECK(!mps_initialize(registry, &id));
    before = *registry;
    CHECK(mps_initialize(registry, &id) == MPS_BAD);
    CHECK(!memcmp(&before, registry, sizeof(before)));
    for (i = 0; i < MPS_PRIMARY_SLOTS; ++i) {
        CHECK(registry->slots[i].presence == (mps_payload_size(i) ? MPS_SLOT_PRESENT : MPS_SLOT_ABSENT));
        memset(&out, 0xa5, sizeof(out)); sentinel = out;
        if (i >= 10 && i <= 12) {
            CHECK(!mps_readback(registry, &id, i, &out));
            CHECK(out.origin == MPS_SCALAR_CONSTRUCTOR && out.revision == 1);
            CHECK(!memcmp(out.payload, "\0\0\0\0", out.bytes));
        } else {
            CHECK(mps_readback(registry, &id, i, &out) == MPS_BAD);
            CHECK(!memcmp(&out, &sentinel, sizeof(out)));
        }
    }
    CHECK(mps_fullsync_admit(registry, &id, &stop) == MPS_BAD);
    CHECK(stop.reason == MPS_STOP_PAYLOAD && stop.model == 2 && stop.missing_payloads == 0x63bcu);
    CHECK(stop.required_bytes == 1231 && stop.missing_control == 3 && !stop.published && stop.request_retained);
    CHECK(registry->control_state == 0xffff && !registry->fullsync_flag);
    wrong = id; ++wrong.actor;
    CHECK(mps_scalar_write(registry, &wrong, 10, "12", 2) == MPS_BAD);
    CHECK(mps_scalar_write(registry, &id, 2, "12", 2) == MPS_BAD);
    CHECK(mps_scalar_write(registry, &id, 31, "12", 2) == MPS_BAD);
    CHECK(mps_scalar_write(registry, &id, 10, "12", 1) == MPS_BAD);
    CHECK(!memcmp(&before, registry, sizeof(before)));
    CHECK(!socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, sockets));
    worker = (struct queue_worker){sockets[1], registry, work, id, {fd, 0, 0, 0, registry}, 0};
    CHECK(!pthread_create(&thread, NULL, consume_queue, &worker));
    for (i = 0; i < 768; ++i) {
        cmd.model = 10 + i % 3; cmd.bytes = mps_payload_size(cmd.model);
        store32(cmd.body, i ^ 0xffffu);
        CHECK(send(sockets[0], &cmd, sizeof(cmd), 0) == sizeof(cmd));
        CHECK(recv(sockets[0], &answer, sizeof(answer), 0) == sizeof(answer));
        CHECK(!answer.rc);
        CHECK(!mps_readback(registry, &id, cmd.model, &out));
        CHECK(out.origin == MPS_SCALAR_WRITE && !memcmp(out.payload, cmd.body, cmd.bytes));
    }
    cmd.model = 0; cmd.bytes = 8; cmd.sync = 0;
    store32(cmd.body, 0); store32(cmd.body + 4, 8);
    before = *registry;
    CHECK(send(sockets[0], &cmd, sizeof(cmd), 0) == sizeof(cmd));
    CHECK(recv(sockets[0], &answer, sizeof(answer), 0) == sizeof(answer));
    CHECK(answer.rc == MPS_BAD && answer.stop.reason == MPS_STOP_PAYLOAD && !answer.stop.published);
    CHECK(!memcmp(registry, &before, sizeof(before)));
    cmd.model = UINT_MAX;
    CHECK(send(sockets[0], &cmd, sizeof(cmd), 0) == sizeof(cmd));
    CHECK(!pthread_join(thread, NULL));
    CHECK(worker.consumed == 769 && worker.source.reads == 2);
    CHECK(!memcmp(registry, &before, sizeof(before)));
    src = (struct source){fd,0,0,0,registry}; reader = (struct mps_reader){read_source,&src};
    CHECK(!mps_read_twice(&id, &reader, work, &stop) && src.reads == 2);
    src.reads = 0; src.mutate_after_first = 1;
    CHECK(mps_read_twice(&id, &reader, work, &stop) == MPS_BAD && stop.reason == MPS_STOP_SOURCE_CHANGED);
    src.reads = 0; src.mutate_after_first = 0; ++wrong.generation;
    CHECK(mps_read_twice(&wrong, &reader, work, &stop) == MPS_BAD && stop.reason == MPS_STOP_OWNER);
    src.reads = 0;
    for (i = 0; i < 16; ++i) {
        CHECK(mps_receive(&id, MPS_QID, MPS_SOURCE, 0, cmd.body, i, &reader, work, &stop) == MPS_BAD);
        CHECK(stop.reason == (i == 8 ? MPS_STOP_PAYLOAD : MPS_STOP_FRAMING));
        CHECK(!stop.published && stop.request_retained);
    }
    CHECK(mps_receive(&id, MPS_QID, MPS_SOURCE, 1, cmd.body, 8, &reader, work, &stop) == MPS_BAD);
    CHECK(mps_receive(&id, MPS_QID+1, MPS_SOURCE, 0, cmd.body, 8, &reader, work, &stop) == MPS_BAD);
    CHECK(mps_receive(&id, MPS_QID, MPS_SOURCE+1, 0, cmd.body, 8, &reader, work, &stop) == MPS_BAD);
    before = *registry; registry->revision = ~(mps_u64)0;
    CHECK(mps_scalar_write(registry, &id, 10, "12", 2) == MPS_BAD);
    CHECK(registry->revision == ~(mps_u64)0); *registry = before;
    registry->slots[6].presence = MPS_SLOT_UNKNOWN;
    CHECK(mps_fullsync_admit(registry, &id, &stop) == MPS_BAD && stop.unknown_slots == (1u << 6));
    *registry = before;
    src.reads = 0; src.close_after_first = 1;
    CHECK(mps_read_twice(&id, &reader, work, &stop) == MPS_BAD && stop.reason == MPS_STOP_SOURCE_READ);
    CHECK(!memcmp(registry, &before, sizeof(before)));
    records_checks();
    /* Synthetic domain bytes test the real file/queue storage mechanics only. */
    {
        struct model_file file = {memfd_create("mp-producer-contract", MFD_CLOEXEC), 0, 0};
        struct mps_model_reader model_reader = {read_model_file, &file};
        struct mps_model_workspace *model_work = calloc(1, sizeof(*model_work));
        struct mps_model_source model = {0};
        unsigned char wire[1300], untouched[1300];
        unsigned size, n, j;
        mps_u32 mask = 0;
        src = (struct source){fd = memfd_create("mp-registry-encode", MFD_CLOEXEC),0,0,0,registry};
        CHECK(file.fd >= 0 && fd >= 0 && model_work);
        CHECK(!ftruncate(fd, sizeof(*registry)));
        CHECK(pwrite(fd, registry, sizeof(*registry), 0) == sizeof(*registry));
        reader = (struct mps_reader){read_source,&src};
        memset(wire, 0xa5, sizeof(wire)); memcpy(untouched, wire, sizeof(wire));
        CHECK(mps_encode_snapshot(&id, &reader, work, wire, sizeof(wire), &n, &stop) == MPS_BAD);
        CHECK(n == 0 && !memcmp(wire, untouched, sizeof(wire)));
        for (i = 0; i < MPS_PRIMARY_SLOTS; ++i) {
            size = mps_payload_size(i);
            if (!size) continue;
            memset(&model, 0, sizeof(model));
            model.identity = id; model.model = i; model.bytes = size;
            model.revision = 3; model.resource = (mps_u64)info.st_ino + i + 1;
            for (j = 0; j < size; ++j) {
                model.known[j / 8] |= (unsigned char)(1u << (j % 8));
                model.payload[j] = (unsigned char)(i * 13 + j);
            }
            CHECK(pwrite(file.fd, &model, sizeof(model), (off_t)(i * sizeof(model))) == sizeof(model));
            file.reads = 0;
            CHECK(!mps_update_from_source(registry, &id, i, &model_reader, model_work, &stop));
            CHECK(file.reads == 2 && !mps_readback(registry, &id, i, &out));
            CHECK(out.resource == model.resource && out.revision == 3 && !memcmp(out.payload, model.payload, size));
            before = *registry;
            CHECK(mps_update_from_source(registry, &id, i, &model_reader, model_work, &stop) == MPS_BAD);
            CHECK(!memcmp(&before, registry, sizeof(before)));
            ++model.revision; model.known[0] &= 0xfe;
            CHECK(pwrite(file.fd, &model, sizeof(model), (off_t)(i * sizeof(model))) == sizeof(model));
            CHECK(mps_update_from_source(registry, &id, i, &model_reader, model_work, &stop) == MPS_BAD);
            CHECK(stop.reason == MPS_STOP_PAYLOAD && !memcmp(&before, registry, sizeof(before)));
            model.known[0] |= 1;
            ++model.identity.instance;
            CHECK(pwrite(file.fd, &model, sizeof(model), (off_t)(i * sizeof(model))) == sizeof(model));
            CHECK(mps_update_from_source(registry, &id, i, &model_reader, model_work, &stop) == MPS_BAD);
            CHECK(stop.reason == MPS_STOP_OWNER && !memcmp(&before, registry, sizeof(before)));
            --model.identity.instance; ++model.resource;
            CHECK(pwrite(file.fd, &model, sizeof(model), (off_t)(i * sizeof(model))) == sizeof(model));
            CHECK(mps_update_from_source(registry, &id, i, &model_reader, model_work, &stop) == MPS_BAD);
            CHECK(stop.reason == MPS_STOP_SOURCE_CHANGED && !memcmp(&before, registry, sizeof(before)));
            --model.resource;
            CHECK(pwrite(file.fd, &model, sizeof(model), (off_t)(i * sizeof(model))) == sizeof(model));
            file.reads = 0; file.mutate_after_first = 1;
            CHECK(mps_update_from_source(registry, &id, i, &model_reader, model_work, &stop) == MPS_BAD);
            CHECK(stop.reason == MPS_STOP_SOURCE_CHANGED && !memcmp(&before, registry, sizeof(before)));
            file.mutate_after_first = 0;
        }
        CHECK(pwrite(fd, registry, sizeof(*registry), 0) == sizeof(*registry));
        CHECK(!mps_encode_snapshot(&id, &reader, work, wire, sizeof(wire), &n, &stop));
        CHECK(n == 1231 && !stop.published);
        CHECK(!mps_validate_records(wire, n, &mask) && mask == 0x7fbcu);
        {
            unsigned at = 8;
            for (i = 0; i < MPS_PRIMARY_SLOTS; ++i) {
                if (!mps_payload_size(i)) continue;
                CHECK(wire[at] == i && !memcmp(wire + at + 8, registry->slots[i].payload, mps_payload_size(i)));
                at += 8 + mps_payload_size(i);
            }
            CHECK(at == n);
        }
        memset(wire, 0xa5, sizeof(wire));
        CHECK(mps_encode_snapshot(&id, &reader, work, wire, 1230, &n, &stop) == MPS_BAD);
        CHECK(n == 0 && !memcmp(wire, untouched, sizeof(wire)));
        CHECK(mps_encode_snapshot(&id, &reader, work, &work->second, sizeof(work->second), &n, &stop) == MPS_BAD);
        CHECK(stop.reason == MPS_STOP_ARGUMENT && n == 0);
        CHECK(mps_fullsync_admit(registry, &id, &stop) == MPS_BAD && stop.reason == MPS_STOP_CONTROL);
        CHECK(!stop.missing_payloads && stop.missing_control == 3 && !stop.published);
        {
            struct mps_registry *sparse;
            struct mps_no_frame no_frame = {0};
            struct mps_model_reader no_frame_reader = {mps_no_frame_read, &no_frame};
            struct source sparse_source;
            struct mps_reader sparse_reader;
            int sparse_fd = memfd_create("mp-sparse-owned", MFD_CLOEXEC);
            CHECK(sparse_fd >= 0 && !ftruncate(sparse_fd, sizeof(*sparse)));
            sparse = mmap(NULL, sizeof(*sparse), PROT_READ | PROT_WRITE, MAP_SHARED, sparse_fd, 0);
            CHECK(sparse != MAP_FAILED);
            CHECK(!mps_initialize_profile(sparse, &id, MPS_VIRTUAL_UI_SPARSE));
            sparse_source = (struct source){sparse_fd,0,0,0,sparse};
            sparse_reader = (struct mps_reader){read_source,&sparse_source};
            CHECK(sparse->slots[2].presence == MPS_SLOT_UNREGISTERED);
            CHECK(sparse->slots[6].presence == MPS_SLOT_ABSENT);
            CHECK(mps_readback(sparse, &id, 2, &out) == MPS_BAD);
            file.reads = 0;
            CHECK(mps_update_from_source(sparse, &id, 2, &model_reader, model_work, &stop) == MPS_BAD);
            CHECK(stop.reason == MPS_STOP_INVENTORY && !file.reads);
            CHECK(mps_encode_snapshot(&id, &sparse_reader, work, wire, sizeof(wire), &n, &stop) == MPS_BAD);
            CHECK(stop.reason == MPS_STOP_PAYLOAD && stop.missing_payloads == (1u << 7));
            CHECK(!mps_no_frame_initialize(&no_frame, &id));
            CHECK(!mps_update_from_source(sparse, &id, 7, &no_frame_reader, model_work, &stop));
            CHECK(!mps_encode_snapshot(&id, &sparse_reader, work, wire, sizeof(wire), &n, &stop));
            CHECK(n == 55 && !mps_validate_records(wire, n, &mask) && mask == 0x1c80u);
            CHECK(!memcmp(wire + 16, "\xff\xff\xff\xff\0\0\0\0", 8));
            CHECK(!memcmp(wire + 32, "\0\0", 2) && !memcmp(wire + 42, "\0\0\0\0", 4) && !wire[54]);
            CHECK(!mps_scalar_write(sparse, &id, 10, "\xff\xff", 2));
            CHECK(!mps_encode_snapshot(&id, &sparse_reader, work, wire, sizeof(wire), &n, &stop));
            CHECK(wire[32] == 0xff && wire[33] == 0xff);
            CHECK(mps_fullsync_admit(sparse, &id, &stop) == MPS_BAD && stop.reason == MPS_STOP_CONTROL);
            CHECK(!stop.missing_payloads && stop.required_bytes == 55 && stop.missing_control == 3);
            CHECK(!sparse->fullsync_flag && sparse->control_state == 0xffff);
            sparse->slots[2].presence = MPS_SLOT_PRESENT;
            CHECK(mps_fullsync_admit(sparse, &id, &stop) == MPS_BAD && stop.reason == MPS_STOP_INVENTORY);
            CHECK(!munmap(sparse, sizeof(*sparse)) && !close(sparse_fd));
        }
        CHECK(!close(fd) && !close(file.fd));
        free(model_work);
    }
    CHECK(!close(sockets[0]) && !close(sockets[1]));
    CHECK(!munmap(registry, sizeof(*registry)));
    free(work);
    printf("{\"checks\":%u,\"queue_consumed\":%u,\"memfd\":true,\"native_OSAL\":false,\"original_AP\":false,\"published\":false}\n",checks,worker.consumed);
    return 0;
}
