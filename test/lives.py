#!/usr/bin/env python3
"""lives.py PICTURE.png -- the lives the game shows, counted in a picture of
the console's screen (test/run.sh's snaps): the life icons in its
bottom-left corner, where pmcv puts the board's bottom row, two rows of up
to three. Before the player comes on (PLAYER ONE, READY!) that's all the
lives; in play, one fewer."""
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tools"))
import png256  # noqa: E402

LIGHT_YELLOW = 11                       # the TMS9918's colour: the icons' (the credits' text is white)
w, h, rows = png256.read(sys.argv[1])


def icon(x0, y0):                       # light yellow in the icon's 10 x 10
    return any(png256.nearest(rows[y][x]) == LIGHT_YELLOW for y in range(y0, y0 + 10) for x in range(x0, x0 + 10))


print(sum(icon(x0, y0) for y0 in (161, 175) for x0 in (3, 15, 27)))
