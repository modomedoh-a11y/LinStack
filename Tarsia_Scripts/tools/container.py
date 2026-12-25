import configparser
import os
import sys
from tools.helper import run, get_tarsia_cmd
from tools.logger import Logger


def get_config_file():
    return os.environ.get("TARSIA_CONFIG", "/var/lib/tarsia/tarsia.cfg")


def use_overlayfs():
    cfg = configparser.ConfigParser()
    cfg_file = get_config_file()
    if not os.path.isfile(cfg_file):
        Logger.error("Cannot locate tarsia config file, reinit tarsia and try again!")
        sys.exit(1)
    cfg.read(cfg_file)
    section = "tarsia" if "tarsia" in cfg else ("waydroid" if "waydroid" in cfg else None)
    if not section:
        Logger.error("Required entry in config was not found, Cannot continue!")
        return False
    if "mount_overlays" not in cfg[section]:
        return False
    if cfg[section]["mount_overlays"] == "True":
        return True
    return False


def stop():
    run(get_tarsia_cmd() + ["container", "stop"])


def is_running():
    output = run(get_tarsia_cmd() + ["status"]).stdout.decode("utf-8", errors="replace")
    return ("Session:\tRUNNING" in output) or ("Session: RUNNING" in output)


def is_container_active():
    if os.path.ismount("/var/lib/tarsia/rootfs") or os.path.ismount("/var/lib/tarsia/rootfs/vendor"):
        return True
    output = run(get_tarsia_cmd() + ["status"]).stdout.decode("utf-8", errors="replace")
    return (
        "Session:\tRUNNING" in output or "Session: RUNNING" in output or
        "Container:\tRUNNING" in output or "Container: RUNNING" in output or
        "Container:\tFROZEN" in output or "Container: FROZEN" in output
    )


def upgrade():
    run(get_tarsia_cmd() + ["upgrade", "-o"],
        ignore=r"(\[.*\] )?Stopping container\n(\[.*\] )?Starting container")
