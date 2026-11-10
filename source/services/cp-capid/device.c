// SPDX-License-Identifier: GPL-2.0-only
#include <linux/module.h>
#include <linux/miscdevice.h>
#include <linux/fs.h>
#include <linux/of.h>
#include <linux/mutex.h>
#include <linux/sched.h>
#include <linux/slab.h>
#include <linux/magic.h>
#include <linux/interrupt.h>
#include <generated/utsrelease.h>
#include <crypto/sha2.h>
#include "core.h"
#include "mp_state.h"
#include "native_abi.h"
#include "table_lease.h"
#include "assets_generated.h"

static int ui_memory_only;
static char *model_tag;
static char *hdmi_profile=CP_CAPID_ONLY;
static char *dmm_audio_profile=CP_DMM_DISABLED;
static char *display_profile=CP_DISPLAY_DISABLED;
static char *mp_profile=CP_MP_DISABLED;
static char *imaging_profile=CP_IMAGING_DISABLED;
static char *cec_profile=CP_CEC_DISABLED;
static char *release_profile=CP_RELEASE_DISABLED;
static char *selector_profile=CP_SELECTOR_DISABLED;
static char *cold_profile=CP_COLD_DISABLED;
static unsigned int cold_boot_words[9];
static unsigned cold_boot_count;
static int cec_initial_power=-1;
static int mp_boot_byte=-1;
static unsigned long long table_offset=~0ULL;
module_param(ui_memory_only,int,0400);
module_param(model_tag,charp,0400);
module_param(hdmi_profile,charp,0400);
module_param(dmm_audio_profile,charp,0400);
module_param(display_profile,charp,0400);
module_param(mp_profile,charp,0400);
module_param(imaging_profile,charp,0400);
module_param(cec_profile,charp,0400);
module_param(release_profile,charp,0400);
module_param(selector_profile,charp,0400);
module_param(cold_profile,charp,0400);
module_param_array(cold_boot_words,uint,&cold_boot_count,0400);
MODULE_PARM_DESC(cold_profile,"disabled or virtual-cold-stage0-normal-v1: CAP-enable virtual event, source-proven raw0; not physical CP timing");
MODULE_PARM_DESC(cold_boot_words,"Explicit nine-word cold profile shared with boot-factor; not Sony device data");
MODULE_PARM_DESC(selector_profile,"disabled or virtual-ui-selector4037-v1: new local selector12 flag/token; tails and event consumer pending");
MODULE_PARM_DESC(release_profile,"disabled or virtual-ui-release-lock-accept-v1: guarded request acceptance only; resource arbitration/completion pending");
module_param(cec_initial_power,int,0400);
MODULE_PARM_DESC(cec_profile,"disabled or virtual-ui-cec-power-v1: owned virtual controller power only; no physical CEC communication");
MODULE_PARM_DESC(cec_initial_power,"Required explicit0 for new virtual CEC controller; disabled requires-1, not Sony initial state");
MODULE_PARM_DESC(imaging_profile,"disabled or virtual-ui-imaging-config-v1: owned oneway parameter+dirty handoff; downstream apply pending");
module_param(mp_boot_byte,int,0400);
MODULE_PARM_DESC(mp_profile,"disabled (default) or explicit virtual-ui-sparse-models-v1; no-frame model7 plus scalar models 10/11/12");
MODULE_PARM_DESC(mp_boot_byte,"Required explicit 0..255 when MP enabled; finite control initial condition, no Backup claim");
MODULE_PARM_DESC(display_profile,"disabled (default) or display-control-ui-v1; independent finite policy receiver, no frames");
MODULE_PARM_DESC(dmm_audio_profile,"disabled (default) or explicit functional-audio-unit063a-v1 allocation/query; no DMA or playback");
MODULE_PARM_DESC(hdmi_profile,"capid-only (default) or explicit disconnected-control-v1 local functional model");
module_param(table_offset,ullong,0400);
MODULE_PARM_DESC(ui_memory_only,"Required 1: isolated virtual hardware only");
MODULE_PARM_DESC(model_tag,"Required cp-capid-native-empty-ring-v1");
MODULE_PARM_DESC(table_offset,"Required explicit page-aligned stream2 offset; no default address");
static struct cp_state state;
static struct s2_cap_lease lease;
static DEFINE_MUTEX(state_lock);
static atomic_t reentry_fault=ATOMIC_INIT(0);
static atomic_t mp_reentry_fault=ATOMIC_INIT(0);
static unsigned long transaction_task;
static struct cp_record first_native_refusal;
static struct cp_record first_mp_native_refusal;
static bool registered;
static unsigned asset_files_hashed;

static struct cp_actor live_actor(void)
{
    struct task_struct *leader=READ_ONCE(current->group_leader);
    struct cp_actor a={0};
    char name[TASK_COMM_LEN]; unsigned i;
    if (!current->mm || !leader) return a;
    a.tgid=READ_ONCE(current->tgid);
    a.start_time=READ_ONCE(leader->start_time);
    a.start_boottime=READ_ONCE(leader->start_boottime);
    a.self_exec_id=READ_ONCE(leader->self_exec_id);
    a.leader_cookie=(unsigned long)leader;
    a.mm_cookie=(unsigned long)READ_ONCE(current->mm);
    for (i=0;i<sizeof(name);i++) name[i]=READ_ONCE(leader->comm[i]);
    name[sizeof(name)-1]=0;
    a.is_im=!strcmp(name,"im.elf") || !strcmp(name,"im");
    return a;
}
static int table_read(void *unused,cp_u64 off,void *out,size_t bytes)
{ return a7m5_stream2_cap_read(&lease,off,out,bytes); }
static int table_write(void *unused,cp_u64 off,const void *in,size_t bytes)
{ return a7m5_stream2_cap_write(&lease,off,in,bytes); }
static int table_publish(void *unused)
{ return a7m5_stream2_cap_publish(&lease); }
static int queue_stat(void *unused,cp_u32 qid,struct cp_queue *status)
{ return osal_stat_msgq(qid,status); }
static int allocate(void *unused,cp_u32 qid,void **body,unsigned bytes)
{ return osal_valloc_msg_wait(qid,body,bytes,0); }
static void source(void *unused,void *body,cp_u32 qid)
{ osal_set_msg_src(body,qid); }
static int send(void *unused,cp_u32 qid,void *body)
{ return osal_snd_msg(qid,body); }
static int release(void *unused,cp_u32 qid,void *body)
{ return osal_free_msg(qid,body); }
static int interrupted(void *unused) { return atomic_read(&reentry_fault)!=0; }
static int mp_interrupted(void *unused) { return interrupted(NULL) || atomic_read(&mp_reentry_fault)!=0; }
static int message_info(void *unused,void *body,u32 *src,int *bytes)
{
    if (!body || !src || !bytes) return CP_BAD;
    *bytes=osal_msg_size(body); *src=osal_get_msg_src(body);
    return *bytes<0 ? CP_BAD : 0;
}
static int dmm_identity(void *unused,struct da_identity *out) { return a7m5_dmm_audio_identity(out); }
static int dmm_transport(void *unused,const struct da_actor *a,int sync,da_u32 qid,da_u32 src,
                         void *body,int bytes,struct da_record *out,const struct da_guard *guard)
{ return a7m5_dmm_audio_transport(a,sync,qid,src,body,bytes,out,guard); }
static int display_send(void *unused,u32 qid,void *body) { return a7m5_display_control_send(qid,body); }
static int display_sync_send(void *unused,u32 qid,void *body) { return a7m5_display_control_sync_send(qid,body); }
static const struct cp_ops ops={
    .read=table_read,.write=table_write,.publish=table_publish,.queue=queue_stat,
    .allocate=allocate,.source=source,.send=send,.release=release,.interrupted=interrupted,
    .dmm_identity=dmm_identity,.dmm_transport=dmm_transport,
    .display_send=display_send,.display_sync_send=display_sync_send,
    .message_info=message_info,.mp_interrupted=mp_interrupted
};
static int receive_mp(int synchronous,u32 qid,void *body)
{
    struct cp_actor actor=live_actor();
    struct cp_mp_record record;
    int bytes=body ? osal_msg_size(body) : 0,rc;
    u32 src=body && bytes>=0 ? osal_get_msg_src(body) : 0;
    if (in_atomic() || irqs_disabled() || READ_ONCE(transaction_task)==(unsigned long)current) {
        unsigned n=body ? cp_record_prefix_bytes(qid,bytes,body) : 0;
        if (atomic_cmpxchg(&mp_reentry_fault,0,1)==0) {
            first_mp_native_refusal.actor=actor; first_mp_native_refusal.qid=qid;
            first_mp_native_refusal.source=src; first_mp_native_refusal.size=bytes;
            first_mp_native_refusal.synchronous=synchronous;
            first_mp_native_refusal.request_pointer=(unsigned long)body;
            first_mp_native_refusal.request_owner=body ? CP_OWNER_CALLER : CP_OWNER_NONE;
            first_mp_native_refusal.error=CP_BUSY; first_mp_native_refusal.raw_bytes=n;
            if (n) memcpy(first_mp_native_refusal.raw,body,n);
            smp_wmb(); atomic_set(&mp_reentry_fault,2);
        }
        pr_err("M5_CP_MP_BUSY qid=%#x source=%#x ptr=%px size=%d raw=%*phN tgid=%u caller_retained=1 rc=%d\n",
               qid,src,body,bytes,n,body,actor.tgid,CP_BUSY);
        return CP_BUSY;
    }
    mutex_lock(&state_lock); WRITE_ONCE(transaction_task,(unsigned long)current);
    if (mp_interrupted(NULL))
        rc=cp_mp_refuse(&state,&actor,synchronous,qid,src,body,bytes,CP_QUARANTINED);
    else rc=cp_mp_dispatch(&state,&actor,synchronous,qid,src,body,bytes,&ops,NULL);
    record=state.mp->last;
    if (bytes==CP_MP_UPDATE_BYTES && record.external.sequence==2) {
        unsigned offset;
        for (offset=0;offset<CP_MP_UPDATE_BYTES;offset+=64) {
            unsigned count=CP_MP_UPDATE_BYTES-offset<64 ? CP_MP_UPDATE_BYTES-offset : 64;
            pr_info("M5_MP_INCOMING_FIRST offset=%u raw=%*phN preflight=%d guard=%d metadata=%d control_readback=%d\n",
                offset,count,state.mp->update.wire+offset,record.preflight_rc,record.control_rc,
                record.metadata_rc,record.control_readback_rc);
        }
    }
    if (bytes==CP_MP_UPDATE_BYTES && (state.mp->update.received<3 || !(state.mp->update.received&255)))
        pr_info("M5_MP_AP_UPDATE received=%llu committed=%llu copied_records=%llu consumer_returns=%llu last_records=%u metadata=%d readback=%d request_owner=%u internal_owner=%u rc=%d virtual_internal_receiver=1 participant_known=%#llx participant_registered=%#llx flag=%u/%u state=%u/%u CP_Normal2=0 final_screen=0\n",
            (unsigned long long)state.mp->update.received,(unsigned long long)state.mp->update.committed,
            (unsigned long long)state.mp->update.copied_records,(unsigned long long)state.mp->update.consumer_returns,
            state.mp->update.records_consumed,state.mp->update.metadata_rc,state.mp->update.readback_rc,
            record.external.request_owner,record.internal_owner,rc,
            (unsigned long long)state.mp->participant_known,(unsigned long long)state.mp->participant_registered,
            record.flag_before,record.flag_after,record.state_before,record.state_after);
    WRITE_ONCE(transaction_task,0); mutex_unlock(&state_lock);
    if (bytes!=CP_MP_UPDATE_BYTES || rc || record.external.sequence<4 || !(record.external.sequence&255))
    pr_info("M5_CP_MP_REQUEST seq=%llu qid=%#x source=%#x request=%px reply=%px internal=%px bytes=%d raw=%*phN "
            "tgid=%u tid=%u rc=%d published=%u request_owner=%u reply_owner=%u internal_owner=%u "
            "internal_alloc=%d reply_alloc=%d send=%d internal_free=%d request_free=%d reply_free=%d "
            "internal_source=%#x internal_size=%d internal_enqueued=%u direct_consumer=%u "
            "metadata=%d preflight=%d control=%d control_readback=%d cp_state=%u/%u flag=%u/%u revision=%llu/%llu "
            "registry_revision=%llu model_mask=%#x allocation_uncertain=%u rollback=%d "
            "queue_qid=%#x queue_rc=%d queue_native_rc=%d queue_valid=%u queue_raw=%*phN queue_words=%u/%u/%u/%u\n",
            record.external.sequence,qid,src,body,(void *)(unsigned long)record.external.reply_pointer,
            (void *)(unsigned long)record.internal_pointer,bytes,record.external.raw_bytes,record.external.raw,
            actor.tgid,READ_ONCE(current->pid),rc,record.external.published,record.external.request_owner,
            record.external.reply_owner,record.internal_owner,record.internal_allocate_rc,record.external.allocate_rc,
            record.external.send_rc,record.internal_free_rc,record.external.request_free_rc,record.external.reply_free_rc,
            record.internal_source,record.internal_size,record.internal_enqueued,record.direct_consumer,
            record.metadata_rc,record.preflight_rc,record.control_rc,record.control_readback_rc,record.state_before,record.state_after,
            record.flag_before,record.flag_after,record.control_revision_before,record.control_revision_after,
            record.registry_revision,record.model_mask,record.allocation_uncertain,record.external.rollback_rc,
            MPS_DESTINATION,record.external.queue_rc,record.queue_native_rc,record.queue_native_rc==0,
            16,&record.external.queue,record.external.queue.queued,record.external.queue.async_callbacks,
            record.external.queue.broadcast,record.external.queue.sync_callback);
    return rc;
}
static int receive(int synchronous,u32 qid,void *body)
{
    struct cp_actor actor;
    struct cp_record record;
    struct cp_cec_state cec={0};
    struct cp_release_state release={0};
    struct cp_imaging_401c block401c={0};
    struct cp_imaging_tracking tracking={0};
    struct cp_imaging_word shift_reset={0};
    struct cp_imaging_word direct_zoom={0};
    struct cp_imaging_word parameter_mode={0};
    struct cp_imaging_callback callback={0};
    int bytes,rc;
    u32 src;
    /* Route before CP metadata/lock/reentry: display has its own complete native receiver. */
    if (cp_display_routed(&state,qid)) return cp_display_route(&state,synchronous,qid,body,&ops,NULL);
    if (cp_mp_routed(&state,qid)) return receive_mp(synchronous,qid,body);
    actor=live_actor(); bytes=body ? osal_msg_size(body) : 0;
    src=body && bytes>=0 ? osal_get_msg_src(body) : 0;
    if (!cp_endpoint_supported(&state,qid) &&
        (in_atomic() || irqs_disabled() || READ_ONCE(transaction_task)==(unsigned long)current)) {
        unsigned n=body ? cp_record_prefix_bytes(qid,bytes,body) : 0;
        pr_err("M5_CP_OUTSIDE_CONTEXT qid=%#x source=%#x ptr=%px size=%d raw=%*phN rc=%d caller_retained=1\n",
               qid,src,body,bytes,n,body,CP_BAD);
        return CP_BAD;
    }
    /* Queue stat is a shape check, not an owner pin; detect same-task callback reentry before locking. */
    if (in_atomic() || irqs_disabled() || READ_ONCE(transaction_task)==(unsigned long)current) {
        unsigned raw_bytes=body ? cp_record_prefix_bytes(qid,bytes,body) : 0;
        if (atomic_cmpxchg(&reentry_fault,0,1)==0) {
            first_native_refusal.actor=actor; first_native_refusal.qid=qid;
            first_native_refusal.source=src; first_native_refusal.size=bytes;
            first_native_refusal.synchronous=synchronous;
            first_native_refusal.request_pointer=(unsigned long)body;
            first_native_refusal.request_owner=body ? CP_OWNER_CALLER : CP_OWNER_NONE;
            first_native_refusal.error=CP_BUSY; first_native_refusal.raw_bytes=raw_bytes;
            if (raw_bytes) memcpy(first_native_refusal.raw,body,raw_bytes);
            smp_wmb(); atomic_set(&reentry_fault,2);
        }
        pr_err("M5_CP_CAPID_BUSY qid=%#x source=%#x ptr=%px size=%d raw=%*phN tgid=%u caller_retained=1 rc=%d\n",
               qid,src,body,bytes,raw_bytes,body,actor.tgid,CP_BUSY);
        return CP_BUSY;
    }
    mutex_lock(&state_lock);
    WRITE_ONCE(transaction_task,(unsigned long)current);
    if (bytes==48)
        pr_info("M5_CP_PIN_FRAME qid=%#x source=%#x raw=%*phN\n",qid,src,48,body);
    if (atomic_read(&reentry_fault))
        rc=cp_refuse(&state,&actor,synchronous,qid,src,body,bytes,CP_QUARANTINED);
    else
        rc=cp_dispatch(&state,&actor,synchronous,qid,src,body,bytes,&ops,NULL);
    if (atomic_read(&reentry_fault)) {
        if (!state.quarantined) state.first_failure=state.last;
        state.quarantined=1; state.pending=0; state.last.error=CP_QUARANTINED;
        if (state.first_failure.sequence==state.last.sequence) state.first_failure.error=CP_QUARANTINED;
        rc=CP_QUARANTINED;
    }
    record=state.last;
    if (qid==CP_QID && record.command==0x1002 && state.cold.enabled)
        pr_info("M5_CP_COLD_NORMAL profile=%s tgid=%u eligible=%u attempted=%u stage=%u reset_queued=%u reset_completed=%u reset_ptr=%px reset_owner=%u reset_raw=%12phN notification_enqueued=%u notification_ptr=%px notification_owner=%u notification_raw=%12phN reset_alloc=%d notification_alloc=%d send=%d cleanup=%d rc=%d virtual=1 physical_stage_timing_verified=0\n",
            cold_profile,actor.tgid,state.cold.eligible,state.cold.attempted,state.cold.stage,
            state.cold.reset_queued,state.cold.reset_completed,(void *)(unsigned long)state.cold.reset_pointer,
            state.cold.reset_owner,state.cold.reset_wire,state.cold.notification_enqueued,
            (void *)(unsigned long)state.cold.notification_pointer,state.cold.notification_owner,
            state.cold.notification_wire,state.cold.reset_alloc_rc,state.cold.notification_alloc_rc,
            state.cold.send_rc,state.cold.cleanup_rc,state.cold.error);
    if (qid==CP_IMAGING_QID && cp_imaging_unavailable_bytes(record.command) && record.published)
        pr_info("M5_CP_IMAGING_UNAVAILABLE seq=%llu command=%#x cookie=%#x status=0xf001 prepares=%llu controls=%llu virtual=1 not_Sony_data=1 prepared=0 downstream_applied=0 frames=0 rc=%d\n",
                record.sequence,record.command,state.imaging.last_unavailable_cookie,
                state.imaging.unavailable_prepares,state.imaging.unavailable_controls,rc);
    if (qid==CP_IMAGING_QID && record.command==0x4063 && !rc)
        pr_info("M5_CP_AGGREGATE_QUEUED seq=%llu bytes=%u readback_bytes=%llu submitted=%llu queued=%u uncertain=%u wire=%px verified=%px request_free=%d typed_parameters_applied=0 physical_CP=0 virtual=1 not_Sony_data=1\n",
                record.sequence,state.bulk4063.bytes,state.bulk4063.readback_bytes,
                state.bulk4063.submitted,state.bulk4063.queued,state.bulk4063.uncertain,
                state.bulk4063.wire,state.bulk4063.verified,record.request_free_rc);
    if (qid==CP_IMAGING_QID && record.command==0x416f && !rc)
        pr_info("M5_CP_POLICY416F seq=%llu first=%u first_known=%u second=%u second_known=%u revision=%llu dirty_pending=%u request_free=%d downstream_applied=0 virtual=1 not_Sony_data=1\n",
                record.sequence,(unsigned)state.imaging.policy416f.enabled,state.imaging.policy416f.enabled_known,
                (unsigned)state.imaging.policy416f.mode,state.imaging.policy416f.mode_known,
                state.imaging.policy416f.revision,state.imaging.dirty_pending,record.request_free_rc);
    if (qid==CP_RELEASE_QID) release=state.release;
    if (qid==CP_IMAGING_QID && record.command==0x401c) block401c=state.imaging.block401c;
    if (qid==CP_IMAGING_QID && record.command==0x404e) tracking=state.imaging.tracking;
    if (qid==CP_IMAGING_QID && record.command==0x4043) shift_reset=state.imaging.word4043;
    if (qid==CP_IMAGING_QID && record.command==0x409c) direct_zoom=state.imaging.direct_zoom;
    if (qid==CP_IMAGING_QID && record.command==0x4028) parameter_mode=state.imaging.parameter_mode;
    if (qid==CP_IMAGING_QID && record.command==0x4023)
        pr_info("M5_IMAGING_4023 seq=%llu origin=%#x state_804=%#x value_89c=%#x clear_state=%u change_counter=%u revision=%llu event_pending=%u setter_rc=%d readback_rc=%d request_free=%d rc=%d original_CP_prestate=unknown downstream_AF_applied=0\n",
                record.sequence,state.imaging.block4022.origin,state.imaging.block4022.state_804,
                (unsigned)state.imaging.block4022.value_89c,(unsigned)state.imaging.block4022.clear_state,
                (unsigned)state.imaging.block4022.change_counter,
                (unsigned long long)state.imaging.block4022.revision,
                state.imaging.block4022.post_handler_event_pending,record.setter_rc,record.readback_rc,
                record.request_free_rc,rc);
    if (qid==CP_IMAGING_QID && record.command==0x4070) callback=state.imaging.callback;
    if (qid==CP_CEC_QID) {
        cec=state.cec;
        cec.control.power=state.cec.control.power;
    }
    WRITE_ONCE(transaction_task,0);
    mutex_unlock(&state_lock);
    pr_info("M5_CP_CAPID_REQUEST seq=%llu qid=%#x source=%#x ptr=%px reply=%px size=%d raw=%*phN "
            "tgid=%u tid=%u sync=%d rc=%d published=%u req_owner=%u reply_owner=%u alloc=%d send=%d "
            "reqfree=%d replyfree=%d rollback=%d table_uncertain=%u "
            "setter=%d readback=%d control_before=%u/%u/%u control_after=%u/%u/%u control_uncertain=%u release_stage=%d\n",
            (unsigned long long)record.sequence,qid,src,body,(void *)(unsigned long)record.reply_pointer,
            bytes,record.raw_bytes,record.raw,actor.tgid,READ_ONCE(current->pid),synchronous,rc,record.published,
            record.request_owner,record.reply_owner,record.allocate_rc,record.send_rc,
            record.request_free_rc,record.reply_free_rc,record.rollback_rc,record.table_uncertain,
            record.setter_rc,record.readback_rc,record.control_before.raw,record.control_before.selector,
            record.control_before.format,record.control_after.raw,record.control_after.selector,
            record.control_after.format,record.control_uncertain,record.release_stage);
    if (qid==CP_IMAGING_QID && record.command==0x401c)
        pr_info("M5_IMAGING_401c seq=%llu known=%u revision=%llu raw=%*phN fields=%#x/%#x/%#x/%#x/%#x/%#x accumulator_known=%u accumulator=%#x accumulator_revision=%llu event_pending=%u setter_rc=%d readback_rc=%d request_free=%d rc=%d downstream_applied=0 physical_ASIC=0\n",
                record.sequence,block401c.known,block401c.revision,16,block401c.raw,
                block401c.fields[0].raw,block401c.fields[1].raw,block401c.fields[2].raw,
                block401c.fields[3].raw,block401c.fields[4].raw,block401c.fields[5].raw,
                block401c.accumulator.known,block401c.accumulator.raw,block401c.accumulator.revision,
                block401c.post_handler_event_pending,record.setter_rc,record.readback_rc,record.request_free_rc,rc);
    if (qid==CP_IMAGING_QID && record.command==0x4043)
        pr_info("M5_IMAGING_4043 seq=%llu known=%u logical_byte=%u revision=%llu dirty=%u dirty_revision=%llu setter_rc=%d readback_rc=%d request_free=%d rc=%d downstream_applied=0 physical_ASIC=0\n",
                record.sequence,shift_reset.known,(unsigned)shift_reset.raw,shift_reset.revision,
                state.imaging.common_dirty,state.imaging.dirty_revision,record.setter_rc,
                record.readback_rc,record.request_free_rc,rc);
    if (qid==CP_IMAGING_QID && record.command==0x409c)
        pr_info("M5_IMAGING_409c seq=%llu origin=%#x known=%u logical_byte=%u revision=%llu dirty=%u dirty_revision=%llu setter_rc=%d readback_rc=%d request_free=%d rc=%d original_CP_prestate_verified=0 physical_zoom_applied=0\n",
                record.sequence,state.imaging.direct_zoom_origin,direct_zoom.known,(unsigned)direct_zoom.raw,
                direct_zoom.revision,state.imaging.common_dirty,state.imaging.dirty_revision,
                record.setter_rc,record.readback_rc,record.request_free_rc,rc);
    if (qid==CP_IMAGING_QID && record.command==0x4028)
        pr_info("M5_IMAGING_4028 seq=%llu origin=%#x known=%u logical_mode=%u revision=%llu dirty=%u dirty_revision=%llu setter_rc=%d readback_rc=%d request_free=%d rc=%d original_CP_state_verified=0 ring_used=0\n",
                record.sequence,state.imaging.parameter_mode_origin,parameter_mode.known,(unsigned)parameter_mode.raw,
                parameter_mode.revision,state.imaging.common_dirty,state.imaging.dirty_revision,
                record.setter_rc,record.readback_rc,record.request_free_rc,rc);
    if (qid==CP_IMAGING_QID && record.command==0x4070)
        pr_info("M5_IMAGING_4070 seq=%llu origin=%#x queued=%u bytes=%u descriptor=%*phN submitted=%llu dequeued=%u processed=%u completed=%u event_pending=%u setter_rc=%d readback_rc=%d request_free=%d rc=%d original_callback_executed=0\n",
                record.sequence,callback.origin,callback.queued,callback.work_bytes,28,callback.work,
                callback.submitted,callback.dequeued,callback.processed,callback.completed,
                callback.post_handler_event_pending,record.setter_rc,record.readback_rc,record.request_free_rc,rc);
    if (qid==CP_IMAGING_QID && record.command==0x404e)
        pr_info("M5_IMAGING_404e seq=%llu origin=%#x mode_known=%u mode=%u queued=%u bytes=%u work=%*phN submitted=%llu dequeued=%u processed=%u completed=%u event_pending=%u setter_rc=%d readback_rc=%d request_free=%d rc=%d original_internal_OSAL=0 original_CP_mode_verified=0\n",
                record.sequence,tracking.origin,tracking.mode_known,tracking.mode,tracking.queued,
                tracking.work_bytes,12,tracking.work,tracking.submitted,tracking.dequeued,
                tracking.processed,tracking.completed,tracking.post_handler_event_pending,
                record.setter_rc,record.readback_rc,record.request_free_rc,rc);
    if (qid==CP_RELEASE_QID && record.command==0x4037)
        pr_info("M5_SELECTOR_4037 seq=%llu origin=%#x slots=%u index=%u flag_known=%u flag=%u token_known=%u token=%#x revision=%llu readbacks=%llu accepted=%llu tail_pending=%u event_sent=%u resource_completed=%u setter_rc=%d readback_rc=%d inventory_rc=%d request_free=%d rc=%d original_prestate=unknown downstream_token_applied=0\n",
                record.sequence,state.selector.origin,CP_SELECTOR_SLOTS,state.selector.last_index,
                state.selector.slot[state.selector.last_index].flag_known,
                (unsigned)state.selector.slot[state.selector.last_index].flag,
                state.selector.slot[state.selector.last_index].token_known,
                state.selector.slot[state.selector.last_index].token,
                (unsigned long long)state.selector.slot[state.selector.last_index].revision,
                (unsigned long long)state.selector.readbacks,
                (unsigned long long)state.selector.accepted,state.selector.tail_pending,state.selector.event_sent,
                state.selector.resource_completed,record.setter_rc,record.readback_rc,
                record.release_inventory_rc,record.request_free_rc,rc);
    if (qid==CP_RELEASE_QID && record.command==0x403d)
        pr_info("M5_RELEASE_LOCK seq=%llu enabled=%u requested_known=%u suppressed_known=%u deferred_known=%u requested=%#x suppressed=%#x effective=%#x outstanding=%u accepted=%llu enqueued=%llu retired=%llu inventories=%llu unbound_inventories=%llu no_frame_reads=%llu table_bytes=%llu arbiter_pending=%u maintenance_pending=%u resource_completed=%u queue=%u/%u/%u/%u queue_native_rc=%d queue_rc=%d inventory_rc=%d metadata_rc=%d interrupt_rc=%d queue_shape_only=1 queue_owner_pin_verified=0 rc=%d physical_CP=0\n",
                record.sequence,release.enabled,release.requested_known,release.suppressed_known,
                release.deferred_known,release.requested,release.suppressed,release.effective,
                release.deferred_outstanding,release.accepted,release.reply_enqueued,release.request_retired,
                release.inventory_checks,release.inventory_unbound,release.no_frame_reads,release.table_bytes_checked,
                release.arbiter_pending,release.maintenance_pending,release.resource_completed,
                record.queue.queued,record.queue.async_callbacks,record.queue.broadcast,record.queue.sync_callback,
                record.release_queue_native_rc,record.queue_rc,record.release_inventory_rc,
                record.release_metadata_rc,record.release_interrupt_rc,rc);
    if (qid==CP_CEC_QID)
        pr_info("M5_CEC_POWER seq=%llu generation=%llu desired=%u applied=%u controller=%u logical=%u "
                "initialized=%u suspended=%u apply_count=%llu control_readbacks=%llu get_count=%llu "
                "commits=%llu metadata=%d interrupted=%d published=%u request_free=%d rc=%d physical_CEC=0\n",
                record.sequence,cec.generation,cec.desired_power,cec.applied_power,cec.control.power,
                (unsigned)cec.logical_state,cec.initialized,cec.suspended,cec.apply_count,cec.control_readbacks,
                cec.get_count,cec.commits,record.cec_metadata_rc,record.cec_interrupt_rc,record.published,
                record.request_free_rc,rc);
    return rc;
}
static int async_send(u32 qid,void *body) { return receive(0,qid,body); }
static int sync_send(u32 qid,void *body) { return receive(1,qid,body); }
static const struct cp_public_ops public_ops={.send=async_send,.sync_send=sync_send};

struct diagnostic { char text[16000]; size_t bytes; };
static int diagnostic_open(struct inode *inode,struct file *file)
{
    struct diagnostic *d;
    unsigned char header[20]={0},again[20]={0};
    struct cp_record *r,*f,context_refusal={0}; int rc,second_rc=CP_NOT_CALLED;
    struct cp_hdmi_model *m=&state.hdmi;
    struct cp_hdmi_values values={0}; int model_rc;
    const struct cp_imaging_param_entry *param;
    unsigned param_i;
    if ((file->f_flags&O_ACCMODE)!=O_RDONLY) return -EPERM;
    d=kmalloc(sizeof(*d),GFP_KERNEL); if (!d) return -ENOMEM;
    mutex_lock(&state_lock);
    rc=table_read(NULL,0,header,20);
    if (!rc) second_rc=table_read(NULL,0,again,20);
    if (!rc && !second_rc && memcmp(header,again,20)) rc=CP_BAD;
    r=&state.last; f=&state.first_failure;
    if (atomic_read(&reentry_fault)==2) { smp_rmb(); context_refusal=first_native_refusal; }
    d->bytes=scnprintf(d->text,sizeof(d->text),
        "model=%s ui_memory_only=1 registered=%u phase=%u pending=%u quarantined=%u reentry_fault=%d "
        "lease_generation=%llu logical=%#llx physical=%#llx bytes=%llu lease_published=%u "
        "table20=%*phN table_read_rc=%d table_second_read_rc=%d "
        "owner_bound=%u tgid=%u start=%llu boottime=%llu exec=%llu leader=%#llx mm=%#llx "
        "producers=%u borrowers=%u requests=%llu replies_enqueued=%llu request_frees=%llu reply_frees=%llu "
        "rejected=%llu unknown=%llu sync_rejected=%llu caller_retained_rejections=%llu "
        "last_seq=%llu last_qid=%#x last_source=%#x last_size=%d last_raw=%*phN "
        "last_error=%d last_request=%px last_reply=%px last_req_owner=%u last_reply_owner=%u last_published=%u "
        "last_alloc=%d last_send=%d last_reqfree=%d last_replyfree=%d last_rollback=%d last_publish=%d "
        "first_outside_seq=%llu outside_qid=%#x outside_source=%#x outside_request=%px outside_error=%d outside_raw=%*phN "
        "first_failure_seq=%llu retained_request=%px retained_reply=%px failure_qid=%#x failure_source=%#x "
        "failure_tgid=%u failure_exec=%llu failure_req_owner=%u failure_reply_owner=%u "
        "failure_raw=%*phN failure_error=%d failure_published=%u failure_reqfree=%d failure_replyfree=%d "
        "table_uncertain=%u context_retained_request=%px context_qid=%#x context_source=%#x context_raw=%*phN "
        "context_tgid=%u context_exec=%llu queue_shape_only=1 owner_pin_verified=0 trusted_native_valloc_only=1 "
        "asset_files_hashed=%u running_kernel_ram_hash=0 loaded_module_text_hash=0 "
        "host_launch_content_verification_required=1 physical_asic_verified=0 valid_capture_records=0 "
        "image_buffers=0 ready=0 native_runtime_verified=0 AP_teardown_verified=0 unload_supported=0\n",
        CP_MODEL,registered,state.phase,state.pending,state.quarantined,atomic_read(&reentry_fault),
        (unsigned long long)lease.generation,(unsigned long long)lease.logical,
        (unsigned long long)lease.physical,(unsigned long long)lease.bytes,state.lease_published,
        20,header,rc,second_rc,state.owner_bound,state.owner.tgid,
        (unsigned long long)state.owner.start_time,(unsigned long long)state.owner.start_boottime,
        (unsigned long long)state.owner.self_exec_id,(unsigned long long)state.owner.leader_cookie,
        (unsigned long long)state.owner.mm_cookie,state.producers,state.borrowers,
        (unsigned long long)state.requests,(unsigned long long)state.replies,
        (unsigned long long)state.request_frees,(unsigned long long)state.reply_frees,
        (unsigned long long)state.rejected,(unsigned long long)state.unknown,
        (unsigned long long)state.synchronous_rejected,(unsigned long long)state.caller_retained,
        (unsigned long long)r->sequence,r->qid,r->source,r->size,r->raw_bytes,r->raw,r->error,
        (void *)(unsigned long)r->request_pointer,(void *)(unsigned long)r->reply_pointer,
        r->request_owner,r->reply_owner,r->published,r->allocate_rc,r->send_rc,
        r->request_free_rc,r->reply_free_rc,r->rollback_rc,r->publish_rc,
        (unsigned long long)state.first_outside.sequence,state.first_outside.qid,state.first_outside.source,
        (void *)(unsigned long)state.first_outside.request_pointer,state.first_outside.error,
        state.first_outside.raw_bytes,state.first_outside.raw,
        (unsigned long long)f->sequence,(void *)(unsigned long)f->request_pointer,
        (void *)(unsigned long)f->reply_pointer,f->qid,f->source,f->actor.tgid,
        (unsigned long long)f->actor.self_exec_id,f->request_owner,f->reply_owner,
        f->raw_bytes,f->raw,f->error,f->published,f->request_free_rc,f->reply_free_rc,
        f->table_uncertain,(void *)(unsigned long)context_refusal.request_pointer,
        context_refusal.qid,context_refusal.source,context_refusal.raw_bytes,context_refusal.raw,
        context_refusal.actor.tgid,(unsigned long long)context_refusal.actor.self_exec_id,asset_files_hashed);
    d->bytes+=scnprintf(d->text+d->bytes,sizeof(d->text)-d->bytes,
        "cold_profile=%s cold_enabled=%u cold_stage=%u cold_eligible=%u cold_attempted=%u cold_quarantined=%u cold_reset_queued=%u cold_reset_completed=%u cold_reset_owner=%u cold_notification_enqueued=%u cold_notification_owner=%u cold_notifications=%llu cold_error=%d cold_virtual=1 cold_physical_stage_timing_verified=0\n",
        cold_profile,state.cold.enabled,state.cold.stage,state.cold.eligible,state.cold.attempted,
        state.cold.quarantined,state.cold.reset_queued,state.cold.reset_completed,state.cold.reset_owner,
        state.cold.notification_enqueued,state.cold.notification_owner,
        (unsigned long long)state.cold.notifications,state.cold.error);
    d->bytes+=scnprintf(d->text+d->bytes,sizeof(d->text)-d->bytes,
        "face_detection_override_known=%u face_detection_override=%u face_detection_override_revision=%llu face_detection_external_helper_executed=0 face_detection_virtual=1\n",
        state.imaging.face_detection_override.known,state.imaging.face_detection_override.raw,
        (unsigned long long)state.imaging.face_detection_override.revision);
    d->bytes+=scnprintf(d->text+d->bytes,sizeof(d->text)-d->bytes,
        "imaging_4139_copied=%u imaging_4139_revision=%llu imaging_4139_bytes=208 imaging_4139_raw=%64phN%64phN%64phN%16phN imaging_4139_downstream_applied=0\n",
        state.bulk4139.copied,(unsigned long long)state.bulk4139.revision,
        state.bulk4139.data,state.bulk4139.data+64,state.bulk4139.data+128,state.bulk4139.data+192);
    model_rc=cp_hdmi_readback(&state,&values);
    d->bytes+=scnprintf(d->text+d->bytes,sizeof(d->text)-d->bytes,
        "hdmi_profile=%s control_generation=%llu model_created=%u model_bound=%u model_readback_rc=%d "
        "manager=%px current=%px current_state=%u shared=%px wrapper=%px parameter=%px adf=%px routes=%px "
        "manager_current=%px manager_shared=%px shared_wrapper=%px wrapper_parameter=%px "
        "raw_premium=%u premium_selector=%u adf_format=%u route_source=%u route_known=%u route_count=%u "
        "route_capacity=%u route_entries=%px connector=%u computed_active=%u active_known=%u guard244=%u guard246=%u "
        "route_mask=%u route_aggregate=%u notifications=%u premium_writes=%llu premium_readbacks=%llu "
        "format_writes=%llu format_readbacks=%llu control_commits=%llu control_rollbacks=%llu "
        "last_setter_rc=%d last_readback_rc=%d control_before=%u/%u/%u control_after=%u/%u/%u "
        "control_uncertain=%u failure_setter_rc=%d failure_readback_rc=%d failure_control_uncertain=%u failure_rollback_rc=%d "
        "native_cp_ctor_executed=0 native_cp_binder_executed=0 physical_HDMI_verified=0 frames=0\n",
        hdmi_profile,(unsigned long long)state.instance_generation,m->created,m->bound,model_rc,
        &m->manager,&m->current_state,m->current_state.state,&m->shared,&m->wrapper,&m->parameter,&m->adf,&m->routes,
        m->manager.current_state,m->manager.shared,m->shared.wrapper,m->wrapper.parameter,
        m->shared.raw_premium,m->parameter.premium_selector,m->adf.format,m->routes.source,m->routes.known,
        m->routes.count,m->routes.capacity,m->routes.entries,m->routes.connector,values.active,model_rc==0,
        m->routes.guard244,m->routes.guard246,m->routes.mask,m->routes.aggregate,m->routes.notifications,
        (unsigned long long)m->premium_writes,(unsigned long long)m->premium_readbacks,
        (unsigned long long)m->format_writes,(unsigned long long)m->format_readbacks,
        (unsigned long long)m->commits,(unsigned long long)m->rollbacks,r->setter_rc,r->readback_rc,
        r->control_before.raw,r->control_before.selector,r->control_before.format,
        r->control_after.raw,r->control_after.selector,r->control_after.format,r->control_uncertain,
        f->setter_rc,f->readback_rc,f->control_uncertain,f->rollback_rc);
    d->bytes+=scnprintf(d->text+d->bytes,sizeof(d->text)-d->bytes,
        "hdmi_tc_known=%u hdmi_tc_output_u32=%#x hdmi_tc_model_readback_rc=%d hdmi_tc_writes=%llu "
        "hdmi_tc_readbacks=%llu hdmi_tc_active_output_verified=0\n",values.tc_known,values.tc_output,model_rc,
        m->tc_output_writes,m->tc_output_readbacks);
    d->bytes+=scnprintf(d->text+d->bytes,sizeof(d->text)-d->bytes,
        "hdmi_generic_count=%u hdmi_generic_writes=%llu hdmi_generic_local_store=1 "
        "original_per_command_semantics_verified=0 physical_HDMI=0\n",
        m->generic_count,(unsigned long long)m->generic_writes);
    {
        cp_u32 path=0;
        int path_rc=cp_hdmi_get_generic(&state,CP_ADF_PATH_KEY,&path);
        d->bytes+=scnprintf(d->text+d->bytes,sizeof(d->text)-d->bytes,
            "adf_path_known=%u adf_path_raw=%#x adf_path_readback_rc=%d adf_path_virtual=1 adf_path_pixels_consumed=0\n",
            path_rc==0,path,path_rc);
        path=0; path_rc=cp_hdmi_get_generic(&state,CP_LEVEL_KEY,&path);
        d->bytes+=scnprintf(d->text+d->bytes,sizeof(d->text)-d->bytes,
            "digital_level_control_known=%u digital_level_enabled=%u digital_level_readback_rc=%d digital_level_virtual=1 digital_level_samples=0\n",
            path_rc==0,path,path_rc);
        path=0; path_rc=cp_hdmi_get_generic(&state,CP_ONEWAY_QID,&path);
        d->bytes+=scnprintf(d->text+d->bytes,sizeof(d->text)-d->bytes,
            "oneway_91170319_known=%u oneway_91170319_raw=%#x oneway_91170319_readback_rc=%d oneway_91170319_virtual=1\n",
            path_rc==0,path,path_rc);
    }
#define OBJECT_DIAGNOSTIC(field) d->bytes+=scnprintf(d->text+d->bytes,sizeof(d->text)-d->bytes, \
        "object_" #field "_owner=%px object_" #field "_generation=%llu object_" #field "_bytes=%llu\n", \
        m->field.id.owner,(unsigned long long)m->field.id.generation,(unsigned long long)m->field.id.bytes)
    OBJECT_DIAGNOSTIC(manager); OBJECT_DIAGNOSTIC(current_state); OBJECT_DIAGNOSTIC(shared);
    OBJECT_DIAGNOSTIC(wrapper); OBJECT_DIAGNOSTIC(parameter); OBJECT_DIAGNOSTIC(adf); OBJECT_DIAGNOSTIC(routes);
    d->bytes+=scnprintf(d->text+d->bytes,sizeof(d->text)-d->bytes,
        "dmm_audio_profile=%s audio_enabled=%u audio_abi=%u audio_instance=%llu audio_physical=%#llx audio_span=%#llx "
        "audio_last_seq=%llu audio_handle=%#x audio_serial=%llu audio_extent=%#llx audio_published=%u audio_error=%d "
        "audio_req_owner=%u audio_reply_owner=%u audio_alloc=%d audio_send=%d audio_reqfree=%d audio_replyfree=%d "
        "audio_unmap=%d audio_DMA_verified=0 audio_codec_verified=0 audio_playback_verified=0\n",
        dmm_audio_profile,state.audio.enabled,state.audio.identity.abi,state.audio.identity.instance,
        state.audio.identity.physical,state.audio.identity.span_bytes,state.audio.last.sequence,
        state.audio.last.lease.handle,state.audio.last.lease.serial,state.audio.last.lease.physical,
        state.audio.last.published,state.audio.last.error,state.audio.last.request_owner,state.audio.last.reply_owner,
        state.audio.last.allocate_rc,state.audio.last.send_rc,state.audio.last.request_free_rc,
        state.audio.last.reply_free_rc,state.audio.last.unmap_rc);
    d->bytes+=scnprintf(d->text+d->bytes,sizeof(d->text)-d->bytes,
        "display_profile=%s display_enabled=%u display_independent_lock=1 display_transactions_in_cp_last=0 "
        "display_state_device=/dev/a7m5-display-control-state display_native_verified=0 physical_LCD=0 frames=0\n",
        display_profile,state.display_enabled);
    d->bytes+=scnprintf(d->text+d->bytes,sizeof(d->text)-d->bytes,
        "imaging_profile=%s imaging_enabled=%u imaging_generation=%llu imaging_accepted=%llu "
        "imaging_handler_effects=%llu imaging_readbacks=%llu imaging_dirty=%u imaging_dirty_revision=%llu "
        "functional_apply_pending=%u downstream_applied=0 imaging_replies=0 "
        "imaging_40b8_known=%u imaging_40b8_u32=%#x imaging_40b8_revision=%llu "
        "imaging_402a_known=%u imaging_402a_u32=%#x imaging_402a_revision=%llu "
        "imaging_40af_known=%u imaging_40af_u32=%#x imaging_40af_revision=%llu physical_ASIC_verified=0\n",
        imaging_profile,state.imaging.enabled,state.imaging.generation,state.imaging.accepted,
        state.imaging.handler_effects,state.imaging.readbacks,(unsigned)state.imaging.common_dirty,
        state.imaging.dirty_revision,state.imaging.dirty_pending,
        state.imaging.word40b8.known,state.imaging.word40b8.raw,state.imaging.word40b8.revision,
        state.imaging.word402a.known,state.imaging.word402a.raw,state.imaging.word402a.revision,
        state.imaging.word40af.known,state.imaging.word40af.raw,state.imaging.word40af.revision);
    d->bytes+=scnprintf(d->text+d->bytes,sizeof(d->text)-d->bytes,
        "imaging_params=local imaging_params_slots=%u revision=%llu writes=%llu last_command=%#x event_pending=%u",
        CP_IMAGING_PARAM_SLOTS,(unsigned long long)state.params.revision,
        (unsigned long long)state.params.writes,state.params.last_command,
        state.imaging.post_handler_event_pending);
    param=cp_imaging_param_lookup(state.params.last_command);
    if (param) {
        const struct cp_imaging_param_field *fields=cp_imaging_param_fields(param);
        for (param_i=0;param_i<param->count && param_i<CP_IMAGING_PARAM_MAX_FIELDS;param_i++)
            d->bytes+=scnprintf(d->text+d->bytes,sizeof(d->text)-d->bytes,
                " slot%u_offset=%#x slot%u_value=%#x",param_i,cp_imaging_param_offset(fields[param_i].slot),
                param_i,state.params.value[fields[param_i].slot]);
    }
    d->bytes+=scnprintf(d->text+d->bytes,sizeof(d->text)-d->bytes,
        " original_CP_prestate=unknown downstream_applied=0\n");
    d->bytes+=scnprintf(d->text+d->bytes,sizeof(d->text)-d->bytes,
        "imaging_4043_known=%u imaging_4043_logical_byte=%u imaging_4043_revision=%llu original_CP_prestate_verified=0\n",
        state.imaging.word4043.known,(unsigned)state.imaging.word4043.raw,state.imaging.word4043.revision);
    d->bytes+=scnprintf(d->text+d->bytes,sizeof(d->text)-d->bytes,
        "imaging_direct_zoom_origin=%#x imaging_direct_zoom_known=%u imaging_direct_zoom_logical_byte=%u "
        "imaging_direct_zoom_revision=%llu imaging_direct_zoom_initial_writes=%llu "
        "imaging_direct_zoom_initial_readbacks=%llu original_CP_prestate_verified=0 physical_zoom_applied=0\n",
        state.imaging.direct_zoom_origin,state.imaging.direct_zoom.known,(unsigned)state.imaging.direct_zoom.raw,
        state.imaging.direct_zoom.revision,state.imaging.direct_zoom_initial_writes,state.imaging.direct_zoom_initial_readbacks);
    d->bytes+=scnprintf(d->text+d->bytes,sizeof(d->text)-d->bytes,
        "imaging_parameter_mode_origin=%#x imaging_parameter_mode_known=%u imaging_parameter_mode_logical=%u "
        "imaging_parameter_mode_revision=%llu imaging_parameter_mode_initial_writes=%llu "
        "imaging_parameter_mode_initial_readbacks=%llu original_CP_state_verified=0\n",
        state.imaging.parameter_mode_origin,state.imaging.parameter_mode.known,(unsigned)state.imaging.parameter_mode.raw,
        state.imaging.parameter_mode.revision,state.imaging.parameter_mode_initial_writes,state.imaging.parameter_mode_initial_readbacks);
    d->bytes+=scnprintf(d->text+d->bytes,sizeof(d->text)-d->bytes,
        "imaging_callback_origin=%#x imaging_callback_queued=%u imaging_callback_bytes=%u "
        "imaging_callback_work28=%*phN imaging_callback_submitted=%llu imaging_callback_dequeued=%u "
        "imaging_callback_processed=%u imaging_callback_completed=%u imaging_callback_event_pending=%u "
        "original_callback_executed=0 original_1010_notification_sent=0\n",
        state.imaging.callback.origin,state.imaging.callback.queued,state.imaging.callback.work_bytes,28,state.imaging.callback.work,
        state.imaging.callback.submitted,state.imaging.callback.dequeued,state.imaging.callback.processed,
        state.imaging.callback.completed,state.imaging.callback.post_handler_event_pending);
    d->bytes+=scnprintf(d->text+d->bytes,sizeof(d->text)-d->bytes,
        "imaging_401c_known=%u imaging_401c_revision=%llu imaging_401c_raw16=%*phN "
        "imaging_401c_accumulator_known=%u imaging_401c_accumulator_u32=%#x "
        "imaging_401c_accumulator_revision=%llu imaging_401c_event_pending=%u original_CP_event_executed=0\n",
        state.imaging.block401c.known,state.imaging.block401c.revision,16,state.imaging.block401c.raw,
        state.imaging.block401c.accumulator.known,state.imaging.block401c.accumulator.raw,
        state.imaging.block401c.accumulator.revision,state.imaging.block401c.post_handler_event_pending);
    {
        unsigned i;
        for (i=0;i<6;i++)
            d->bytes+=scnprintf(d->text+d->bytes,sizeof(d->text)-d->bytes,
                "imaging_401c_field%u_known=%u imaging_401c_field%u_u32=%#x imaging_401c_field%u_revision=%llu\n",
                i,state.imaging.block401c.fields[i].known,i,state.imaging.block401c.fields[i].raw,
                i,state.imaging.block401c.fields[i].revision);
    }
    d->bytes+=scnprintf(d->text+d->bytes,sizeof(d->text)-d->bytes,
        "imaging_tracking_origin=%#x imaging_tracking_mode_known=%u imaging_tracking_mode=%u "
        "imaging_tracking_initial_writes=%llu imaging_tracking_initial_readbacks=%llu "
        "imaging_tracking_queued=%u imaging_tracking_bytes=%u imaging_tracking_work12=%*phN "
        "imaging_tracking_submitted=%llu imaging_tracking_dequeued=%u imaging_tracking_processed=%u "
        "imaging_tracking_completed=%u imaging_tracking_event_pending=%u original_internal_OSAL_executed=0 original_CP_mode_verified=0\n",
        state.imaging.tracking.origin,state.imaging.tracking.mode_known,state.imaging.tracking.mode,
        state.imaging.tracking.initial_writes,state.imaging.tracking.initial_readbacks,
        state.imaging.tracking.queued,state.imaging.tracking.work_bytes,12,state.imaging.tracking.work,
        state.imaging.tracking.submitted,state.imaging.tracking.dequeued,state.imaging.tracking.processed,
        state.imaging.tracking.completed,state.imaging.tracking.post_handler_event_pending);
    d->bytes+=scnprintf(d->text+d->bytes,sizeof(d->text)-d->bytes,
        "imaging_4022_origin=%#x fields_known=%#x gate_known=%u clear_state_known=%u counter_known=%u "
        "initial_writes=%llu initial_readbacks=%llu revision=%llu gate=%u clear_state=%u change_counter=%u "
        "af_area=%#x spot_x=%u spot_y=%u local=%u semiwide=%u semimulti=%u semiwide_ex=%u "
        "spot_size=%#x tracking_mode=%#x hv_state=%#x registered_state=%#x custom_mr_exec=%#x custom_mr_check=%#x "
        "state_804=%#x value_89c=%#x "
        "frame_width=%u frame_height=%u event_pending=%u route_record_sent=%u checker_executed=%u "
        "resource_completed=%u downstream_applied=%u original_CP_prestate=unknown original_event_executed=0 physical_AF_applied=0\n",
        state.imaging.block4022.origin,state.imaging.block4022.fields_known,state.imaging.block4022.gate_known,
        state.imaging.block4022.clear_state_known,state.imaging.block4022.change_counter_known,
        (unsigned long long)state.imaging.block4022.initial_writes,
        (unsigned long long)state.imaging.block4022.initial_readbacks,
        (unsigned long long)state.imaging.block4022.revision,(unsigned)state.imaging.block4022.gate,
        (unsigned)state.imaging.block4022.clear_state,(unsigned)state.imaging.block4022.change_counter,
        state.imaging.block4022.af_area,state.imaging.block4022.spot_x,state.imaging.block4022.spot_y,
        state.imaging.block4022.focus_area_local_num,state.imaging.block4022.focus_area_semiwide_num,
        state.imaging.block4022.focus_area_semimulti_num,state.imaging.block4022.focus_area_semiwide_num_ex,
        state.imaging.block4022.spot_size,state.imaging.block4022.tracking_mode,
        state.imaging.block4022.horizontal_and_vertical_state,state.imaging.block4022.registered_state,
        state.imaging.block4022.custom_mr_execution_state,state.imaging.block4022.custom_mr_recall_checkbox_status,
        state.imaging.block4022.state_804,(unsigned)state.imaging.block4022.value_89c,
        state.imaging.block4022.frame_width,state.imaging.block4022.frame_height,
        state.imaging.block4022.post_handler_event_pending,state.imaging.block4022.route_record_sent,
        state.imaging.block4022.checker_executed,state.imaging.block4022.resource_completed,
        state.imaging.block4022.downstream_applied);
    d->bytes+=scnprintf(d->text+d->bytes,sizeof(d->text)-d->bytes,
        "selector_profile=%s selector_enabled=%u selector_initialized=%u selector_origin=%#x slots=%u last_index=%u "
        "selector_flag_known=%u selector_flag=%u selector_token_known=%u selector_token=%#x "
        "selector_revision=%llu selector_readbacks=%llu selector_accepted=%llu selector_tail_pending=%u "
        "selector_event_sent=%u selector_resource_completed=%u original_prestate=unknown downstream_token_applied=0\n",
        selector_profile,state.selector.enabled,state.selector.initialized,state.selector.origin,
        CP_SELECTOR_SLOTS,state.selector.last_index,
        state.selector.slot[state.selector.last_index].flag_known,
        (unsigned)state.selector.slot[state.selector.last_index].flag,
        state.selector.slot[state.selector.last_index].token_known,
        state.selector.slot[state.selector.last_index].token,
        (unsigned long long)state.selector.slot[state.selector.last_index].revision,
        (unsigned long long)state.selector.readbacks,(unsigned long long)state.selector.accepted,
        state.selector.tail_pending,state.selector.event_sent,state.selector.resource_completed);
    d->bytes+=scnprintf(d->text+d->bytes,sizeof(d->text)-d->bytes,
        "cec_profile=%s cec_initial_power=%d cec_enabled=%u cec_initialized=%u cec_known=%u cec_suspended=%u "
        "cec_generation=%llu cec_instance_generation=%llu cec_status=%d cec_logical_state=%u "
        "cec_desired_power=%u cec_applied_power=%u cec_control_power=%u cec_initial_writes=%llu "
        "cec_initial_readbacks=%llu cec_apply_count=%llu cec_control_readbacks=%llu cec_get_count=%llu "
        "cec_commits=%llu cec_rollbacks=%llu physical_CEC_verified=0 external_HDMI_connected=0\n",
        cec_profile,cec_initial_power,state.cec.enabled,state.cec.initialized,state.cec.known,state.cec.suspended,
        state.cec.generation,state.cec.instance_generation,state.cec.status,(unsigned)state.cec.logical_state,
        state.cec.desired_power,state.cec.applied_power,state.cec.control.power,state.cec.initial_writes,
        state.cec.initial_readbacks,state.cec.apply_count,state.cec.control_readbacks,state.cec.get_count,
        state.cec.commits,state.cec.rollbacks);
    d->bytes+=scnprintf(d->text+d->bytes,sizeof(d->text)-d->bytes,
        "release_profile=%s release_enabled=%u release_initialized=%u release_requested_known=%u "
        "release_suppressed_known=%u release_deferred_known=%u release_requested=%#x release_suppressed=%#x "
        "release_effective=%#x release_outstanding=%u release_cookie_known=%u release_cookie=%#x "
        "release_hold_known=%u release_other_known=%u release_initial_writes=%llu release_initial_readbacks=%llu "
        "release_accepted=%llu release_enqueued=%llu release_retired=%llu release_inventories=%llu "
        "release_unbound_inventories=%llu "
        "release_no_frame_reads=%llu release_table_bytes=%llu release_arbiter_pending=%u "
        "release_maintenance_pending=%u release_resource_completed=%u physical_CP_verified=0\n",
        release_profile,state.release.enabled,state.release.initialized,state.release.requested_known,
        state.release.suppressed_known,state.release.deferred_known,state.release.requested,
        state.release.suppressed,state.release.effective,state.release.deferred_outstanding,
        state.release.cookie_tag_known,state.release.cookie_tag,state.release.hold_known,state.release.other_known,
        state.release.initial_writes,state.release.initial_readbacks,state.release.accepted,
        state.release.reply_enqueued,state.release.request_retired,state.release.inventory_checks,
        state.release.inventory_unbound,
        state.release.no_frame_reads,state.release.table_bytes_checked,state.release.arbiter_pending,
        state.release.maintenance_pending,state.release.resource_completed);
    d->bytes+=scnprintf(d->text+d->bytes,sizeof(d->text)-d->bytes,
        "release_notify_known=%#x release_notify_writes=%llu release_notify_readbacks=%llu release_notify_queries=%llu "
        "release_reset_known=%#x release_reset_values=%u/%u/%u/%u/%u/%u "
        "release_reset_initial_writes=%llu release_reset_initial_readbacks=%llu release_reset_ap_priority=%u "
        "release_reset_issued=%u release_reset_tail_pending=%u release_reset_cookie=%#x "
        "release_reset_accepted=%llu release_reset_replies=%llu release_reset_retired=%llu virtual_inventory=1 Sony_inventory=0\n",
        state.release.notification_slots_known,state.release.notification_slot_writes,
        state.release.notification_slot_readbacks,state.release.notification_checks,
        state.release.reset_controls_known,state.release.reset_controls[0],state.release.reset_controls[1],
        state.release.reset_controls[2],state.release.reset_controls[3],state.release.reset_controls[4],
        state.release.reset_controls[5],state.release.reset_initial_writes,state.release.reset_initial_readbacks,
        state.release.reset_ap_priority,state.release.reset_issued,state.release.reset_tail_pending,
        state.release.reset_last_cookie,state.release.reset_accepted,state.release.reset_replies,state.release.reset_retired);
    if (state.mp) {
        struct cp_mp_state *mp=state.mp;
        struct cp_mp_record *mr=&mp->last,*mf=&mp->first_failure;
        struct cp_record *e=&mr->external;
        d->bytes+=scnprintf(d->text+d->bytes,sizeof(d->text)-d->bytes,
            "mp_profile=%s mp_boot_byte=%d mp_enabled=%u mp_bound=%u mp_pending=%u mp_quarantined=%u "
            "mp_instance=%llu mp_generation=%llu mp_actor=%#llx mp_registry_revision=%llu mp_fullsync_flag=%u "
            "mp_control_state=%u mp_control_revision=%llu mp_control_consumed=%llu mp_control_pending=%u "
            "mp_requests=%llu mp_replies=%llu mp_request_frees=%llu mp_internal_frees=%llu mp_reply_frees=%llu "
            "mp_last_seq=%llu mp_last_error=%d mp_last_request=%px mp_last_reply=%px mp_last_internal=%px "
            "mp_last_published=%u mp_last_request_owner=%u mp_last_reply_owner=%u mp_last_internal_owner=%u "
            "mp_last_reply_alloc=%d mp_last_internal_alloc=%d mp_last_send=%d mp_last_request_free=%d "
            "mp_last_internal_free=%d mp_last_reply_free=%d mp_last_preflight=%d mp_last_control=%d "
            "mp_last_control_readback=%d mp_last_model_mask=%#x mp_last_registry_revision=%llu "
            "mp_last_flag_before=%u mp_last_flag_after=%u mp_last_state_before=%u mp_last_state_after=%u "
            "mp_last_control_revision_before=%llu mp_last_control_revision_after=%llu "
            "mp_last_internal_source=%#x mp_last_internal_size=%d mp_last_internal_enqueued=%u mp_last_direct_consumer=%u "
            "mp_last_allocation_uncertain=%u mp_last_rollback=%d mp_first_failure_seq=%llu mp_failure_error=%d "
            "mp_failure_request=%px mp_failure_reply=%px mp_failure_internal=%px mp_failure_published=%u "
            "mp_failure_request_owner=%u mp_failure_reply_owner=%u mp_failure_internal_owner=%u "
            "mp_reentry_fault=%d mp_context_retained_request=%px mp_sparse_unregistered_mask=0x633c "
            "mp_native_OSAL_verified=0 mp_original_AP_consumed=0 mp_AP_Normal_timers_consumed=0 "
            "mp_CP_Normal2=0 mp_final_screen_consumed=0 mp_capture_ready=0\n",
            mp_profile,mp_boot_byte,mp->enabled,mp->bound,mp->pending,mp->quarantined,
            mp->identity.instance,mp->identity.generation,mp->identity.actor,mp->registry.revision,mp->registry.fullsync_flag,
            mp->control.current_state,mp->control.revision,mp->control.consumed,mp->control.pending_actions,
            mp->requests,mp->replies,mp->request_frees,mp->internal_frees,mp->reply_frees,
            e->sequence,e->error,(void *)(unsigned long)e->request_pointer,(void *)(unsigned long)e->reply_pointer,
            (void *)(unsigned long)mr->internal_pointer,e->published,e->request_owner,e->reply_owner,mr->internal_owner,
            e->allocate_rc,mr->internal_allocate_rc,e->send_rc,e->request_free_rc,mr->internal_free_rc,e->reply_free_rc,
            mr->preflight_rc,mr->control_rc,mr->control_readback_rc,mr->model_mask,mr->registry_revision,
            mr->flag_before,mr->flag_after,mr->state_before,mr->state_after,mr->control_revision_before,mr->control_revision_after,
            mr->internal_source,mr->internal_size,mr->internal_enqueued,mr->direct_consumer,mr->allocation_uncertain,e->rollback_rc,
            mf->external.sequence,mf->external.error,(void *)(unsigned long)mf->external.request_pointer,
            (void *)(unsigned long)mf->external.reply_pointer,(void *)(unsigned long)mf->internal_pointer,mf->external.published,
            mf->external.request_owner,mf->external.reply_owner,mf->internal_owner,atomic_read(&mp_reentry_fault),
            (void *)(unsigned long)first_mp_native_refusal.request_pointer);
        d->bytes+=scnprintf(d->text+d->bytes,sizeof(d->text)-d->bytes,
            "mp_staged_bytes=%u mp_staged_raw=%*phN mp_staged_is_AP_consumption=0 "
            "mp_failure_qid=%#x mp_failure_source=%#x mp_failure_bytes=%d mp_failure_raw=%*phN "
            "mp_failure_internal_alloc=%d mp_failure_reply_alloc=%d mp_failure_send=%d "
            "mp_failure_request_free=%d mp_failure_internal_free=%d mp_failure_reply_free=%d "
            "mp_failure_preflight=%d mp_failure_control=%d mp_failure_control_readback=%d "
            "mp_failure_internal_source=%#x mp_failure_internal_size=%d mp_failure_internal_enqueued=%u "
            "mp_failure_direct_consumer=%u mp_failure_allocation_uncertain=%u mp_failure_rollback=%d "
            "mp_failure_flag_before=%u mp_failure_flag_after=%u mp_failure_state_before=%u mp_failure_state_after=%u\n",
            mr->external.reply_bytes,mr->external.reply_bytes==CP_MP_BYTES ? CP_MP_BYTES : 0,mp->snapshot,
            mf->external.qid,mf->external.source,mf->external.size,mf->external.raw_bytes,mf->external.raw,
            mf->internal_allocate_rc,mf->external.allocate_rc,mf->external.send_rc,mf->external.request_free_rc,
            mf->internal_free_rc,mf->external.reply_free_rc,mf->preflight_rc,mf->control_rc,mf->control_readback_rc,
            mf->internal_source,mf->internal_size,mf->internal_enqueued,mf->direct_consumer,mf->allocation_uncertain,
            mf->external.rollback_rc,mf->flag_before,mf->flag_after,mf->state_before,mf->state_after);
        d->bytes+=scnprintf(d->text+d->bytes,sizeof(d->text)-d->bytes,
            "mp_queue_qid=%#x mp_last_queue_rc=%d mp_last_queue_native_rc=%d mp_last_queue_valid=%u "
            "mp_last_queue_raw=%*phN mp_last_queue_words=%u/%u/%u/%u "
            "mp_failure_queue_rc=%d mp_failure_queue_native_rc=%d mp_failure_queue_valid=%u "
            "mp_failure_queue_raw=%*phN mp_failure_queue_words=%u/%u/%u/%u "
            "mp_queue_shape_only=1 mp_queue_owner_pin_verified=0\n",
            MPS_DESTINATION,e->queue_rc,mr->queue_native_rc,e->sequence && mr->queue_native_rc==0,
            16,&e->queue,e->queue.queued,e->queue.async_callbacks,e->queue.broadcast,e->queue.sync_callback,
            mf->external.queue_rc,mf->queue_native_rc,mf->external.sequence && mf->queue_native_rc==0,
            16,&mf->external.queue,mf->external.queue.queued,mf->external.queue.async_callbacks,
            mf->external.queue.broadcast,mf->external.queue.sync_callback);
        d->bytes+=scnprintf(d->text+d->bytes,sizeof(d->text)-d->bytes,
            "mp_update_received=%llu mp_update_committed=%llu mp_update_copied_records=%llu mp_update_consumer_returns=%llu mp_update_last_records=%u mp_update_active=%u mp_update_metadata_rc=%d mp_update_readback_rc=%d mp_update_virtual_internal_receiver=1 mp_update_CP_Normal2=0\n",
            (unsigned long long)state.mp->update.received,(unsigned long long)state.mp->update.committed,
            (unsigned long long)state.mp->update.copied_records,(unsigned long long)state.mp->update.consumer_returns,
            state.mp->update.records_consumed,state.mp->update.active,state.mp->update.metadata_rc,state.mp->update.readback_rc);
    } else d->bytes+=scnprintf(d->text+d->bytes,sizeof(d->text)-d->bytes,"mp_profile=%s mp_boot_byte=%d mp_enabled=0\n",mp_profile,mp_boot_byte);
#undef OBJECT_DIAGNOSTIC
    mutex_unlock(&state_lock);
    file->private_data=d;
    return 0;
}
static ssize_t diagnostic_read(struct file *file,char __user *out,size_t bytes,loff_t *offset)
{
    struct diagnostic *d=file->private_data;
    return simple_read_from_buffer(out,bytes,offset,d->text,d->bytes);
}
static int diagnostic_close(struct inode *inode,struct file *file)
{ kfree(file->private_data); return 0; }
static const struct file_operations diagnostic_ops={
    .owner=THIS_MODULE,.open=diagnostic_open,.read=diagnostic_read,.release=diagnostic_close,.llseek=no_llseek
};
static struct miscdevice diagnostic_device={
    .minor=MISC_DYNAMIC_MINOR,.name="a7m5-cp-capid-state",.fops=&diagnostic_ops,.mode=0400
};

static int hash_asset(const struct cp_asset *asset,unsigned char *buffer)
{
    struct file *file;
    struct sha256_state hash;
    unsigned char digest[SHA256_DIGEST_SIZE],extra;
    loff_t position=0; ssize_t bytes; int rc=0;
    file=filp_open(asset->guest_path,O_RDONLY|O_NOFOLLOW,0);
    if (IS_ERR(file)) return PTR_ERR(file);
    if (!S_ISREG(file_inode(file)->i_mode) || i_size_read(file_inode(file))!=asset->bytes) { rc=-EINVAL; goto close; }
    sha256_init(&hash);
    while (position<asset->bytes) {
        size_t count=asset->bytes-position<4096 ? (size_t)(asset->bytes-position) : 4096;
        bytes=kernel_read(file,buffer,count,&position);
        if (bytes<=0 || bytes>count) { rc=bytes<0 ? (int)bytes : -EIO; goto close; }
        sha256_update(&hash,buffer,(unsigned)bytes);
    }
    bytes=kernel_read(file,&extra,1,&position);
    if (bytes) { rc=bytes<0 ? (int)bytes : -EFBIG; goto close; }
    sha256_final(&hash,digest);
    if (memcmp(digest,asset->digest,sizeof(digest))) rc=-EINVAL;
close:
    filp_close(file,NULL);
    return rc;
}
static int runtime_assets(void)
{
    unsigned char *buffer; unsigned i; int rc;
    struct file *file; loff_t at=0; ssize_t size;
    file=filp_open("/proc/sys/kernel/osrelease",O_RDONLY|O_NOFOLLOW,0);
    if (IS_ERR(file)) return PTR_ERR(file);
    if (file_inode(file)->i_sb->s_magic!=PROC_SUPER_MAGIC) { filp_close(file,NULL); return -ENODEV; }
    buffer=kmalloc(4096,GFP_KERNEL);
    if (!buffer) { filp_close(file,NULL); return -ENOMEM; }
    size=kernel_read(file,buffer,4096,&at); filp_close(file,NULL);
    if (size!=sizeof(UTS_RELEASE) || memcmp(buffer,UTS_RELEASE,strlen(UTS_RELEASE)) ||
        buffer[strlen(UTS_RELEASE)]!='\n') { rc=-EINVAL; goto done; }
    for (i=0;i<ARRAY_SIZE(cp_assets);i++) {
        rc=hash_asset(&cp_assets[i],buffer);
        if (rc) { pr_err("M5_CP_CAPID_ASSET path=%s rc=%d\n",cp_assets[i].guest_path,rc); goto done; }
        asset_files_hashed++;
    }
    rc=0;
done:
    kfree(buffer); return rc;
}
static int __init capid_init(void)
{
    const void *model; int bytes,rc,release_rc;
    struct cp_resource resource;
    BUILD_BUG_ON(BITS_PER_LONG!=64);
    BUILD_BUG_ON(sizeof(struct cp_public_ops)!=16);
    BUILD_BUG_ON(sizeof(struct cp_queue)!=16);
    BUILD_BUG_ON(sizeof(struct s2_cap_lease)!=32);
    if (!cp_parameters_valid(ui_memory_only,model_tag,table_offset) || !cp_hdmi_profile_valid(hdmi_profile) ||
        !cp_dmm_profile_valid(dmm_audio_profile) || !cp_display_profile_valid(display_profile) ||
        !cp_mp_parameters_valid(mp_profile,mp_boot_byte) || !imaging_profile ||
        (strcmp(imaging_profile,CP_IMAGING_DISABLED) && strcmp(imaging_profile,CP_IMAGING_PROFILE)) ||
        !cp_cec_parameters_valid(cec_profile,cec_initial_power) ||
        !cp_release_parameters_valid(release_profile) ||
        !cp_selector_parameters_valid(selector_profile) ||
        !cp_cold_parameters_valid(cold_profile,cold_boot_words,cold_boot_count)) return -EINVAL;
    if (!strcmp(cold_profile,CP_COLD_PROFILE) && strcmp(hdmi_profile,CP_HDMI_PROFILE)) return -EINVAL;
    if (!strcmp(release_profile,CP_RELEASE_PROFILE) &&
        (strcmp(mp_profile,MPS_SPARSE_PROFILE) || strcmp(display_profile,CP_DISPLAY_PROFILE))) return -EINVAL;
    if (strcmp(imaging_profile,CP_IMAGING_DISABLED) && strcmp(display_profile,CP_DISPLAY_PROFILE)) return -EINVAL;
    if (strcmp(cec_profile,CP_CEC_DISABLED) && strcmp(display_profile,CP_DISPLAY_PROFILE)) return -EINVAL;
    if (!of_root) return -ENODEV;
    model=of_get_property(of_root,"model",&bytes);
    if (!model || bytes!=sizeof(CP_DT_MODEL) || memcmp(model,CP_DT_MODEL,sizeof(CP_DT_MODEL))) return -ENODEV;
    rc=runtime_assets(); if (rc) return rc;
    if (strcmp(mp_profile,CP_MP_DISABLED)) {
        unsigned char *buffer=kmalloc(4096,GFP_KERNEL);
        if (!buffer) return -ENOMEM;
        rc=hash_asset(&cp_mp_asset,buffer); kfree(buffer);
        if (rc) return rc;
        asset_files_hashed++;
    }
    {
        unsigned char *buffer=kmalloc(4096,GFP_KERNEL);
        if (!buffer) return -ENOMEM;
        rc=hash_asset(&cp_audio_module,buffer);
        if (!rc) rc=hash_asset(&cp_display_module,buffer);
        kfree(buffer); if (rc) return rc;
    }
    rc=a7m5_stream2_cap_claim(table_offset,&lease); if (rc) return rc;
    resource=(struct cp_resource){lease.generation,lease.logical,lease.physical,lease.bytes};
    rc=cp_initialize(&state,&resource,table_offset,&ops,NULL); if (rc) goto release_lease;
    rc=cp_hdmi_create(&state,hdmi_profile); if (rc) goto release_lease;
    rc=cp_dmm_bind(&state,dmm_audio_profile,&ops,NULL); if (rc) goto release_lease;
    rc=cp_display_bind(&state,display_profile); if (rc) goto release_lease;
    if (strcmp(mp_profile,CP_MP_DISABLED)) {
        struct cp_mp_state *mp=kzalloc(sizeof(*mp),GFP_KERNEL);
        if (!mp) { rc=-ENOMEM; goto release_lease; }
        rc=cp_mp_create(&state,mp,mp_profile,mp_boot_byte,&ops,NULL);
        if (rc) { kfree(mp); goto release_lease; }
    }
    rc=cp_imaging_bind(&state,imaging_profile); if (rc) goto release_lease;
    rc=cp_cec_create(&state,cec_profile,cec_initial_power); if (rc) goto release_lease;
    rc=cp_release_create(&state,release_profile); if (rc) goto release_lease;
    rc=cp_selector_create(&state,selector_profile); if (rc) goto release_lease;
    rc=cp_cold_create(&state,cold_profile,cold_boot_words,cold_boot_count); if (rc) goto release_lease;
    rc=misc_register(&diagnostic_device); if (rc) goto release_lease;
    __module_get(THIS_MODULE);
    rc=osal_reg_public(&public_ops);
    if (rc) {
        module_put(THIS_MODULE); misc_deregister(&diagnostic_device);
        goto release_lease;
    }
    registered=true;
    pr_info("M5_CP_CAPID_REGISTERED model=%s offset=%#llx generation=%llu files_hashed=%u "
            "permanent_self_pin=1 queue_pin=0 physical_verified=0 dmm_audio_profile=%s audio_instance=%llu display_profile=%s\n",
            CP_MODEL,table_offset,(unsigned long long)lease.generation,asset_files_hashed,
            dmm_audio_profile,state.audio.identity.instance,display_profile);
    return 0;
release_lease:
    kfree(state.mp); state.mp=NULL;
    release_rc=a7m5_stream2_cap_release(&lease);
    pr_err("M5_CP_CAPID_INIT_FAIL rc=%d unpublished_release_rc=%d generation=%llu\n",
           rc,release_rc,(unsigned long long)lease.generation);
    return release_rc ? release_rc : rc;
}
/* No exit/unregister entry: the original public API has no drain or module-owner lease. */
module_init(capid_init);
MODULE_LICENSE("GPL");
MODULE_VERSION("21");
MODULE_DESCRIPTION("Explicit isolated native OSAL capid empty-ring virtual hardware; no capture or teardown");
