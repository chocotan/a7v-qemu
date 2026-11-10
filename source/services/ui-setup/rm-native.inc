/* Virtual empty-slot source, not Sony hardware data. Original clients own all downstream state. */
#define M5_RM_QUEUE 0x80d9016eU
static void *rm_registration;
static u32 rm_notify_qid;
static unsigned rm_requests,rm_configs,rm_notifications,rm_request_frees,rm_replies,rm_rejected;
static void *rm_retained_request,*rm_retained_output;
static u32 rm_u32(const void *p) { u32 n;memcpy(&n,p,4);return n; }
static void rm_put32(void *p,u32 n) { memcpy(p,&n,4); }
static int rm_queue_live(u32 id,int callback)
{
    struct m5_setup_queue q={0};
    if (!id || id==M5_RM_QUEUE || osal_stat_msgq(id,&q) || q.broadcast || q.sync) return 0;
    return callback ? q.async==1 && !q.queued:!q.async;
}
static int rm_send(u32 id,const void *data,unsigned bytes,int notification)
{
    void *body=NULL;
    int rc,freed;
    if (!rm_queue_live(id,notification)) return -ESTALE;
    rc=osal_valloc_msg_wait(id,&body,bytes,1);
    if (rc || !body) return rc ? rc:-ENOMEM;
    memcpy(body,data,bytes);osal_set_msg_src(body,notification ? id:M5_RM_QUEUE);
    if (osal_msg_size(body)!=(int)bytes || memcmp(body,data,bytes)) rc=-EIO;
    else rc=osal_snd_msg(id,body);
    if (rc) {
        freed=osal_free_msg(id,body);
        if (freed) { rm_retained_output=body;state.fatal=1; }
        return rc;
    }
    if (notification) rm_notifications++; else rm_replies++;
    return 0;
}
static void rm_callback(void *body,void *context)
{
    struct m5_setup_actor actor=actor_now();
    unsigned char reply[124],notice[7]={2,0,0,3,0,0,0};
    int size=body ? osal_msg_size(body):0,rc=-EINVAL,free_rc,admitted=0;
    unsigned output=24;
    u32 cmd=0,destination=0,notify=0,status=0x80000002U;
    mutex_lock(&state_lock);
    rm_requests++;
    if (body && size>=24 && size<=124) {
        memcpy(reply,body,24);cmd=rm_u32(body);destination=rm_u32(reply+8);
        if (context==&state && state.setup.media_empty && !state.fatal &&
            reply[4]==1 && !reply[5] && !reply[7] && size==24+reply[6] &&
            !rm_u32(reply+12) && !rm_u32(reply+16) && !rm_u32(reply+20) &&
            !bind_im(&actor) && owner_live() && rm_queue_live(destination,0)) {
            admitted=1;
            if (cmd==9 && size==124) {
                memset(reply+24,0,100);
                /* Original Init107e0/107f4 consumes config+group*32+8; four trailing bytes stay opaque zero. */
                rm_put32(reply+24+8,1);rm_put32(reply+24+32+8,2);
                output=124;status=0;rm_configs++;rc=0;
            } else if (cmd==3 && size==28) {
                notify=rm_u32((unsigned char *)body+24);
                if (!notify || (notify!=destination && rm_queue_live(notify,1))) { status=0;rc=0; }
            } else { status=0x80000003U;rc=-EOPNOTSUPP; }
        }
        reply[6]=(unsigned char)(output-24);reply[7]=0;rm_put32(reply+12,status);
    }
    if (rc) rm_rejected++;
    /* The original service releases the received request before allocating its reply. */
    free_rc=body ? osal_free_msg(M5_RM_QUEUE,body):-EINVAL;
    if (free_rc) { rm_retained_request=body;state.fatal=1; }
    else rm_request_frees++;
    if (!free_rc && admitted && !state.fatal && rm_queue_live(destination,0)) {
        if (!rc && cmd==3 && notify) {
            rc=rm_send(notify,notice,sizeof(notice),1);
            if (rc) { rm_put32(reply+12,0x80000000U);state.fatal=1; }
        }
        if (!state.fatal) {
            rc=rm_send(destination,reply,output,0);
            if (rc) state.fatal=1;
            else if (!status && cmd==3) rm_notify_qid=notify;
        }
    }
    pr_info("M5_UI_RM_EMPTY cmd=%u size=%d reply_qid=%#x notify_qid=%#x status=%#x rc=%d requests=%u configs=%u notifications=%u frees=%u replies=%u rejected=%u fatal=%u generation=%llu virtual=1 not_Sony_data=1 physical_media=0 filesystem_ready=0\n",
            cmd,size,destination,notify,status,rc,rm_requests,rm_configs,rm_notifications,
            rm_request_frees,rm_replies,rm_rejected,state.fatal,generation);
    mutex_unlock(&state_lock);
}
