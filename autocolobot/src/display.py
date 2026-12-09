"""Display helpers for UI launches: UI games are always fullscreen at the display's native mode.

Human rule (2026-12-08): a UI game runs fullscreen at the display's current mode (2560x1440 on :0), so
the display mode never changes. The patched app.cpp forces fullscreen whenever --windowed is absent,
and SDL switches the display to whatever --resolution says, so --resolution must be the current mode.
Headless games keep --resolution 1368x768 (no window; the size only matters for logged camera math).
"""

import re
import subprocess

HEADLESS_RESOLUTION = '1368x768'


def current_resolution(display=None):
    """The current mode of `display` (default $DISPLAY) as 'WxH', read from xrandr's starred mode.

    Raises RuntimeError when it can't be read: guessing would change the human's display mode.
    """
    cmd = ['xrandr', '--current']
    if display:
        cmd += ['--display', display]
    try:
        out = subprocess.run(cmd, capture_output=True, text=True, timeout=10).stdout
    except (OSError, subprocess.TimeoutExpired) as e:
        raise RuntimeError('xrandr failed: %s' % e) from e
    for line in out.splitlines():
        fields = line.split()
        if len(fields) >= 2 and '*' in fields[1] and re.fullmatch(r'\d+x\d+', fields[0]):
            return fields[0]
    raise RuntimeError('no current mode in xrandr output for display %s' % (display or '$DISPLAY'))


def colobot_mode_args(ui, display=None):
    """colobot args for the window mode: fullscreen at the native mode for UI, else headless."""
    if ui:
        return ['--resolution', current_resolution(display)]
    return ['--resolution', HEADLESS_RESOLUTION, '-headless']
