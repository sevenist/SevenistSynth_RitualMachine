// The CLAP format: CPLUG's wrapper, and what it lacks (wrap.h): the parameters turned in the editor reach the DAW, those the DAW sends while
// it does not play reach the plugin, the export flag, "no" to a state that is none, no event of another namespace is taken for a CLAP one,
// and the song's first beat is a place. On Linux, the DAW's timer too.
#include "cplug_clap.c"
#include "wrap.h"

static CLAPPlugin *clap_of(CplugHostContext *ctx) { return (CLAPPlugin *)((char *)ctx - offsetof(CLAPPlugin, hostContext)); }

void wrap_mark_dirty(CplugHostContext *ctx) {
    CLAPPlugin *clap = clap_of(ctx);
    if (clap->host_state) clap->host_state->mark_dirty(clap->host);
}

/* The parameter events out: written by the main thread, sent with the next block, or by flush() if the DAW plays none. */

static void send_param(CplugHostContext *ctx, const CplugEvent *event) {
    CLAPPlugin *clap = clap_of(ctx);
    WrapOut *out = shell_out(clap->userPlugin);
    const int at = cplug_atomic_load_i32(&out->written);
    if (at - cplug_atomic_load_i32(&out->read) >= WRAP_OUT) return;                     // (a DAW that takes none)
    out->event[at % WRAP_OUT] = *event;
    cplug_atomic_exchange_i32(&out->written, at + 1);
    if (clap->host_params) clap->host_params->request_flush(clap->host);
}

static void push_out(CLAPPlugin *clap, const clap_output_events_t *to) {
    WrapOut *out = shell_out(clap->userPlugin);
    clap_process_t block = {0};
    block.out_events = to;
    ClapProcessContextTranslator t = {0};
    t.process = &block;
    int at = cplug_atomic_load_i32(&out->read);
    for (const int end = cplug_atomic_load_i32(&out->written); at != end; at++) ClapProcessContext_enqueueEvent(&t.cplugContext, &out->event[at % WRAP_OUT], 0);
    cplug_atomic_exchange_i32(&out->read, at);
}

// A block's events, those of another namespace as one CPLUG does not know: it looks at their type only, a number each namespace has its own of.
typedef struct OwnEvents {
    const clap_input_events_t *in;
    clap_event_header_t        other;
} OwnEvents;
static uint32_t own_size(const clap_input_events_t *list) { return ((OwnEvents *)list->ctx)->in->size(((OwnEvents *)list->ctx)->in); }
static const clap_event_header_t *own_get(const clap_input_events_t *list, uint32_t i) {
    OwnEvents *own = (OwnEvents *)list->ctx;
    const clap_event_header_t *e = own->in->get(own->in, i);
    if (e->space_id == CLAP_CORE_EVENT_SPACE_ID) return e;
    own->other = (clap_event_header_t){.size = sizeof own->other, .time = e->time, .space_id = e->space_id, .type = UINT16_MAX};
    return &own->other;
}

static clap_process_status process(const clap_plugin_t *plugin, const clap_process_t *block) {
    push_out((CLAPPlugin *)plugin->plugin_data, block->out_events);
    OwnEvents own = {.in = block->in_events};
    const clap_input_events_t in = {.ctx = &own, .size = own_size, .get = own_get};
    clap_process_t b = *block;
    b.in_events = &in;
    clap_event_transport_t song;
    if (b.transport) {                          // CPLUG takes the place 0 for none, and one that is not valid for a place
        song = *b.transport;
        if (!(song.flags & CLAP_TRANSPORT_HAS_BEATS_TIMELINE)) song.song_pos_beats = 0;
        else if (!song.song_pos_beats) song.song_pos_beats = 1;         // (the smallest there is: 2^-31 beat)
        b.transport = &song;
    }
    return CLAPPlugin_process(plugin, &b);
}

static void flush(const clap_plugin_t *plugin, const clap_input_events_t *in, const clap_output_events_t *out) {
    CLAPPlugin *clap = (CLAPPlugin *)plugin->plugin_data;
    const uint32_t n = in->size(in);
    for (uint32_t i = 0; i < n; i++) {
        const clap_event_header_t *e = in->get(in, i);
        if (e->space_id != CLAP_CORE_EVENT_SPACE_ID || e->type != CLAP_EVENT_PARAM_VALUE) continue;
        shell_param(clap->userPlugin, ((const clap_event_param_value_t *)e)->param_id, ((const clap_event_param_value_t *)e)->value);
    }
    push_out(clap, out);
}

static const clap_plugin_params_t s_params = {
    .count = CLAPExtParams_count,
    .get_info = CLAPExtParams_get_info,
    .get_value = CLAPExtParams_get_value,
    .value_to_text = CLAPExtParams_value_to_text,
    .text_to_value = CLAPExtParams_text_to_value,
    .flush = flush,
};

static bool load(const clap_plugin_t *plugin, const clap_istream_t *stream) {
    return shell_load(((CLAPPlugin *)plugin->plugin_data)->userPlugin, stream, (cplug_readProc)stream->read);
}
static const clap_plugin_state_t s_state = {.save = CLAPExtState_save, .load = load};

static bool has_hard_realtime_requirement(const clap_plugin_t *plugin) { (void)plugin; return false; }
static bool render_set(const clap_plugin_t *plugin, clap_plugin_render_mode mode) {
    shell_offline(((CLAPPlugin *)plugin->plugin_data)->userPlugin, mode == CLAP_RENDER_OFFLINE);
    return true;
}
static const clap_plugin_render_t s_render = {.has_hard_realtime_requirement = has_hard_realtime_requirement, .set = render_set};

#ifndef _WIN32
// The editor's timer: one per instance, as the editor.
static void on_timer(const clap_plugin_t *plugin, clap_id id) {
    void *shell = ((CLAPPlugin *)plugin->plugin_data)->userPlugin;
    if (shell_out(shell)->timed && id == shell_out(shell)->timer_id) shell_tick(shell);
}
static const clap_plugin_timer_support_t s_timer = {.on_timer = on_timer};

bool wrap_timer(CplugHostContext *ctx, unsigned ms) {
    CLAPPlugin *clap = clap_of(ctx);
    WrapOut *own = shell_out(clap->userPlugin);
    const clap_host_timer_support_t *host = (const clap_host_timer_support_t *)clap->host->get_extension(clap->host, CLAP_EXT_TIMER_SUPPORT);
    if (!host) return false;
    if (own->timed) host->unregister_timer(clap->host, own->timer_id);
    own->timed = ms && host->register_timer(clap->host, ms, &own->timer_id);
    return own->timed || !ms;
}
#endif

static const void *get_extension(const clap_plugin_t *plugin, const char *id) {
    if (!strcmp(id, CLAP_EXT_PARAMS)) return &s_params;
    if (!strcmp(id, CLAP_EXT_STATE)) return &s_state;
    if (!strcmp(id, CLAP_EXT_RENDER)) return &s_render;
#ifndef _WIN32
    if (!strcmp(id, CLAP_EXT_TIMER_SUPPORT)) return &s_timer;
#endif
    return CLAPPlugin_get_extension(plugin, id);
}

void wrap_init(CplugHostContext *ctx) {
    CLAPPlugin *clap = clap_of(ctx);
    clap->clapPlugin.process = process;
    clap->clapPlugin.get_extension = get_extension;
    ctx->sendParamEvent = send_param;
}
