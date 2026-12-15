import gzip
import os
import pwd
import re
import platform
import shutil
import subprocess
import sys
import requests
from tools.logger import Logger
from tqdm import tqdm
import hashlib
from typing import Optional


def get_invoking_user_home():
    sudo_user = os.environ.get("SUDO_USER")
    if sudo_user and sudo_user != "root":
        try:
            return pwd.getpwnam(sudo_user).pw_dir
        except KeyError:
            pass
    pkexec_uid = os.environ.get("PKEXEC_UID")
    if pkexec_uid:
        try:
            return pwd.getpwuid(int(pkexec_uid)).pw_dir
        except (ValueError, KeyError):
            pass
    return os.path.expanduser("~")


def get_download_dir():
    xdg_cache = os.environ.get("XDG_CACHE_HOME", None)
    if not xdg_cache or (os.geteuid() == 0 and xdg_cache.startswith("/root")):
        download_loc = os.path.join(get_invoking_user_home(), ".cache", "linstack-script", "downloads")
    else:
        download_loc = os.path.join(xdg_cache, "linstack-script", "downloads")
    if not os.path.exists(download_loc):
        os.makedirs(download_loc, exist_ok=True)
    return download_loc


def get_data_dir():
    return os.path.join(get_invoking_user_home(), ".local", "share", "linstack", "data")


def get_linstack_cmd():
    env_bin = os.environ.get("LINSTACK_BIN")
    if env_bin and os.path.exists(env_bin):
        if env_bin.endswith(".py"):
            sys_py = shutil.which("python3", path="/usr/bin:/usr/local/bin") or "python3"
            return [sys_py, env_bin]
        return [env_bin]

    script_root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    candidates = [
        os.path.join(os.path.dirname(script_root), "LinStack", "LinStack_core", "linstack.py"),
        os.path.join(script_root, "..", "LinStack", "LinStack_core", "linstack.py"),
        "/usr/local/bin/linstack",
        "/usr/bin/linstack",
        "/opt/linstack/LinStack_core/linstack.py",
    ]
    for cand in candidates:
        if os.path.exists(cand):
            real_cand = os.path.realpath(cand)
            if real_cand.endswith(".py") or cand.endswith(".py"):
                sys_py = shutil.which("python3", path="/usr/bin:/usr/local/bin") or "python3"
                return [sys_py, os.path.abspath(cand)]
            return [cand]

    which_bin = shutil.which("linstack")
    if which_bin:
        return [which_bin]

    return ["linstack"]


# execute on host
def run(args: list, env: Optional[dict] = None, ignore: Optional[str] = None):
    result = subprocess.run(
        args=args,
        env=env,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE
    )

    if result.returncode != 0 and result.stderr:
        error = result.stderr.decode("utf-8", errors="replace")
        if ignore and re.match(ignore, error):
            return result
        Logger.error(error)
        raise subprocess.CalledProcessError(
            returncode=result.returncode,
            cmd=result.args,
            output=result.stdout,
            stderr=result.stderr
        )
    return result


# execute on linstack shell
def shell(arg: str, env: Optional[str] = None):
    linstack_cmd = get_linstack_cmd()
    cmd_prefix = (["sudo"] if os.geteuid() != 0 else []) + linstack_cmd + ["shell"]
    a = subprocess.Popen(
        args=cmd_prefix,
        stdin=subprocess.PIPE,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE
    )

    payload = (
        "export BOOTCLASSPATH=/apex/com.android.art/javalib/core-oj.jar:"
        "/apex/com.android.art/javalib/core-libart.jar:"
        "/apex/com.android.art/javalib/core-icu4j.jar:"
        "/apex/com.android.art/javalib/okhttp.jar:"
        "/apex/com.android.art/javalib/bouncycastle.jar:"
        "/apex/com.android.art/javalib/apache-xml.jar:"
        "/system/framework/framework.jar:"
        "/system/framework/ext.jar:"
        "/system/framework/telephony-common.jar:"
        "/system/framework/voip-common.jar:"
        "/system/framework/ims-common.jar:"
        "/system/framework/framework-atb-backward-compatibility.jar:"
        "/apex/com.android.conscrypt/javalib/conscrypt.jar:"
        "/apex/com.android.media/javalib/updatable-media.jar:"
        "/apex/com.android.mediaprovider/javalib/framework-mediaprovider.jar:"
        "/apex/com.android.os.statsd/javalib/framework-statsd.jar:"
        "/apex/com.android.permission/javalib/framework-permission.jar:"
        "/apex/com.android.sdkext/javalib/framework-sdkextensions.jar:"
        "/apex/com.android.wifi/javalib/framework-wifi.jar:"
        "/apex/com.android.tethering/javalib/framework-tethering.jar\n"
    )
    if env:
        payload += env + "\n"
    payload += arg + "\n"

    stdout_bytes, stderr_bytes = a.communicate(input=payload.encode("utf-8"))
    if a.returncode != 0:
        err_str = stderr_bytes.decode("utf-8", errors="replace").strip()
        if err_str:
            Logger.error(err_str)
        raise subprocess.CalledProcessError(
            returncode=a.returncode,
            cmd=a.args,
            output=stdout_bytes,
            stderr=stderr_bytes
        )
    return stdout_bytes.decode("utf-8", errors="replace")


def download_file(url, f_name):
    md5 = ""
    response = requests.get(url, stream=True)
    total_size_in_bytes = int(response.headers.get('content-length', 0))
    block_size = 1024  # 1 Kibibyte
    progress_bar = tqdm(total=total_size_in_bytes, unit='iB', unit_scale=True)
    with open(f_name, 'wb') as file:
        for data in response.iter_content(block_size):
            progress_bar.update(len(data))
            file.write(data)
    progress_bar.close()
    with open(f_name, "rb") as f:
        data_bytes = f.read()
        md5 = hashlib.md5(data_bytes).hexdigest()
    if total_size_in_bytes != 0 and progress_bar.n != total_size_in_bytes:
        raise ValueError("Something went wrong while downloading")
    return md5


def host():
    machine = platform.machine()

    mapping = {
        "i686": ("x86", 32),
        "x86_64": ("x86_64", 64),
        "aarch64": ("arm64-v8a", 64),
        "armv7l": ("armeabi-v7a", 32),
        "armv8l": ("armeabi-v7a", 32)
    }
    if machine in mapping:
        if mapping[machine][0] == "x86_64":
            with open("/proc/cpuinfo") as f:
                if "sse4_2" not in f.read():
                    Logger.warning("x86_64 CPU does not support SSE4.2, falling back to x86...")
                    return ("x86", 32)
        return mapping[machine]
    raise ValueError("platform.machine '" + machine + "'"
                     " architecture is not supported")


def check_root():
    if os.geteuid() != 0:
        Logger.error("This script must be run as root. Aborting.")
        sys.exit(1)


def backup(path):
    gz_filename = path+".gz"
    with gzip.open(gz_filename, 'wb') as f_gz:
        with open(path, "rb") as f:
            f_gz.write(f.read())


def restore(path):
    gz_filename = path+".gz"
    with gzip.GzipFile(gz_filename) as f_gz:
        with open(path, "wb") as f:
            f.writelines(f_gz)
