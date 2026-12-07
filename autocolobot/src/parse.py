"""Parses and collects/displays data from a set of Colobot logs."""

import collections
import os
import re
import socket
import sys

#import matplotlib.pyplot as plt

import model
import hypothesis

# imporve situations like:
# - shooters getting stuck because they can't reach the last ant;
# - make it so the shooter moves to the closes point that intersects with a
#   circle with radius X and center on the taregt ant

HELP = """
"""

AUTOCOLOBOT_ROOT = os.environ['AUTOCOLOBOT_ROOT']
LOGS_ROOT = os.environ['LOGS_ROOT']
COLOBOT_INSTALL = os.environ['COLOBOT_INSTALL']

# Tighten up regex below, grab description too.
# OBJECT_HUMAN            = 300,  //!< Me
#                                                     =            //!< description
REGEX_OBJECT_DECLARATION = r'.*OBJECT_([a-zA-Z0-9]+)\s.*\s([0-9]+),.*'
OBJECT_NAMES_FILE = os.path.join(AUTOCOLOBOT_ROOT, 'colobot/src/object/object_type.h')
OBJECT_NAMES = {}

with open(OBJECT_NAMES_FILE, 'r') as f:
    for l in f.readlines():
        match = re.match(REGEX_OBJECT_DECLARATION, l)
        if match:
            name = match.group(1)
            oid = match.group(2)
            OBJECT_NAMES[oid] = name

MIN_LINES_COLOBOT_OUTPUT = 31   # was 70, this was catching the crazy ants situation.


REGEX_SPEED = r'\[INFO\]: Simulation speed = (.*)'
UI_LINE = 'CDevice created successfully'
REGEX_INGAME = r'\[INFO\]: time: (\d+\.\d+), msg: (.*)'
REGEX_SHOT = r'aim y: (.*)'
REGEX_KILL = r'\[INFO\]: msg: Ant fatally wounded'
REGEX_BOT_DESTROYED = r'\[INFO\]: msg: Bot destroyed'
REGEX_BOT_CREATED = r'\[INFO\]: msg: New bot available'
REGEX_SETTINGS = r'.*\( (.*) \).*'
REGEX_OBJECT = r'\[INFO\]: \*\* object: (\d+)'
REGEX_SCRIPT_ERROR = r'\[INFO\]: autocolobot: script error: (.*)'

ALL_SHOOTERS_DEPLETED = 'GAME LOST - All shooters depleted!'
ALL_SHOOTERS_DESTROYED = 'GAME LOST - All shooters destroyed!'
BUILDER_DEPLETED = 'GAME LOST - Builder depleated!'
BUILDER_DESTROYED = 'GAME LOST - Builder destroyed!'

# Hack to only enalbe pyplot in my host (missing library in docker).
plt = None
if socket.gethostname() == 'sidewalker':
    import matplotlib.pyplot as p
    plt = p

def object_name_for(oid):
    return OBJECT_NAMES[oid]


def settings_keyvalues(settings):
    """Values for settings parsed from the game log."""
    # protect against the case whre settings values are never logged due to errors in script code.
    if settings == None:
        return [str(i) for i in range(17)], [i for i in range(17)]

    match = re.match(REGEX_SETTINGS, settings.contents)
    assert match
    kvps = match.group(1).split(',')

    keys = []
    out = []
    i = 0
    for kvp in kvps:
        parts = kvp.split('=')
        assert len(parts) == 2
        keys.append(parts[0])
        v = parts[1]
        if i in (5, 6, 7, 8, 9, 12):
            out.append(float(v))
        elif i == 13:
            sv = 'true' if int(v) else 'false'
            out.append(sv)
        else:
            out.append(int(v))
        i += 1
    return keys, out


def display(settings=None, game=None, kills=None):
    """Textual display for input."""
    if settings:
        match = re.match(REGEX_SETTINGS, settings.contents)
        assert match
        kvps = match.group(1).split(',')
        print('Settings: ')
        for kv in sorted(kvps):
            print('\t%s\n' % kv.strip())
    if game:
        print('ID: %s;\nWin: %s;\nDuration: %.2f gm | %.2f m\n' % (
            game.id, game.win, game.gt_delay / 60, game.runtime_secs / 60))
        print('%s\n' % str(game))
    if kills:
        print('Kills: %d %s\n' % (
            len(kills),
            ['%.2f gm' % (k.gt_delay / 60) for k in model.gt_delay_sorted(kills)]))


# Need to generate / parse runtime secs from the log output.
def colobotout(gid, lines):
    """Parse log output of a colobot game."""
    ml = set()
    objects_count = collections.defaultdict(int)
    kills = []
    msg = None
    gt = 0
    gt_start = 0
    shots = []
    bot_created = []
    bot_destroyed = []
    script_errors = []
    win = False
    ui = False
    speed = 0
    segfault = False
    non_start = False
    timed_out = False
    depleted_se_count = 0
    all_depleted = False
    all_destroyed = False
    builder_depleted = False
    builder_destroyed = False
    runtime_secs = 0
    last_line = None
    engine_win = engine_lose = False  # Autocolobot: engine's own end-of-mission verdict
    for i, l in enumerate(lines):
        last_line = l
        if 'YOU WIN' in l:
            engine_win = True
        if 'YOU LOSE' in l:
            engine_lose = True
        match = re.match(REGEX_INGAME, l)
        if match:
            gt = float(match.group(1))
            if not gt_start:
                gt_start = gt  # make a  note of in-game start time.
            msg = match.group(2)

            if 'monitoring bog ML settings: Pointer to Settings(' in msg:
                ml.add(model.Settings(contents=msg))

            if msg == ALL_SHOOTERS_DEPLETED:
                all_depleted = True

            if msg == ALL_SHOOTERS_DESTROYED:
                all_destroyed = True

            if msg == BUILDER_DEPLETED:
                builder_depleted = True

            if msg == BUILDER_DESTROYED:
                builder_destroyed = True

            # This isn't triggering often since I made the game exit when last ant is killed.
            # if 'GAME WON' in msg:
            #    win = True

            if 'GAME LOST' in msg:
                # TODO: assert not win?
                win = False
            match = re.match(REGEX_SHOT, msg)
            if match:
                shots.append(model.Shot(
                    id=gid + '-line#' + str(i),  # to make them unique.
                    aim_y=match.group(1),
                    gt=gt,  # last know game time.
                    gt_delay=gt-gt_start))
        else:

            if UI_LINE in l:
                ui = True

            match = re.match(REGEX_SCRIPT_ERROR, l)
            if match:
                msg = match.group(1)
                if msg == ' CScript::Continue Not enough energy':
                    depleted_se_count += 1
                else:
                  script_errors.append(match.group(1))

            match = re.match(REGEX_SPEED, l)
            if match:
                speed = float(match.group(1))

            match = re.match(REGEX_OBJECT, l)
            if match:
                objects_count[match.group(1)] += 1

            match = re.match(REGEX_KILL, l)
            if match:
                aim_y = 0
                match = re.match(REGEX_SHOT, msg) # last message.
                if match:
                    aim_y = match.group(1)
                else:
                    pass
                kills.append(model.Kill(
                    id=gid + '-line#' + str(i),  # to make them unique.
                    target_pos='TODO',
                    self_pos='TODO',
                    spray_f='TODO',
                    aim_y=aim_y,
                    gt=gt,  # last know game time.
                    gt_delay=gt-gt_start))

            match = re.match(REGEX_BOT_DESTROYED, l)
            if match:
                bot_destroyed.append(model.BotDestroyed(
                    id=gid + '-line#' + str(i),  # to make them unique.
                    gt_delay=gt-gt_start))

            match = re.match(REGEX_BOT_CREATED, l)
            if match:
                bot_created.append(model.BotCreated(
                    id=gid + '-line#' + str(i),  # to make them unique.
                    gt_delay=gt-gt_start))

            if 'SIGSEGV, segmentation fault' in l:
                segfault = True

            if 'X Error of failed request:  BadValue (integer parameter out of range for operation)' in l:
                non_start = True

    # Parse ML settings used.
    ml_settings = None
    if not (segfault or non_start):
        #assert gt > 0, 'ERROR! problem getting timing info in %s' % gid
        #assert len(ml) == 1, 'ERROR! %d ML settings in %s' % (len(ml), gid)
        if gt <= 0 or len(ml) != 1:
            non_start = True
        if len(ml) == 1:
            ml_settings = next(iter(ml))

    # This is the only path to set 'win' to True now that I made the game exit when last ant is killed.
    if len(kills) >= 7:
        win = True
    # Autocolobot (2026-12-07): the engine's YOU WIN / YOU LOSE line, when present, overrides the
    # kills>=7 heuristic (a 97-kill game that ended 'All shooters depleted' was scored as a win).
    if engine_lose:
        win = False
    elif engine_win:
        win = True

    # If possible, capture the run time.
    if last_line.startswith('DONE') or last_line.startswith('TIMEDOUT'):
        runtime_secs = float(last_line.split()[1])
    else:
        segfault = True

    # If possible, capture the run time.
    if not win and last_line.startswith('TIMEDOUT'):
        timed_out = True

    # Capture other types of segfault (like the UI freezing, or bots getting stuck while chargin). Exclude script errors.
    #if not (win or builder_depleted or builder_destroyed or all_depleted or all_destroyed or timed_out) and len(script_errors) == 0 and len(bot_created) < 6:
    if not (win or builder_depleted or builder_destroyed or all_depleted or all_destroyed or timed_out) and len(script_errors) == 0:
        #print('** Debug: loss with < 6 bots - gid: %s, %d' % (gid, len(bot_created)))
        #print('rm "%s"' % gid)
        segfault = True

    assert (not (win and (segfault or timed_out or non_start))), 'ERROR: victory and segfault? timeout?'

    #if segfault:
    #    print('** gid: %s, %s, %d' % (win, gid, len(bot_created)))

    return model.GameStats(
        id=gid,
        win=win,
        ui=ui,
        speed=speed,
        segfault=segfault,
        non_start=non_start,
        timed_out=timed_out,
        bots_created=len(bot_created),
        bots_destroyed=len(bot_destroyed),
        script_errors=len(script_errors),
        depleted_se_count=depleted_se_count,
        all_depleted=all_depleted,
        all_destroyed=all_destroyed,
        builder_depleted=builder_depleted,
        builder_destroyed=builder_destroyed,
        gt_start=gt_start,
        gt_end=gt,
        gt_delay=gt-gt_start,
        ml_settings=ml_settings,
        runtime_secs=runtime_secs),\
    kills, shots,\
           [model.Object(id=k, name=object_name_for(k), count=v) for k,v in objects_count.items()],\
    script_errors


def data(root_dir):
    """Parse data from root_dir."""
    kills = {}
    shots = {}
    objects = {}
    games = set()

    # read all files.
    for _, _, fnames in os.walk(root_dir):
        for fname in fnames:
            with open(os.path.join(root_dir, fname)) as f:
                lines = f.readlines()
                if len(lines) < MIN_LINES_COLOBOT_OUTPUT:
                    #print(fname + ' %d lines; min allowed: %d.' % (
                    #   len(lines), MIN_LINES_COLOBOT_OUTPUT))
                    #print('rm "%s"' % fname)
                    continue
                g, k, s, o, se = colobotout(fname, lines)
                kills[fname] = k
                shots[fname] = s
                objects[fname] = o
                games.add(g)
                if se:
                    print('script errors: %s' % se)
    if len(games) == 0:
        with open(root_dir) as f:
            lines = f.readlines()
            if len(lines) > MIN_LINES_COLOBOT_OUTPUT:
                g, k, s, o, se = colobotout(root_dir, lines)
                kills[root_dir] = k
                shots[root_dir] = s
                objects[root_dir] = o
                games.add(g)
    return model.GameSet(games, kills, shots, objects)


def scat(game, gs, graph_title, window_title=''):
    """Scatterplot for input game."""

    events = gs.all_events(game.id)
    colors = ['blue' if isinstance(e, model.Shot) else 'red' for e in events]
    x = [e.gt_delay for e in events]
    y = [0] * len(x)
    area = [20 if isinstance(e, model.Shot) else 80 for e in events]
    plt.scatter(x, y, s=area, c=colors, alpha=0.5)
    plt.title(graph_title + ': %.2f gm | %d shots | %d kills' % (
        game.gt_delay / 60,
        gs.nshots(game.id),
        gs.nkills(game.id)))
    plt.xlabel('in-game secs')
    plt.xlim([0, game.gt_delay])
    plt.ylabel('event')
    fig = plt.gcf()
    fig.canvas.set_window_title(window_title + ': ' + game.id)
    plt.show()


def scatterplots(gs, window_title=''):
    """Scatterplots."""

    if len(gs.wins) > 0:
        g = gs.wins[0]
        scat(g, gs, 'shortest win', window_title)
        g = gs.wins[-1]
        scat(g, gs, 'longest win', window_title)

        g = gs.games_by_id[gs.sorted_win_shots[0][0]]
        scat(g, gs, 'least shots, game won', window_title)
        g = gs.games_by_id[gs.sorted_win_shots[-1][0]]
        scat(g, gs, 'most shots, game won', window_title)

        g = gs.games_by_id[gs.sorted_win_kills[0][0]]
        scat(g, gs, 'least kills, game won', window_title)
        g = gs.games_by_id[gs.sorted_win_kills[-1][0]]
        scat(g, gs, 'most kills, game won', window_title)


    if len(gs.losses) > 0:
        g = gs.losses[0]
        scat(g, gs, 'shortest loss', window_title)
        g = gs.losses[-1]
        scat(g, gs, 'longest loss', window_title)

        g = gs.games_by_id[gs.sorted_loss_shots[0][0]]
        scat(g, gs, 'least shots, game lost', window_title)
        g = gs.games_by_id[gs.sorted_loss_shots[-1][0]]
        scat(g, gs, 'most shots, game lost', window_title)

        g = gs.games_by_id[gs.sorted_loss_kills[0][0]]
        scat(g, gs, 'least kills, game lost', window_title)
        g = gs.games_by_id[gs.sorted_loss_kills[-1][0]]
        scat(g, gs, 'most kills, game lost', window_title)


def hist(gs, window_title=''):
    """Histograms."""

    # TODO: also plot 'wins per # of kills, with the max # kills as the # of buckets
    plt.hist(gs.n_kills_in_lost_games, rwidth=.8)
    plt.title('losses per # kills')
    plt.ylabel('lost games')
    plt.xlabel('# kills')
    fig = plt.gcf()
    fig.canvas.set_window_title(window_title)
    plt.show()

    plt.hist(gs.n_kills_in_win_games, rwidth=.8)
    plt.title('wins per # kills')
    plt.ylabel('won games')
    plt.xlabel('# kills')
    fig = plt.gcf()
    fig.canvas.set_window_title(window_title)
    plt.show()

    N_BUCKETS = 30

    plt.hist(([g.gt_delay for g in model.gt_delay_sorted(gs.loss_shots)],
              [g.gt_delay for g in model.gt_delay_sorted(gs.win_shots)]),
             N_BUCKETS,
             histtype='barstacked',
             rwidth=.8,
             label=['games lost', 'games won'])
    plt.title('timing of shots')
    plt.ylabel('# shots')
    plt.xlabel('in-game secs')
    plt.legend()
    fig = plt.gcf()
    fig.canvas.set_window_title(window_title)
    plt.show()

    plt.hist(([g.gt_delay for g in model.gt_delay_sorted(gs.loss_kills)],
              [g.gt_delay for g in model.gt_delay_sorted(gs.win_kills)]),
             N_BUCKETS,
             histtype='barstacked',
             rwidth=.8,
             label=['games lost', 'games won'])
    plt.title('timing of kills')
    plt.ylabel('# kills')
    plt.xlabel('in-game secs')
    plt.legend()
    fig = plt.gcf()
    fig.canvas.set_window_title(window_title)
    plt.show()


def summary(gs, window_title=''):
    """Summary, mostly pie charts."""

    plt.pie([gs.win_ratio(), gs.loss_ratio()],
            labels=['wins: %.2f%%' % gs.win_ratio(),
                    'losses: %.2f%%' % gs.loss_ratio()],
            colors=['green', 'red'])
    plt.title('wins / losses ratio: %d games' % len(gs.games))
    plt.ylabel('')
    plt.xlabel('')
    #plt.legend(loc=(0, 0), fancybox=True, shadow=True)
    fig = plt.gcf()
    fig.canvas.set_window_title(window_title)
    plt.show()

    # plt.pie([gs.segfault_ratio(), 100 - gs.segfault_ratio()],
    #         labels=['segfault: %.2f%%' % gs.segfault_ratio(),
    #                 'no segfault'],
    #         colors=['yellow', 'blue'])
    # plt.title('segfault ratio: %d games' % len(gs.games))
    # plt.ylabel('')
    # plt.xlabel('')
    # fig = plt.gcf()
    # fig.canvas.set_window_title(window_title)
    # plt.show()

def text(title, GS, details=True):
    title += ":"
    for _ in range(len(title), 20):
        title += " "

    print('%s\tG: %.2d\t\tW: %.2d (%.1f%%)\t%.1f%%\t\tL: %.2d (%.1f%%)\t%.1f%%  %.1f%%  %.1f%%  %.1f%%  %.1f%%  %.1f%%\t\t%.1f%%\t%.1f%%' % (
        title[:15], len(GS.games),
        len(GS.wins), GS.win_ratio(), GS.efficient_win_ratio(),
        len(GS.losses), GS.loss_ratio(), GS.lshooters_depleted_ratio(), GS.lshooters_destroyed_ratio(), GS.lbuilder_depleted_ratio(), GS.lbuilder_destroyed_ratio(), GS.ltimedout_ratio(), GS.lsegfault_ratio(),
        GS.script_error_ratio(), GS.lacking_bots_ratio()))

    if round(GS.lshooters_depleted_ratio() + GS.lshooters_destroyed_ratio() + GS.lbuilder_depleted_ratio() + GS.lbuilder_destroyed_ratio() + GS.ltimedout_ratio() + GS.lsegfault_ratio(), 2) not in (0, 100):
        print("*************************")
        for g in GS.games:
            if not (g.win or g.all_depleted or g.all_destroyed or g.builder_depleted or g.builder_destroyed or g.segfault or g.timed_out):
                print(g.id)
        print(GS.lshooters_depleted_ratio() + GS.lshooters_destroyed_ratio() + GS.lbuilder_depleted_ratio() + GS.lbuilder_destroyed_ratio() + GS.ltimedout_ratio() + GS.lsegfault_ratio())

    if not details:
        return

    print('\t - %d win kills; %d loss kills' % (
        len(GS.win_kills), len(GS.loss_kills)))
    print('\t - %f kills per victory; %f kills per loss.' % (
        kPerVictory, kPerLoss))
    print('\t - %d win shots; %d loss shots' % (
        len(GS.win_shots), len(GS.loss_shots)))
    print('\t - %f shots per victory; %f shots per loss.' % (
        sPerVictory, sPerLoss))

    print('\t - losses per # kills: %s' % (
        sorted(GS.hist_kills_per_loss.items())))


    if len(GS.wins) > 0:
        print('\t - shortest win:')
        display(game=GS.wins[0], kills=GS.kills[GS.wins[0].id])
        print('\t - longest win:')
        display(game=GS.wins[-1], kills=GS.kills[GS.wins[-1].id])

    if len(GS.losses) > 0:
        print('\t - shortest loss:')
        display(game=GS.losses[0], kills=GS.kills[GS.losses[0].id])
        print('\t - longest loss:')
        display(game=GS.losses[-1], kills=GS.kills[GS.losses[-1].id])


if __name__ == '__main__':

    OPTS = sys.argv[1:-1]

    if 'help' in OPTS:
        print(HELP)
        sys.exit(0)

    GS = data(sys.argv[-1])
    if len(OPTS) == 0:
        OPTS = ['text', 'hyp', 'csv']

    if 'csv' in OPTS:
        MIN_WIN_RATIO = 0
        MIN_RUNS = 0

        H_GAME_SETS = []
        for hyp, count in GS.unique_ml_settings.items():
            if count < MIN_RUNS:
                continue  # Ignore hypothesis with very few games.
            h_set = GS.with_hypothesis(hyp)
            if h_set.win_ratio() < MIN_WIN_RATIO:
                continue  # Ignore hypothesis with low win ratio.
            H_GAME_SETS.append(h_set)

        keys_written = False
        with open('data.csv', 'w') as f:
            for h_set in reversed(sorted(H_GAME_SETS, key=lambda gs: gs.win_ratio())):
                assert len(h_set.unique_ml_settings) == 1, "more than 1 ML settings for hypothesis"
                hyp, count = next(iter(h_set.unique_ml_settings.items()))

                keys, s_values = settings_keyvalues(hyp)
                if not keys_written:
                    columns_text = "%s,num_games,win_ratio,total_shots\n" % ",".join(keys)
                    columns_text = columns_text.replace(" ", "", -1)
                    f.write(columns_text)
                    keys_written = True

                title = '%s' % s_values

                for h in hypothesis.current():
                    same = True
                    for hyp_value_pos, hyp_value in enumerate(h[1:]):
                        if s_values[hyp_value_pos] != hyp_value:
                            same = False
                    if same:
                        title = h[0]
                # print(title)
                f.write("%s,%d,%.2f,%d\n" % (",".join([str(v) for v in s_values]), len(h_set.games), h_set.win_ratio(), h_set.total_shots()))

    if 'display' in OPTS:
        for g in GS.games:
            display(game=g, kills=GS.kills[g.id])

    if 'text' in OPTS:
        print('\n\nTitle\t\t# games\t\t# wins (%)\tEV\t\t# losses (%)\tSD    SK    BD    BK    TO    SF    \t\tSE')
        print('')
        TITLE = 'all data'
        text(TITLE, GS, details='details' in OPTS)
        print('')

    if 'visual' in OPTS:
        TITLE = 'all data'
        summary(GS, TITLE)
        if 'details' in OPTS:
            hist(GS, TITLE)
            scatterplots(GS, TITLE)

    if 'hyp' in OPTS:
        MIN_WIN_RATIO = 0
        MIN_RUNS = 0

        H_GAME_SETS = []
        for hyp, count in GS.unique_ml_settings.items():
            if count < MIN_RUNS:
                continue  # Ignore hypothesis with very few games.
            h_set = GS.with_hypothesis(hyp)
            if h_set.win_ratio() < MIN_WIN_RATIO:
                continue  # Ignore hypothesis with low win ratio.
            H_GAME_SETS.append(h_set)

        for h_set in reversed(sorted(H_GAME_SETS, key=lambda gs: gs.win_ratio())):
            assert len(h_set.unique_ml_settings) == 1, "more than 1 ML settings for hypothesis"
            hyp, count = next(iter(h_set.unique_ml_settings.items()))

            _, s_values = settings_keyvalues(hyp)
            title = '%s' % s_values

            for h in hypothesis.current():
                same = True
                for hyp_value_pos, hyp_value in enumerate(h[1:]):
                    if s_values[hyp_value_pos] != hyp_value:
                        same = False
                if same:
                    title = h[0]
                    break

            if 'details' in OPTS:
                print('\n\n%s' % ('=+' * 42))
                display(hyp)
            if 'text' in OPTS:
                text(title, h_set, details='details' in OPTS)
            else:
                summary(h_set, title)
                if 'details' in OPTS:
                    hist(h_set, title)
                    scatterplots(h_set, title)
