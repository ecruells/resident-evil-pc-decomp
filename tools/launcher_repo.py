"""Where the Resident Evil Decomp Launcher's repository is.

The asset importers live there, with the scripts that generate their tables.
The verify_saturn_*.py checks here read the importers' sources to prove both
sides name the same files. It is looked for beside this repository; set
RE1_LAUNCHER_DIR when it is somewhere else.
"""
import os
import sys

_HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LAUNCHER = os.environ.get('RE1_LAUNCHER_DIR') or os.path.join(
    os.path.dirname(_HERE), 'resident-evil-decomp-launcher')
CORE = os.path.join(LAUNCHER, 'src', 'core')

if not os.path.isdir(CORE):
    sys.exit('the launcher repository is not at %s (set RE1_LAUNCHER_DIR)' % LAUNCHER)
