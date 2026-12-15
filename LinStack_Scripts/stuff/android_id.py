import subprocess
import sys
from tools import container
from tools.helper import shell
from tools.logger import Logger


class AndroidId:
    def get_id(self):
        if not container.is_running():
            Logger.error("Please make sure LinStack is running and GApps has been installed!")
            sys.exit(1)

        android_cmd = (
            "SQLITE=$(command -v sqlite3 || ls /system/xbin/sqlite3 /system/bin/sqlite3 2>/dev/null | head -n1); "
            "[ -z \"$SQLITE\" ] && { echo 'ERROR:sqlite3 not found inside container' >&2; exit 2; }; "
            "DB=/data/data/com.google.android.gsf/databases/gservices.db; "
            "[ ! -f \"$DB\" ] && DB=/data/user/0/com.google.android.gsf/databases/gservices.db; "
            "[ ! -f \"$DB\" ] && { echo 'ERROR:gservices.db not found — ensure GApps is installed and initialized' >&2; exit 3; }; "
            "\"$SQLITE\" \"$DB\" \"select value from main where name = 'android_id';\""
        )

        try:
            queryout = shell(
                arg=android_cmd,
                env="ANDROID_RUNTIME_ROOT=/apex/com.android.runtime ANDROID_DATA=/data ANDROID_TZDATA_ROOT=/apex/com.android.tzdata ANDROID_I18N_ROOT=/apex/com.android.i18n"
            )
        except subprocess.CalledProcessError as e:
            detail = ""
            if e.stderr:
                detail = e.stderr.decode("utf-8", errors="replace").strip()
            if not detail and e.output:
                detail = e.output.decode("utf-8", errors="replace").strip()
            Logger.error(f"Failed to query Google Services ID: {detail or e}")
            sys.exit(1)
        except Exception as e:
            Logger.error(f"Failed to query Google Services ID from LinStack shell: {e}")
            sys.exit(1)

        device_id = ""
        for line in queryout.splitlines():
            line = line.strip()
            if "android_id|" in line:
                device_id = line.split("android_id|", 1)[1].strip()
                break
            elif line and all(c in "0123456789abcdefABCDEF" for c in line) and len(line) >= 8:
                device_id = line
                break

        if not device_id:
            Logger.error("Google Device ID not found. Make sure GApps is installed and Google Services has initialized.")
            sys.exit(1)

        print(device_id)
        print("   ^----- Open https://google.com/android/uncertified/?pli=1")
        print("          Login with your google id then submit the form with id shown above")
