import configparser
import os
import sys
from tools.helper import run
from tools.logger import Logger


def mount(image, mount_point):
    umount(mount_point, False)
    if not os.path.exists(mount_point):
        os.makedirs(mount_point)
    run(["mount", "-o", "rw", image, mount_point])


def umount(mount_point, exists=True):
    if not os.path.exists(mount_point):
        if not exists:
            return
        Logger.error("{} does not exist!".format(mount_point))
        raise FileNotFoundError()
    if not run(["mountpoint", mount_point]).returncode:
        run(["umount", mount_point])
    else:
        Logger.warning("{} is not a mount point".format(
            mount_point))


def resize(img_file, size):
    run(["e2fsck", "-y", "-f", img_file] if os.geteuid() == 0 else ["sudo", "e2fsck", "-y", "-f", img_file],
        ignore=r"^e2fsck \d+\.\d+\.\d (.+)\n$")
    run(["resize2fs", img_file, size] if os.geteuid() == 0 else ["sudo", "resize2fs", img_file, size],
        ignore=r"^resize2fs \d+\.\d+\.\d (.+)\n$")


def get_image_dir():
    # Read linstack config to get image location
    cfg = configparser.ConfigParser()
    cfg_file = os.environ.get("LINSTACK_CONFIG", "/var/lib/linstack/linstack.cfg")
    if not os.path.isfile(cfg_file):
        Logger.error("Cannot locate linstack config file, reinit linstack and try again!")
        sys.exit(1)
    cfg.read(cfg_file)
    section = "linstack" if "linstack" in cfg else ("waydroid" if "waydroid" in cfg else None)
    if not section:
        Logger.error("Required entry in config was not found, Cannot continue!")
        sys.exit(1)
    return cfg[section]["images_path"]
