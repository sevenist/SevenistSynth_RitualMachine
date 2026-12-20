// The quick pages' lists and their text (core/pages.h). The sound's targets are written as the macros' are (core/curves.c).
#include "core/pages.h"
#include "core/curves.h"
#include "core/synth_ui.h"
#include <stdio.h>
#include <string.h>

bool qpage_add(qpages_t *q, int page, ctl_target_t t) {
    if (page < 0 || page >= QPAGES || q->n[page] >= QPAGE_ITEMS) return false;
    for (int i = 0; i < q->n[page]; i++) if (ctl_target_same(&q->item[page][i], &t)) return false;
    q->item[page][q->n[page]++] = t;
    return true;
}

void qpage_remove(qpages_t *q, int page, int i) {
    if (page < 0 || page >= QPAGES || i < 0 || i >= q->n[page]) return;
    for (int k = i; k + 1 < q->n[page]; k++) q->item[page][k] = q->item[page][k + 1];
    q->item[page][--q->n[page]] = (ctl_target_t){0, 0, 0};
}

int qpage_move(qpages_t *q, int page, int i, int dir) {
    const int to = i + dir;
    if (page < 0 || page >= QPAGES || i < 0 || i >= q->n[page] || to < 0 || to >= q->n[page]) return i;
    const ctl_target_t t = q->item[page][i];
    q->item[page][i] = q->item[page][to];
    q->item[page][to] = t;
    return to;
}

int qpages_to_text(const qpages_t *q, char *buf, int cap, int n) {
    for (int p = 0; p < QPAGES; p++)
        for (int i = 0; i < q->n[p] && i < QPAGE_ITEMS && n < cap; i++) {
            const ctl_target_t *t = &q->item[p][i];
            char s[48];
            if (t->kind == QP_KIND_PAD) snprintf(s, sizeof s, "pad %d %d", t->id, t->prm);
            else if (t->kind == QP_KIND_PSEQ) snprintf(s, sizeof s, "pseq %d", t->prm);
            else if (t->kind == QP_KIND_PFX) snprintf(s, sizeof s, "pfx %d %d", t->id, t->prm);
            else if (t->kind == MACRO_MACRO) snprintf(s, sizeof s, "macro %d", t->prm);
            else if (!target_to_line(t, s, sizeof s)) continue;
            n += snprintf(buf + n, (size_t)(cap - n), "page %d %s\n", p + 1, s);
        }
    return n;
}

bool qpages_from_line(qpages_t *q, const char *line) {
    int page = 0, at = 0, a = 0, b = 0;
    if (strncmp(line, "page ", 5)) return false;
    if (sscanf(line, "page %d %n", &page, &at) != 1 || !at || page < 1 || page > QPAGES) return true;
    char s[48];
    int k = 0;
    for (const char *c = line + at; *c && *c != '\n' && *c != '\r' && k < (int)sizeof s - 1; c++) s[k++] = *c;
    s[k] = 0;
    ctl_target_t t = {0, 0, 0};
    if (sscanf(s, "pad %d %d", &a, &b) == 2) {
        if (a < 0 || a > 255 || b < 0 || b > 255) return true;
        t = (ctl_target_t){QP_KIND_PAD, (uint8_t)a, (uint16_t)b};
    } else if (sscanf(s, "pseq %d", &a) == 1) {
        if (a < 0 || a > 255) return true;
        t = (ctl_target_t){QP_KIND_PSEQ, 0, (uint16_t)a};
    } else if (sscanf(s, "pfx %d %d", &a, &b) == 2) {
        if (a < 0 || a > 255 || b < 0 || b > 255) return true;
        t = (ctl_target_t){QP_KIND_PFX, (uint8_t)a, (uint16_t)b};
    } else if (sscanf(s, "macro %d", &a) == 1) {
        if (a < 0 || a >= SYNTH_UI_MACROS) return true;
        t = (ctl_target_t){MACRO_MACRO, 0, (uint16_t)a};
    } else if (!target_from_line(s, &t)) return true;
    qpage_add(q, page - 1, t);
    return true;
}
