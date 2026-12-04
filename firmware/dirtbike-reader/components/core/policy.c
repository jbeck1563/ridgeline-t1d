#include "policy.h"

uint32_t backoff_ms(int attempt)
{
    static const uint32_t steps[] = {500, 1000, 2000, 4000, 8000};
    return attempt < 0 ? 500 : attempt < 5 ? steps[attempt] : 10000;
}

static void expire(ratelim_t *r, int64_t now, int64_t window)
{
    int k = 0;
    for (int i = 0; i < r->n; i++)
        if (now - r->t[i] < window)
            r->t[k++] = r->t[i];
    r->n = k;
}

int ratelim_count(ratelim_t *r, int64_t now, int64_t window)
{
    expire(r, now, window);
    return r->n;
}

bool ratelim_take(ratelim_t *r, int64_t now, int max, int64_t window)
{
    expire(r, now, window);
    if (r->n >= max || r->n >= RATELIM_MAX)
        return false;
    r->t[r->n++] = now;
    return true;
}

enum button_ev button_update(button_t *b, bool down, int64_t now, int64_t hold_ms)
{
    if (!down) {
        b->armed = true;
        b->down = b->fired = false;
        return BTN_NONE;
    }
    if (!b->armed)
        return BTN_NONE;
    if (!b->down) {
        b->down = true;
        b->since = now;
        return BTN_PRESS;
    }
    if (!b->fired && now - b->since >= hold_ms) {
        b->fired = true;
        return BTN_HOLD;
    }
    return BTN_NONE;
}

bool auto_off_due(bool link_up, int64_t link_down_since, int64_t now)
{
    return !link_up && now - link_down_since >= AUTO_OFF_MS;
}
