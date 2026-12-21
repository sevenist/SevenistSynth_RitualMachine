#include "core/history.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void history_init(history_t *h) { memset(h, 0, sizeof *h); }

const hist_ver_t *history_find(const history_t *h, const char *name) {
    if (!name || !name[0]) return NULL;
    for (int i = 0; i < h->n; i++) if (!strcmp(h->v[i].name, name)) return &h->v[i];
    return NULL;
}

void history_root(const history_t *h, const char *name, char *out) {
    char cur[HISTORY_NAME];
    snprintf(cur, sizeof cur, "%s", name ? name : "");
    for (int guard = 0; guard < HISTORY_MAX; guard++) {                       // (a loop in a damaged file cannot hang it)
        const hist_ver_t *v = history_find(h, cur);
        if (!v || !v->parent[0]) break;
        snprintf(cur, sizeof cur, "%s", v->parent);
    }
    snprintf(out, HISTORY_NAME, "%s", cur);
}

void history_stem(const char *name, char *out) {
    size_t len = strlen(name);
    const char *t = strrchr(name, '~');
    if (t && t[1] && t[1 + strspn(t + 1, "0123456789")] == 0) len = (size_t)(t - name);     // "<stem>~<n>"
    if (len > HISTORY_STEM - 1) len = HISTORY_STEM - 1;
    memcpy(out, name, len);
    out[len] = 0;
}

// The number after "~" of a version name of `root`, 0 when it is not one.
static int version_number(const char *name, const char *stem) {
    const size_t sl = strlen(stem);
    if (strncmp(name, stem, sl) || name[sl] != '~') return 0;
    return atoi(name + sl + 1);
}

void history_new_name(const history_t *h, const char *root, char *out) {
    char stem[HISTORY_STEM];
    history_stem(root, stem);
    int top = 0;
    for (int i = 0; i < h->n; i++) { const int k = version_number(h->v[i].name, stem); if (k > top) top = k; }
    snprintf(out, HISTORY_NAME, "%s~%d", stem, top + 1);
}

bool history_add(history_t *h, const char *name, const char *parent, const char *what) {
    if (h->n >= HISTORY_MAX || history_find(h, name)) return false;
    char stem[HISTORY_STEM];
    history_stem(name, stem);
    if (!h->stem[0]) memcpy(h->stem, stem, sizeof h->stem);
    else if (strcmp(h->stem, stem)) return false;
    hist_ver_t *v = &h->v[h->n++];
    snprintf(v->name, sizeof v->name, "%s", name);
    snprintf(v->parent, sizeof v->parent, "%s", parent ? parent : "");
    snprintf(v->what, sizeof v->what, "%s", what ? what : "");
    v->seq = ++h->seq;
    return true;
}

bool history_remove(history_t *h, const char *name) {
    int at = 0;
    while (at < h->n && strcmp(h->v[at].name, name)) at++;
    if (at == h->n) return false;
    const hist_ver_t gone = h->v[at];
    for (int i = 0; i < h->n; i++) {
        if (strcmp(h->v[i].parent, gone.name)) continue;
        memcpy(h->v[i].parent, gone.parent, sizeof h->v[i].parent);
        memcpy(h->v[i].ptrim, gone.ptrim, sizeof h->v[i].ptrim);             // (the pad's trim on that parent)
    }
    memmove(&h->v[at], &h->v[at + 1], (size_t)(h->n - at - 1) * sizeof h->v[0]);
    h->n--;
    return true;
}

void history_set_trim(history_t *h, const char *name, const uint32_t ptrim[3], const uint32_t ctrim[3]) {
    for (int i = 0; i < h->n; i++)
        if (!strcmp(h->v[i].name, name)) { memcpy(h->v[i].ptrim, ptrim, sizeof h->v[i].ptrim); memcpy(h->v[i].ctrim, ctrim, sizeof h->v[i].ctrim); }
}

bool history_trim_for(const history_t *h, const char *from, const char *to, uint32_t out[3]) {
    out[0] = out[1] = out[2] = 0;
    char cur[HISTORY_NAME];
    snprintf(cur, sizeof cur, "%s", from ? from : "");
    for (int guard = 0; guard < HISTORY_MAX; guard++) {                       // up from `from`: the step that left `to`
        const hist_ver_t *v = history_find(h, cur);
        if (!v) break;
        if (!strcmp(v->parent, to)) { memcpy(out, v->ptrim, 3 * sizeof(uint32_t)); return true; }
        snprintf(cur, sizeof cur, "%s", v->parent);
    }
    const hist_ver_t *t = history_find(h, to);
    if (!t) return false;
    memcpy(out, t->ctrim, 3 * sizeof(uint32_t));
    return true;
}

void history_parent(const history_t *h, const char *name, char *out) {
    const hist_ver_t *v = history_find(h, name);
    snprintf(out, HISTORY_NAME, "%s", v ? v->parent : "");
}

void history_newest_child(const history_t *h, const char *name, char *out) {
    const hist_ver_t *best = NULL;
    for (int i = 0; i < h->n; i++)
        if (!strcmp(h->v[i].parent, name) && (!best || h->v[i].seq > best->seq)) best = &h->v[i];
    snprintf(out, HISTORY_NAME, "%s", best ? best->name : "");
}

int history_versions(const history_t *h, const char *root, const char **out, int max) {
    int n = 0;
    if (n < max) out[n++] = root;
    int idx[HISTORY_MAX], k = 0;
    for (int i = 0; i < h->n; i++) {
        char r[HISTORY_NAME];
        history_root(h, h->v[i].name, r);
        if (!strcmp(r, root)) idx[k++] = i;
    }
    for (int a = 1; a < k; a++)                                               // by creation order
        for (int b = a; b > 0 && h->v[idx[b]].seq < h->v[idx[b - 1]].seq; b--) { const int t = idx[b]; idx[b] = idx[b - 1]; idx[b - 1] = t; }
    for (int i = 0; i < k && n < max; i++) out[n++] = h->v[idx[i]].name;
    return n;
}

/* ---------------- <stem>.hist ---------------- */

// A name as the file holds it: "~<n>" for a version of the history's stem, "-" for no parent.
static const char *short_name(const history_t *h, const char *name) {
    const size_t sl = strlen(h->stem);
    if (!name[0]) return "-";
    if (sl && version_number(name, h->stem) > 0) return name + sl;
    return name;
}

static void full_name(const history_t *h, const char *s, char *out) {
    if (s[0] == '~') snprintf(out, HISTORY_NAME, "%s%.5s", h->stem, s);             // ("~" and 4 digits)
    else snprintf(out, HISTORY_NAME, "%s", strcmp(s, "-") ? s : "");
}

int history_to_text(const history_t *h, char *buf, int cap) {
    int n = snprintf(buf, (size_t)cap, "# SevenCore sample history: v <seq> |<name>|<parent or ->| <trim on the parent: 3> <trim on it: 3> <what>\nhistory %lu %s\n",
                     (unsigned long)h->seq, h->stem);
    for (int i = 0; i < h->n && n < cap; i++) {
        const hist_ver_t *v = &h->v[i];
        n += snprintf(buf + n, (size_t)(cap - n), "v %lu |%s|%s| %lu %lu %lu %lu %lu %lu %s\n", (unsigned long)v->seq, short_name(h, v->name), short_name(h, v->parent),
                      (unsigned long)v->ptrim[0], (unsigned long)v->ptrim[1], (unsigned long)v->ptrim[2],
                      (unsigned long)v->ctrim[0], (unsigned long)v->ctrim[1], (unsigned long)v->ctrim[2], v->what);
    }
    return n < cap ? n : cap - 1;
}

// The "history <seq> [<stem>]" line, NULL when the text has none.
static const char *header_of(const char *txt) {
    for (const char *line = txt; line && *line; line = strchr(line, '\n'), line = line ? line + 1 : NULL)
        if (!strncmp(line, "history ", 8)) return line;
    return NULL;
}

bool history_from_text(history_t *h, const char *txt) {
    const char *head = header_of(txt);
    unsigned long top = 0;
    int used = 0;
    if (!head || sscanf(head, "history %lu%n", &top, &used) < 1) return false;   // (not a history: h is left as it was)
    h->n = 0;
    h->seq = (uint32_t)top;
    if (head[used] == ' ') {
        const size_t len = strcspn(head + used + 1, "\r\n");
        if (len && len < sizeof h->stem) { memcpy(h->stem, head + used + 1, len); h->stem[len] = 0; }
    }
    for (const char *line = txt; line && *line; line = strchr(line, '\n'), line = line ? line + 1 : NULL) {
        unsigned long seq = 0, t[6] = {0, 0, 0, 0, 0, 0};
        char name[HISTORY_NAME], parent[HISTORY_NAME];
        used = 0;
        if (sscanf(line, "v %lu |%47[^|]|%47[^|]| %lu %lu %lu %lu %lu %lu %n", &seq, name, parent, &t[0], &t[1], &t[2], &t[3], &t[4], &t[5], &used) < 9 || h->n >= HISTORY_MAX) continue;
        hist_ver_t *v = &h->v[h->n++];
        memset(v, 0, sizeof *v);
        for (int k = 0; k < 3; k++) { v->ptrim[k] = (uint32_t)t[k]; v->ctrim[k] = (uint32_t)t[3 + k]; }
        full_name(h, name, v->name);
        full_name(h, parent, v->parent);
        int len = 0;
        const char *w = used > 0 ? line + used : "";
        while (w[len] && w[len] != '\n' && w[len] != '\r' && len < (int)sizeof v->what - 1) len++;
        memcpy(v->what, w, (size_t)len);
        v->what[len] = 0;
        v->seq = (uint32_t)seq;
        if (v->seq > h->seq) h->seq = v->seq;
    }
    return true;
}

#define g_buf g_storage_buf                      // the shared settings buffer (hal_storage.h)

static void history_path(const char *stem, char *out, int n) { snprintf(out, (size_t)n, STORAGE_DIR_SAMPLES "/%s" HISTORY_EXT, stem); }

void history_open(history_t *h, const char *name) {
    char stem[HISTORY_STEM], path[sizeof STORAGE_DIR_SAMPLES + HISTORY_STEM + sizeof HISTORY_EXT];
    history_stem(name, stem);
    if (h->open && !strcmp(h->stem, stem)) return;
    history_init(h);
    memcpy(h->stem, stem, sizeof h->stem);
    h->open = true;
    if (!stem[0]) return;
    history_path(stem, path, sizeof path);
    if (storage_read(path, g_buf, STORAGE_FILE_MAX) >= 0) {
        history_from_text(h, g_buf);
        memcpy(h->stem, stem, sizeof h->stem);                                // (a file renamed on a computer: it is this sample's now)
        return;
    }
    if (storage_read(HISTORY_OLD_FILE, g_buf, STORAGE_FILE_MAX) < 0 || !history_from_text(h, g_buf)) return;
    memcpy(h->stem, stem, sizeof h->stem);
    int kept = 0;                                                             // every sample's versions were in there: this stem's
    for (int i = 0; i < h->n; i++) {
        char of[HISTORY_STEM];
        history_stem(h->v[i].name, of);
        if (!strcmp(of, stem)) h->v[kept++] = h->v[i];
    }
    h->n = kept;
}

void history_close(history_t *h) { h->open = false; }

bool history_room(const history_t *h) {
    const int longest_line = 160;
    return h->n < HISTORY_MAX && history_to_text(h, g_buf, STORAGE_FILE_MAX) < STORAGE_FILE_MAX - 1 - longest_line;
}

bool history_save(const history_t *h) {
    char path[sizeof STORAGE_DIR_SAMPLES + HISTORY_STEM + sizeof HISTORY_EXT];
    if (!h->stem[0]) return false;
    const int n = history_to_text(h, g_buf, STORAGE_FILE_MAX);
    if (n >= STORAGE_FILE_MAX - 1) return false;                             // (cut: the file on the card stays as it was)
    history_path(h->stem, path, sizeof path);
    return storage_write(path, g_buf, n);
}
