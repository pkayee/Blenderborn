"""Asks whether to accept Microsoft's license terms. Run by AutoDeps.cmake, which waits for the answer.

Exit code: 0 accepted, 3 declined, 4 nobody to ask.
"""
import os
import sys

if os.environ.get("CI"):
    sys.exit(4)
try:  # talk to the terminal itself, because CMake may have redirected the usual input and output
    windows = os.name == "nt"
    keyboard = open("CONIN$" if windows else "/dev/tty")
    screen = open("CONOUT$" if windows else "/dev/tty", "w")
except OSError:
    sys.exit(4)

screen.write("\nBuilding the mod needs Microsoft's C++ libraries and Windows SDK. Their license terms:\n"
             f"  {sys.argv[1]}\n\n")
while True:
    screen.write("Do you want to accept Microsoft's license terms? [y/n] ")
    screen.flush()
    try:
        answer = keyboard.readline()
    except KeyboardInterrupt:
        sys.exit(3)
    if not answer:
        sys.exit(4)
    answer = answer.strip().lower()
    if answer in ("y", "yes"):
        sys.exit(0)
    if answer in ("n", "no"):
        sys.exit(3)
