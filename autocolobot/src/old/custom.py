"""Custom data routines, probably already implemented by numpy/matplotlib."""

import collections


def duration_hist(game_events):  # assumption: sorted by gt_delay
    """Custom implementation of a histogram."""
    N_BUCKETS = 7

    out = collections.OrderedDict()
    if not game_events:
        return out

    shortest = game_events[0].gt_delay
    longest = game_events[-1].gt_delay
    delta = longest - shortest
    bucket_size = (delta / N_BUCKETS) + 1 # slack
    for i in range(N_BUCKETS + 1):
        out[shortest + (bucket_size * i)] = 0
    for g in game_events:
        found = False
        for k in out.keys():
            if g.gt_delay < k:
                out[k] += 1
                found = True
                break
        assert found, g
    assert len(game_events) == sum(out.values()), "%d should be == %d" % (
        len(game_events), sum(out.values()))
    return out
