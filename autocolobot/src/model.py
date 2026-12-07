"""Classes used by AutoColobot programs."""

import collections

Object = collections.namedtuple(
    "Object", 'id name count'
)

BotCreated = collections.namedtuple(
    'BotCreated', 'id gt_delay')

BotDestroyed = collections.namedtuple(
    'BotDestroyed', 'id gt_delay')

Shot = collections.namedtuple(
    'Shot', 'id aim_y gt gt_delay')

Kill = collections.namedtuple(
    'Kill', 'id target_pos self_pos spray_f aim_y gt gt_delay')

GameStats = collections.namedtuple(
    'GameStats', 'id win speed ui segfault non_start timed_out bots_created, '
    'bots_destroyed, script_errors depleted_se_count all_depleted all_destroyed builder_depleted '
    'builder_destroyed gt_start gt_end gt_delay ml_settings runtime_secs')

Settings = collections.namedtuple('Settings', 'contents')


class Game:  # Use this class.
    """Represents a single game, contains events like kills and shots."""
    def __init__(self):
        # Events.
        self.kills = []
        self.shots = []
        self.bots_created = []
        self.bots_destroyed = []

        # Objects
        self.initial_objects = []

    def events(self):
        """All events in the game."""
        events = self.shots + self.kills
        if self.bots_created:
            events += self.bots_created
        if self.bots_destroyed:
            events += self.bots_destroyed
        return events

    def sorted_events(self):
        """All events in the game, sorted by game time."""
        return gt_delay_sorted(self.events)


class GameSet:
    """Data about a set of games."""
    def __init__(
            self, games, kills, shots, objects, bots_created=None, bots_destroyed=None):
        assert games
        assert kills
        assert shots
        assert objects

        self.objects = objects

        self.unique_ml_settings = collections.defaultdict(int)

        self.games = games
        self.games_by_id = {}
        for g in games:
            if not g.non_start:
                self.games_by_id[g.id] = g
                self.unique_ml_settings[g.ml_settings] += 1

        # wins / losses.
        self.wins = gt_delay_sorted([g for g in games if g.win])
        self.losses = gt_delay_sorted([g for g in games if not g.win])

        # timeout / segfault.
        self.timedout_games = gt_delay_sorted(
            [g for g in games if g.timed_out and not (g.all_depleted or g.all_destroyed or g.builder_depleted or g.builder_destroyed)])
        self.segfault_games = gt_delay_sorted(
            [g for g in games if g.segfault])

        # kill data.
        self.kills = kills
        self.win_kills = []
        self.loss_kills = []
        self.hist_kills_per_loss = collections.defaultdict(int)
        self.n_kills_in_win_games = []
        self.n_kills_in_lost_games = []
        self.all_kills = []
        for key, k_list in self.kills.items():
            self.all_kills.extend(k_list)
            if key in [g.id for g in self.wins]:
                self.win_kills.extend(k_list)
                self.n_kills_in_win_games.append(len(k_list))
                # removed for the v5 type of game
                # assert len(k_list) == 7, key
            elif key in [g.id for g in self.losses]:
                # removed for the v5 type of game
                # assert len(k_list) < 7, key
                self.loss_kills.extend(k_list)
                self.hist_kills_per_loss[len(k_list)] += 1
                self.n_kills_in_lost_games.append(len(k_list))

        self.sorted_kills = sorted(self.kills.items(), key=lambda t: len(t[1]))
        self.sorted_win_kills = [
            t for t in self.sorted_kills if t[0] in [g.id for g in self.wins]]
        self.sorted_loss_kills = [
            t for t in self.sorted_kills if t[0] in [g.id for g in self.losses]]

        # shot data.
        self.shots = shots
        self.all_shots = []
        self.win_shots = []
        self.loss_shots = []
        for key, s_list in self.shots.items():
            self.all_shots.extend(s_list)
            if key in [g.id for g in self.wins]:
                self.win_shots.extend(s_list)
                # Autocolobot (2026-12-07): current l.txt no longer logs 'aim y:' shot lines,
                # so a real win can have 0 shots. Was: assert len(s_list) >= 5.
            elif key in [g.id for g in self.losses]:
                self.loss_shots.extend(s_list)

        self.sorted_shots = sorted(shots.items(), key=lambda t: len(t[1]))
        self.sorted_win_shots = [
            t for t in self.sorted_shots if t[0] in [g.id for g in self.wins]]
        self.sorted_loss_shots = [
            t for t in self.sorted_shots if t[0] in [g.id for g in self.losses]]

        # bots created
        self.bots_created = bots_created

        # bots destroyed
        self.bots_destroyed = bots_destroyed

    def win_ratio(self):
        return len(self.wins) * 100 / len(self.games)

    def loss_ratio(self):
        return len(self.losses) * 100 / len(self.games)

    def timedout_ratio(self):
        return len(self.timedout_games) * 100 / len(self.games)

    def segfault_ratio(self):
        return len(self.segfault_games) * 100 / len(self.games)

    def lacking_bots_ratio(self):
        return len([g for g in self.games if g.bots_created < 6 and not g.win]) * 100 / len(self.games)

    def script_error_ratio(self):
        return len([g for g in self.games if g.script_errors]) * 100 / len(self.games)

    def lbuilder_destroyed_ratio(self):
        if not self.losses:
            return 0
        return len([g for g in self.losses if g.builder_destroyed]) * 100 / len(self.losses)

    def lbuilder_depleted_ratio(self):
        if not self.losses:
            return 0
        return len([g for g in self.losses if g.builder_depleted]) * 100 / len(self.losses)

    def lshooters_destroyed_ratio(self):
        if not self.losses:
            return 0
        return len([g for g in self.losses if g.all_destroyed]) * 100 / len(self.losses)

    def lshooters_depleted_ratio(self):
        if not self.losses:
            return 0
        return len([g for g in self.losses if g.all_depleted and not g.all_destroyed]) * 100 / len(self.losses)

    def ltimedout_ratio(self):
        if not self.losses:
            return 0
        return len(self.timedout_games) * 100 / len(self.losses)

    def lsegfault_ratio(self):
        if not self.losses:
            return 0
        return len(self.segfault_games) * 100 / len(self.losses)

    def shost_per_loss(self):
        if not self.losses:
            return 0
        return len(self.loss_shots) / len(self.losses)

    def kills_per_loss(self):
        if not self.losses:
            return 0
        return len(self.loss_kills) / len(self.losses)

    def efficient_win_ratio(self):
        if not self.wins:
            return 0
        return len([g for g in self.wins if g.bots_created != 6]) * 100 / len(self.wins)

    def shost_per_win(self):
        if not self.wins:
            return 0
        return len(self.win_shots) / len(self.wins)

    def kills_per_win(self):
        if not self.wins:
            return 0
        return len(self.win_kills) / len(self.wins)

    def with_hypothesis(self, h):
        """New game set with subset of games that match hypothesis."""
        games = [g for g in self.games if g.ml_settings == h]
        game_ids = [g.id for g in games]
        kills = {}
        for key, k_list in self.kills.items():
            if key in game_ids:
                kills[key] = k_list
        shots = {}
        for key, s_list in self.shots.items():
            if key in game_ids:
                shots[key] = s_list
        objects = {}
        for key, o_list in self.objects.items():
            if key in game_ids:
                objects[key] = o_list
        return GameSet(games, kills, shots, objects)

    def all_events(self, gid):
        """All events for game with input ID."""
        events = self.shots[gid] + self.kills[gid]
        if self.bots_created:
            events += self.bots_created[gid]
        if self.bots_destroyed:
            events += self.bots_destroyed[gid]
        return gt_delay_sorted(events)

    def total_shots(self):
        total_shots = 0
        for shots in self.shots.values():
            total_shots += len(shots)
        return total_shots

    def nshots(self, gid):
        """Number of shots in game with input ID."""
        return len(self.shots[gid])

    def nkills(self, gid):
        """Number of kills in game with input ID."""
        return len(self.kills[gid])


def gt_delay_sorted(game_events):
    """Sorts input events by in-game time delay (gt_delay)."""
    return sorted(game_events, key=lambda s: s.gt_delay)
