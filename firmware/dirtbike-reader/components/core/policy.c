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
