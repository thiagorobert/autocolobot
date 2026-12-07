"""Hypothesis."""

import random


def write_settings(s, full_path):
    """Writes the hypothesis settings file required by a new game."""
    assert len(s) == 17, "write_settings: expected 17 items, got %d; str(s) == %s" % (len(s), str(s))
    with open(full_path, 'w') as f:
        f.write('public class Settings {\n')
        f.write('\tpublic int max_range = %d;\n' % s[1])                      # DEPRECATED
        f.write('\tpublic int max_range_multiplier = %d;\n' % s[2])           # DEPRECATED
        f.write('\tpublic int approach_d = %d;\n' % s[3])
        f.write('\tpublic int combat_d = %d;\n' % s[4])
        f.write('\tpublic int max_attempts = %d;\n' % s[5])
        f.write('\tpublic float recharge_treshold = %.2f;\n' % s[6])
        f.write('\tpublic float critical_recharge_treshold = %.2f;\n' % s[7])
        f.write('\tpublic float heal_treshold = %.2f;\n' % s[8])
        f.write('\tpublic float critical_heal_treshold = %.2f ;\n' % s[9])
        f.write('\tpublic float fire_duration = %.2f;\n' % s[10])
        f.write('\tpublic int fire_interval = %d;\n' % s[11])
        f.write('\tpublic int point_of_no_return_d = %d;\n' % s[12])
        f.write('\tpublic float spray_f = %.2f;\n' % s[13])                   # DEPRECATED
        f.write('\tpublic bool random = %s;\n' % s[14])                       # DEPRECATED

        f.write('\n')

        f.write('\tpublic int tracked_shooter_freq = %d;\n' % s[15])
        f.write('\tpublic int bot_build_slack_s = %d;\n' % s[16])
        f.write('}\n')

        f.write('\n')

        f.write('extern void object::settings() {\n')
        f.write('\tmessage("ML library loaded! Settings: ");\n')
        f.write('\tmessage("" + new Settings());\n')
        f.write('}\n')


def strlist_to_tuple(h_str_list):
    assert len(h_str_list) == 16, "strlist_to_tuple: expected 16 items, got %d; h_str_list == %s" % (len(h_str_list), h_str_list)
    out = (
        ",".join(h_str_list),
        int(h_str_list[0]),
        int(h_str_list[1]),
        int(h_str_list[2]),
        int(h_str_list[3]),
        int(h_str_list[4]),
        float(h_str_list[5]),
        float(h_str_list[6]),
        float(h_str_list[7]),
        float(h_str_list[8]),
        float(h_str_list[9]),
        int(h_str_list[10]),
        int(h_str_list[11]),
        float(h_str_list[12]),
        h_str_list[13],
        int(h_str_list[14]),
        int(h_str_list[15]),
    )
    assert len(out) == 17, "strlist_to_tuple: output must contain 17 items, got %d; out == %s" % (len(out), out)
    return out

def random_hypothesis(gid):
    """Returns a random hypothesis."""
    approach_d = random.randint(20, 40)
    return (
        'r' + gid + '8x',
        random.randint(80, 120),
        2,
        approach_d,
        random.randint(approach_d, approach_d + 10),
        15,
        0.40,
        0.15,
        0.30,
        0.15,
        0.01,
        random.randint(0, 5),
        150,
        random.randint(0, 5) / 10,
        'false',
        10,
        random.randint(0, 25))


def mutate(h_tuple):
    #max_range, max_range_multiplier, approach_d, combat_d, max_attempts, recharge_treshold, critical_recharge_treshold, heal_treshold, critical_heal_treshold, fire_duration, fire_interval, point_of_no_return_d, spray_f, random, tracked_shooter_freq, bot_build_slack_s,win_ratio
    h = (
        max(50, h_tuple[1] + random.randint(-5, 5)),
        random.randint(2, 10),
        max(1, h_tuple[3] + random.randint(-3, 3)),
        max(1, h_tuple[4] + random.randint(-3, 3)),
        random.randint(1, 10),
        max(0, round(h_tuple[6] + random.randint(-5, 5) / 100, 2)),
        max(0, round(h_tuple[7] + random.randint(-3, 3) / 100, 2)),
        max(0, round(h_tuple[8] + random.randint(-5, 5) / 100, 2)),
        max(0, round(h_tuple[9] + random.randint(-3, 3) / 100, 2)),
        max(0, round(h_tuple[10] + random.randint(-1, 1) / 100, 2)),
        random.randint(0, 10),
        max(10, h_tuple[12] + random.randint(-5, 5)),
        0,
        'false',
        random.randint(1, 6),
        max(0, h_tuple[16] + random.randint(-5, 5)),
    )
    out = []
    out.append(str(h))
    out.extend(h)
    return tuple(out)

def current():
    """Returns list of current working hypothesis.

    Parameter order:
      name, max_range(dep), max_range_multiplier(dep),
      approach_d(unused), combat_d, max_attempts,
      recharge_treshold, critical_recharge_treshold,
      heal_treshold, critical_heal_treshold,
      fire_duration, fire_interval,
      point_of_no_return_d, spray_f(dep), random(dep),
      tracked_shooter_freq, bot_build_slack_s
    """
    out = []

    # Strategy: 2 flying queen-hunters (bots 1&2) + 4 tracked ant-defenders (bots 3-6).
    # b.txt always builds bots 1&2 as WingedShooter+flykill_queen regardless of tsf.
    # tracked_shooter_freq=9 means no extra WingedShooters beyond the 2 queen hunters.

    # Ants fire within 40 units (3D for most, 2D horizontal for antt42/43).
    # combat_d=55 keeps ground troops safely outside that range.
    # Flyers use standoff at 55 horizontal + 60 vertical (3D≈81, 2D≈55 — fully safe).

    # v8: 2 WingedShooters (queen hunters via flykill_queen) + 4 TrackedShooters (base defense).
    # combat_d=65: TrackedShooters stay 65 units from ants (safer standoff).
    # max_attempts=20, step=attempt → 60 shots/cycle, 3s of fire.
    # b.txt hardcodes bots 1&2 as flykill_queen, bots 3-6 as TrackedShooter kill().
    out.append(
        ('v8-qhunt',
         100, 10, 4, 65, 20, 0.0, 0.0, 0.5, 0.25, 0.05, 0, 500, 0, 'false',
         0, 0,),
    )

    return out


def previous():
    """V1 through V4 working hypothesis."""
    out = []

    for factor in range(10, 25, 5):
        out.extend((

            ('spaced-kamikazi-ns-f%d' % factor,
             100, 2, 30, 35, 10, 0.25, 0.0, 0.10, 0.0, 0.05, 2, 0, 0, 'false',
             9, 30 + factor,),

            ('spaced-ns-f%d' % factor,
             100, 2, 30, 35, 7, 0.40, 0.15, 0.30, 0.15, 0.05, 2, 150, 0, 'false',
             9, 30 + factor,),

            ('kamikazi-ns-f%d' % factor,
             100, 3, 5 + factor, 10 + factor, 10, 0.25, 0.0, 0.10, 0.0, 0.05, 2, 0, 0, 'false',
             9, 0,),

        ))

    return out


        # ('default8x',
        # 100, 2, 30, 35, 7, 0.40, 0.15, 0.30, 0.15, 0.05, 2, 150, 0.10, 'false',
        # 9, 0,),

        # ('default8x-no-spray',
        # 100, 2, 30, 35, 7, 0.40, 0.15, 0.30, 0.15, 0.05, 2, 150, 0, 'false',
        # 9, 0,),

        # 0% wins - I think it sprays too much
        # ('spray8x',
        # 100, 2, 30, 35, 15, 0.40, 0.15, 0.30, 0.15, 0.01, 0, 150, 0.3, 'false',
        # 9, 0,),

        # Something wrong with this one: in-game 'Division by 0'.
        # ('random',
        # 100, 2, 30, 35, 7, 0.40, 0.15, 0.30, 0.15, 0.05, 2, 150, 0.1, 'true',
        # 10, 30,),


if __name__ == '__main__':
    for c in current():
        print("c: %s" % str(c[1:]))
        print("m: %s\n\n" % str(mutate(c)[1:]))
        print(str(mutate(c)))

